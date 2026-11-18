// One configured simulation and its measurements, running in its own thread.
//
// A Run owns its System, its Simulation and its observers; nothing is shared
// with other runs, so any number of them can go at the same time.  The thread
// does
//     advance, advance, ..., measure, advance, advance, ..., measure, ...
// and a mutex is held only while measuring.  Everything another thread can ask
// for is either an atomic number (state, step) or a copy made under that
// mutex (samples, g(r), positions, frames).  The MD, MC and post-processing
// classes therefore need no locks of their own.
//
// A run can be an experiment or a process.  An experiment stays at one state
// and measures it.  A process moves through the phase diagram: its
// configuration names a state to end at, and during production the run takes
// the temperature and the density there in a straight line.  An endless run
// has no path of its own and is steered from outside with steer(), which is
// what the live view does.  A process can record frames, so that it can be
// replayed.
#ifndef RUN_H
#define RUN_H
#include "Frame.h"
#include "RadialDistribution.h"
#include "RunConfig.h"
#include "Simulation.h"
#include "SimulationFactory.h"
#include "System.h"
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Recorder;

// The atoms at one moment, copied for other threads to look at
struct Snapshot {
    unsigned long step = 0;
    bool production = false;
    double boxLength = 0;
    std::vector<System::Vector> positions;
    std::vector<System::Vector> velocities;
};

class Run {
public:
    enum class State { READY, RUNNING, PAUSED, FINISHED, STOPPED, FAILED };

    // Builds the system and the simulation.  Throws if the configuration is
    // wrong or the method is unknown.
    Run(const RunConfig& config, const SimulationFactory& factory);
    ~Run();   // stops the thread and waits for it
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;

    const RunConfig& config() const { return _config; }
    unsigned int particles() const { return _particles; }
    double boxLength() const { return _boxLength; }   // at the start
    double cutoff() const { return _cutoff; }

    // An extra observer, called every `every` steps.  Only before start().
    void addObserver(std::shared_ptr<Observer> observer, unsigned int every);

    // Control.  These return at once and may be called from any thread.
    void start();
    void pause();
    void resume();
    void stop();
    void wait();   // returns when the thread has ended

    // For an endless run: where to go.  The temperature is taken there at
    // once (the thermostat needs some twenty steps), the density a third of a
    // percent of the box length at a time, so that nothing is crushed.
    void steer(double temperature, double density);
    // The same at constant pressure: the density follows by itself.
    void steerAtPressure(double temperature, double pressure);
    bool holdsPressure() const { return _holdPressure.load(); }
    double wantedPressure() const { return _wantedPressure.load(); }
    double wantedTemperature() const { return _wantedTemperature.load(); }
    double wantedDensity() const { return _wantedDensity.load(); }   // while a pressure is held: the last density asked for, not the present one

    // Steps per second from now on; 0 lets the run go as fast as it can
    void setPace(double stepsPerSecond) { _pace = stepsPerSecond; }
    double pace() const { return _pace.load(); }

    // Progress.  Safe from any thread at any time.
    State state() const { return _state.load(); }
    bool ended() const;                       // finished, stopped or failed
    unsigned long step() const { return _step.load(); }
    double progress() const;                  // 0 ... 1 (always 0 for an endless run)
    bool production() const { return step() > _config.warmup; }
    double secondsRunning() const;            // not counting pauses
    double stepsPerSecond() const;
    std::string error() const;                // what went wrong, when state() is FAILED

    // Copies of the measurements.  Safe from any thread at any time.
    size_t sampleCount() const;
    std::vector<Sample> samples(size_t from = 0) const;   // samples number from, from + 1, ...
    RadialDistribution radialDistribution() const;
    Snapshot snapshot() const;

    // Frames.  frameCount() and frame() are for the frames a process has
    // recorded.  lastFrame() always works: for a run that records none it is
    // made from the newest snapshot.
    size_t frameCount() const;
    Frame frame(size_t index) const;
    std::vector<Frame> frames() const;
    Frame lastFrame() const;

    // Runs f while the simulation thread is not measuring.  This is how to
    // read an observer that was added with addObserver().
    template <class F>
    void read(F&& f) const {
        std::lock_guard<std::mutex> lock(_dataMutex);
        f();
    }

    static constexpr unsigned long CONTROL_EVERY = 5;   // steps between corrections of temperature and density
    static constexpr double LARGEST_SQUEEZE = 0.003;    // change of the box length in one correction
    static constexpr double PRESSURE_COUPLING = 0.01;   // constant pressure: part of the way the volume goes in one correction

private:
    struct Extra {
        std::shared_ptr<Observer> observer;
        unsigned int every;
    };

    void work();
    void control(unsigned long step);
    bool due(unsigned long step) const;
    void measure(unsigned long step);

    const RunConfig _config;
    std::unique_ptr<System> _system;
    std::unique_ptr<Simulation> _simulation;
    std::unique_ptr<Recorder> _recorder;      // only if frames are made
    unsigned int _particles;
    double _boxLength;
    double _cutoff;
    bool _steered;                            // the run holds a temperature it is told (process or endless)
    unsigned long _frameEvery = 0;            // steps between frames, 0: none
    unsigned long _structureEvery = 0;        // steps between configurations added to the g(r) of a frame

    // written by the simulation thread, read by others under _dataMutex
    mutable std::mutex _dataMutex;
    std::vector<Sample> _samples;
    RadialDistribution _rdf;
    Snapshot _snapshot;
    Sample _newest;                           // the sample that belongs to the snapshot
    std::vector<Frame> _frames;
    Frame _lastFrame;
    std::vector<Extra> _extras;
    std::string _error;

    std::thread _thread;
    std::atomic<State> _state{State::READY};
    std::atomic<unsigned long> _step{0};
    std::atomic<long long> _activeNanoseconds{0};
    std::atomic<bool> _pauseRequested{false};
    std::atomic<bool> _stopRequested{false};
    std::atomic<double> _wantedTemperature;
    std::atomic<double> _wantedDensity;
    std::atomic<double> _wantedPressure;
    std::atomic<bool> _holdPressure;
    std::atomic<double> _pace;
    double _asked = 0;                        // the temperature asked for at the last correction
    std::mutex _controlMutex;
    std::condition_variable _wake;
};

const char* toString(Run::State state);

#endif
