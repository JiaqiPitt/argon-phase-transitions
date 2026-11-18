#include "Run.h"
#include "Data.h"
#include "Recorder.h"
#include "Structure.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace {

const RunConfig& checked(const RunConfig& config) {
    config.validate();
    return config;
}

// The system of a run: on the lattice, at random, or as an earlier run left it
std::unique_ptr<System> prepare(const RunConfig& config) {
    config.validate();
    auto system = std::make_unique<System>(config.cells, config.density, config.temperature, config.seed, config.cutoff,
                                           config.start == "random" ? System::Start::RANDOM : System::Start::FCC);
    if (config.startFile.empty()) return system;

    const Snapshot from = readConfiguration(config.startFile);
    if (from.positions.size() != system->size())
        throw std::invalid_argument("run '" + config.name + "': " + config.startFile + " has " + std::to_string(from.positions.size()) +
                                    " atoms, the run has " + std::to_string(system->size()));
    // the arrangement, fitted into the box of this run
    const double scale = system->boxLength() / from.boxLength;
    bool moving = false;
    for (unsigned int i = 0; i < system->size(); ++i) {
        system->setPosition(i, scale * from.positions[i]);
        if (from.velocities[i].squaredNorm() > 0) moving = true;
    }
    if (moving)
        for (unsigned int i = 0; i < system->size(); ++i) system->setVelocity(i, from.velocities[i]);
    system->computeForces();
    return system;
}

}   // namespace

Run::Run(const RunConfig& config, const SimulationFactory& factory)
    : _config(checked(config)),
      _system(prepare(config)),
      _simulation(factory.create(*_system, config)),
      _particles(_system->size()),
      _boxLength(_system->boxLength()),
      _cutoff(_system->cutoff()),
      _steered(config.process() || config.endless || config.barostat),
      _rdf(std::min(config.rdfMax, 0.5 * _system->boxLength()), config.rdfBin),
      _wantedTemperature(config.temperature),
      _wantedDensity(config.density),
      _wantedPressure(config.pressure),
      _holdPressure(config.barostat),
      _pace(config.pace),
      _asked(config.temperature) {
    if (config.endless) {
        _frameEvery = 10;
        _structureEvery = 10;
    } else if (config.frames > 0) {
        _frameEvery = std::max<unsigned long>(1, config.production / config.frames);
        _structureEvery = std::max<unsigned long>(1, _frameEvery / 8);
    }
    if (_frameEvery > 0) _recorder = std::make_unique<Recorder>(*_system, config.endless);

    _snapshot.boxLength = _boxLength;
    _snapshot.positions = _system->positions();
    _snapshot.velocities = _system->velocities();
    _newest = _simulation->sample();
    _newest.density = _system->density();
    _newest.wanted = _asked;
    _newest.order = Structure::bondOrder(*_system);
    _newest.neighbours = Structure::neighbours(*_system);
}

Run::~Run() {
    stop();
    wait();
}

void Run::addObserver(std::shared_ptr<Observer> observer, unsigned int every) {
    if (state() != State::READY) throw std::logic_error("Run: observers must be added before the run starts");
    if (!observer || every == 0) throw std::invalid_argument("Run: bad observer");
    _extras.push_back({std::move(observer), every});
}

void Run::start() {
    State expected = State::READY;
    if (!_state.compare_exchange_strong(expected, State::RUNNING)) return;   // already started
    _thread = std::thread(&Run::work, this);
}

void Run::pause() {
    if (state() == State::RUNNING) _pauseRequested = true;
}

void Run::resume() {
    {
        std::lock_guard<std::mutex> lock(_controlMutex);
        _pauseRequested = false;
    }
    _wake.notify_all();
}

void Run::stop() {
    State expected = State::READY;
    if (_state.compare_exchange_strong(expected, State::STOPPED)) return;   // never started
    {
        std::lock_guard<std::mutex> lock(_controlMutex);
        _stopRequested = true;
    }
    _wake.notify_all();
}

void Run::wait() {
    if (_thread.joinable()) _thread.join();
}

void Run::steer(double temperature, double density) {
    if (!(temperature > 0) || !(density > 0)) throw std::invalid_argument("Run: temperature and density must be positive");
    if (!_config.endless) throw std::logic_error("Run: only an endless run can be steered");
    _wantedTemperature = temperature;
    _wantedDensity = density;
    _holdPressure = false;
}

void Run::steerAtPressure(double temperature, double pressure) {
    if (!(temperature > 0)) throw std::invalid_argument("Run: the temperature must be positive");
    if (!_config.endless) throw std::logic_error("Run: only an endless run can be steered");
    _wantedTemperature = temperature;
    _wantedPressure = pressure;
    _holdPressure = true;
}

bool Run::ended() const {
    State s = state();
    return s == State::FINISHED || s == State::STOPPED || s == State::FAILED;
}

double Run::progress() const {
    if (_config.endless) return 0.0;
    return std::min(1.0, double(step()) / double(_config.steps()));
}

double Run::secondsRunning() const {
    return 1e-9 * _activeNanoseconds.load();
}

double Run::stepsPerSecond() const {
    double seconds = secondsRunning();
    return seconds > 0 ? step() / seconds : 0.0;
}

std::string Run::error() const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    return _error;
}

size_t Run::sampleCount() const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    return _samples.size();
}

std::vector<Sample> Run::samples(size_t from) const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    if (from >= _samples.size()) return {};
    return std::vector<Sample>(_samples.begin() + from, _samples.end());
}

RadialDistribution Run::radialDistribution() const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    return _rdf;
}

Snapshot Run::snapshot() const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    return _snapshot;
}

size_t Run::frameCount() const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    return _frames.size();
}

Frame Run::frame(size_t index) const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    return _frames.at(index);
}

std::vector<Frame> Run::frames() const {
    std::lock_guard<std::mutex> lock(_dataMutex);
    return _frames;
}

Frame Run::lastFrame() const {
    Snapshot snapshot;
    Frame frame;
    {
        std::lock_guard<std::mutex> lock(_dataMutex);
        if (!_lastFrame.positions.empty()) return _lastFrame;
        snapshot = _snapshot;
        frame.sample = _newest;
    }
    // This run records no frames: make one from the snapshot, here in the
    // caller's thread.  It has no memory, so no travel.
    frame.boxLength = snapshot.boxLength;
    frame.positions = snapshot.positions;
    frame.speed2.resize(snapshot.velocities.size());
    for (size_t i = 0; i < snapshot.velocities.size(); ++i) frame.speed2[i] = static_cast<float>(snapshot.velocities[i].squaredNorm());
    std::vector<int> near = Structure::coordination(frame.positions, frame.boxLength, Recorder::NEAR);
    frame.neighbours.resize(near.size());
    for (size_t i = 0; i < near.size(); ++i) frame.neighbours[i] = static_cast<unsigned char>(std::min(near[i], 255));
    std::vector<double> g = Structure::pairCorrelation(frame.positions, frame.boxLength, Recorder::G_MAX, Recorder::G_BIN);
    frame.g.assign(g.begin(), g.end());
    frame.gBin = Recorder::G_BIN;
    return frame;
}

bool Run::due(unsigned long step) const {
    if (step % _config.sampleEvery == 0 || step % _config.rdfEvery == 0) return true;
    if (_frameEvery > 0 && (_config.endless || step >= _config.warmup)) {
        const unsigned long since = _config.endless ? step : step - _config.warmup;
        if (since % _frameEvery == 0 || since % _structureEvery == 0) return true;
    }
    for (const Extra& extra : _extras)
        if (step % extra.every == 0) return true;
    return false;
}

void Run::measure(unsigned long step) {
    const bool production = _config.endless || step > _config.warmup;
    Sample sample = _simulation->sample();
    sample.step = step;
    sample.production = production;
    sample.density = _system->density();
    sample.wanted = _asked;
    sample.order = Structure::bondOrder(*_system);
    sample.neighbours = Structure::neighbours(*_system);

    // frames: every _frameEvery steps, counted from the start of production
    bool takeFrame = false;
    Frame frame;
    if (_recorder) {
        const bool recording = _config.endless || step >= _config.warmup;
        const unsigned long since = _config.endless ? step : step - std::min(step, _config.warmup);
        if (recording && since % _structureEvery == 0) _recorder->addStructure(*_system);
        takeFrame = recording && since % _frameEvery == 0;
        if (takeFrame) frame = _recorder->capture(*_system, sample);
    }

    std::lock_guard<std::mutex> lock(_dataMutex);
    if (step % _config.sampleEvery == 0) {
        if (!_config.endless) _samples.push_back(sample);   // an endless run keeps frames, not history
        _snapshot.step = step;
        _snapshot.production = production;
        _snapshot.boxLength = _system->boxLength();
        _snapshot.positions = _system->positions();
        _snapshot.velocities = _system->velocities();
        _newest = sample;
    }
    // g(r) summed over a run only means something if the box stays the same
    if (step % _config.rdfEvery == 0 && !_config.endless && _config.endDensity <= 0 && !_config.barostat) _rdf.observe(*_system, sample);
    for (const Extra& extra : _extras)
        if (step % extra.every == 0) extra.observer->observe(*_system, sample);
    if (takeFrame) {
        if (!_config.endless) _frames.push_back(frame);
        _lastFrame = std::move(frame);
    }
}

// A process or a steered run: take the box and the thermostat to where the
// run should be now.
void Run::control(unsigned long step) {
    double temperature, density;
    if (_config.endless) {
        temperature = _wantedTemperature.load();
        density = _wantedDensity.load();
    } else {
        double fraction = double(step - _config.warmup) / double(_config.production);
        temperature = _config.temperatureAt(fraction);
        density = _config.densityAt(fraction);
        _wantedTemperature = temperature;
        _wantedDensity = density;
    }
    const double now = _system->density();
    if (_holdPressure.load()) {
        // Constant pressure.  The volume goes a small part of the way that the
        // pressure of this moment asks for:  dV / V = (P - P0) / B.  The
        // pressure of one moment is off by a hundred bar either way, so only
        // many corrections together move the box, and they follow the mean.
        // B is a guess at the bulk modulus, rho T for a gas and some thirty
        // times more for a liquid; it only sets how fast the box follows.
        const Sample s = _simulation->sample();
        const double pressure = s.pressure + s.pressureCorrection;
        const double modulus = now * temperature * (1.0 + 40.0 * now * now);
        double factor = std::cbrt(1.0 + PRESSURE_COUPLING * (pressure - _wantedPressure.load()) / modulus);   // new box length over old
        factor = std::clamp(factor, 1.0 - LARGEST_SQUEEZE, 1.0 + LARGEST_SQUEEZE);
        _system->setDensity(now / (factor * factor * factor));
        // (the density asked for is left alone: writing the present one into it
        // here could overwrite a density that steer() has just set from
        // another thread, and the run would never go there)
    } else if (std::fabs(density / now - 1.0) > 1e-9) {
        double factor = std::cbrt(now / density);   // new box length over old
        factor = std::clamp(factor, 1.0 - LARGEST_SQUEEZE, 1.0 + LARGEST_SQUEEZE);
        _system->setDensity(now / (factor * factor * factor));
    }
    _simulation->setTemperature(temperature);
    _asked = temperature;
}

// The body of the thread
void Run::work() {
    using Clock = std::chrono::steady_clock;
    try {
        const unsigned long total = _config.steps();
        measure(0);
        Clock::time_point last = Clock::now(), nextStep = last;
        for (unsigned long step = 1; _config.endless || step <= total; ++step) {
            if (_pauseRequested || _stopRequested) {
                std::unique_lock<std::mutex> lock(_controlMutex);
                if (_pauseRequested && !_stopRequested) {
                    _state = State::PAUSED;
                    _wake.wait(lock, [this] { return !_pauseRequested || _stopRequested; });
                    _state = State::RUNNING;
                }
                if (_stopRequested) {
                    _state = State::STOPPED;
                    return;
                }
                last = nextStep = Clock::now();
            }

            const bool production = _config.endless || step > _config.warmup;
            if (_steered && production && step % CONTROL_EVERY == 0) control(step);
            _simulation->advance(production ? Simulation::Phase::PRODUCTION : Simulation::Phase::WARMUP);
            if (_recorder && step % CONTROL_EVERY == 0) _recorder->track(*_system, step);
            _step = step;
            if (due(step)) measure(step);

            Clock::time_point now = Clock::now();
            _activeNanoseconds += std::chrono::duration_cast<std::chrono::nanoseconds>(now - last).count();
            last = now;

            // a paced run waits here for its next step
            const double pace = _pace.load();
            if (pace > 0) {
                nextStep += std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / pace));
                if (nextStep > now) std::this_thread::sleep_until(nextStep);
                else if (now - nextStep > std::chrono::milliseconds(200)) nextStep = now;   // too far behind to catch up
            } else {
                nextStep = now;
            }
        }
        _state = State::FINISHED;
    } catch (const std::exception& e) {
        {
            std::lock_guard<std::mutex> lock(_dataMutex);
            _error = e.what();
        }
        _state = State::FAILED;
    }
}

const char* toString(Run::State state) {
    switch (state) {
    case Run::State::READY: return "ready";
    case Run::State::RUNNING: return "running";
    case Run::State::PAUSED: return "paused";
    case Run::State::FINISHED: return "finished";
    case Run::State::STOPPED: return "stopped";
    case Run::State::FAILED: return "failed";
    }
    return "?";
}
