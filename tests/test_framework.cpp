// Tests of the framework: configuration files, the factory, a run in its
// thread (phases, observers, pause, stop, failure), the queue of the manager,
// reading results while runs are going, and the files that are left behind
// and read back.
//
// Most of them use a fake simulation, Probe, that does no physics.  That is
// the point of the Simulation interface: the framework can be tested before
// the MD and MC classes exist.
#include "Check.h"
#include "Data.h"
#include "Frame.h"
#include "MolecularDynamics.h"
#include "PhaseDiagram.h"
#include "Results.h"
#include "Run.h"
#include "RunConfig.h"
#include "RunManager.h"
#include "SimulationFactory.h"
#include "Statistics.h"
#include "Units.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

// A simulation that only counts
class Probe : public Simulation {
public:
    Probe(System& system, long failAt, int microseconds) : _system(system), _failAt(failAt), _microseconds(microseconds) {}
    std::string method() const override { return "PROBE"; }
    void advance(Phase phase) override {
        if (phase == Phase::WARMUP) {
            ++warm;
            if (production > 0) outOfOrder = true;   // warm-up after production
        } else {
            ++production;
        }
        if (warm + production == _failAt) throw std::runtime_error("the probe broke");
        if (_microseconds > 0) std::this_thread::sleep_for(std::chrono::microseconds(_microseconds));
    }
    Sample sample() const override {
        Sample s;
        s.potential = double(warm + production);
        return s;
    }
    const System& system() const override { return _system; }
    void setTemperature(double temperature) override {
        asked.push_back(temperature);
        askedAt.push_back(warm + production);   // steps done when it was asked
    }

    long warm = 0, production = 0;
    bool outOfOrder = false;
    std::vector<double> asked;
    std::vector<long> askedAt;

private:
    System& _system;
    long _failAt;
    int _microseconds;
};

// A simulation that cannot change its temperature: it keeps the default
class Stubborn : public Simulation {
public:
    explicit Stubborn(System& system) : _system(system) {}
    std::string method() const override { return "STUBBORN"; }
    void advance(Phase) override {}
    Sample sample() const override { return Sample(); }
    const System& system() const override { return _system; }

private:
    System& _system;
};

// An observer that writes down when it was called
class Witness : public Observer {
public:
    void observe(const System& system, const Sample& sample) override {
        steps.push_back(sample.step);
        production.push_back(sample.production);
        particles = system.size();
        if (sample.step == failAt) throw std::runtime_error("the witness broke");
    }
    std::vector<unsigned long> steps;
    std::vector<bool> production;
    unsigned int particles = 0;
    unsigned long failAt = ~0ul;
};

// A factory that knows the probe.  The last probe made can be inspected.
struct ProbeFactory {
    SimulationFactory factory = SimulationFactory::standard();
    Probe* last = nullptr;
    long failAt = -1;
    int microseconds = 0;
    ProbeFactory() {
        factory.add("PROBE", [this](System& system, const RunConfig&) {
            auto probe = std::make_unique<Probe>(system, failAt, microseconds);
            last = probe.get();
            return probe;
        });
    }
};

static RunConfig small(const std::string& method, unsigned long warmup, unsigned long production) {
    RunConfig c;
    c.name = "test";
    c.method = method;
    c.cells = 2;
    c.warmup = warmup;
    c.production = production;
    c.sampleEvery = 10;
    c.rdfEvery = 20;
    return c;
}

static bool waitFor(const std::function<bool()>& condition, int milliseconds = 5000) {
    for (int waited = 0; waited < milliseconds; ++waited) {
        if (condition()) return true;
        std::this_thread::sleep_for(1ms);
    }
    return condition();
}

static bool sameSamples(const std::vector<Sample>& a, const std::vector<Sample>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].step != b[i].step || a[i].potential != b[i].potential || a[i].kinetic != b[i].kinetic ||
            a[i].virial != b[i].virial || a[i].acceptance != b[i].acceptance)
            return false;
    return true;
}

int main() {
    section("configuration files");
    {
        std::istringstream text(
            "# two runs\n"
            "[first]\n"
            "method = MC          # a comment after a value\n"
            "temperature = 0.9\n"
            "density=0.5\n"
            "cells = 3\n"
            "warmup = 1e3\n"
            "production = 2000\n"
            "displacement = 0.2\n"
            "\n"
            "  [ second run ]\n"
            "start = random\n"
            "density = 0.01\n");
        std::vector<RunConfig> runs = readConfig(text);
        CHECK(runs.size() == 2);
        CHECK(runs[0].name == "first" && runs[0].method == "MC");
        CHECK_CLOSE(runs[0].temperature, 0.9, 1e-15);
        CHECK_CLOSE(runs[0].density, 0.5, 1e-15);
        CHECK(runs[0].cells == 3 && runs[0].particles() == 108);
        CHECK(runs[0].warmup == 1000 && runs[0].production == 2000 && runs[0].steps() == 3000);
        CHECK_CLOSE(runs[0].displacement, 0.2, 1e-15);
        CHECK(runs[1].name == "second run" && runs[1].start == "random");
        CHECK(runs[1].method == "MD" && runs[1].cells == 4);   // defaults

        // written and read back, nothing changes
        std::vector<RunConfig> six = hackathonSet();
        std::ostringstream out;
        writeConfig(out, six);
        std::istringstream in(out.str());
        std::vector<RunConfig> back = readConfig(in);
        CHECK(back.size() == six.size());
        for (size_t i = 0; i < back.size() && i < six.size(); ++i) {
            const RunConfig &a = six[i], &b = back[i];
            CHECK(a.name == b.name && a.method == b.method && a.start == b.start);
            CHECK(a.temperature == b.temperature && a.density == b.density && a.cutoff == b.cutoff);
            CHECK(a.cells == b.cells && a.seed == b.seed && a.warmup == b.warmup && a.production == b.production);
            CHECK(a.sampleEvery == b.sampleEvery && a.rdfEvery == b.rdfEvery && a.rdfMax == b.rdfMax && a.rdfBin == b.rdfBin);
            if (a.method == "MD") CHECK(a.timeStep == b.timeStep && a.rescaleEvery == b.rescaleEvery);
            if (a.method == "MC") CHECK(a.displacement == b.displacement);
        }
    }

    section("mistakes in configuration files are reported with the line");
    {
        auto message = [](const std::string& text) {
            std::istringstream in(text);
            try {
                readConfig(in);
            } catch (const std::exception& e) {
                return std::string(e.what());
            }
            return std::string("no error");
        };
        CHECK(message("[a]\ntemprature = 1\n") == "line 2: unknown key 'temprature'");
        CHECK(message("[a]\ntemperature = hot\n") == "line 2: 'hot' is not a number");
        CHECK(message("[a]\ncells = 2.5\n") == "line 2: '2.5' is not a whole number");
        CHECK(message("temperature = 1\n") == "line 1: a value before the first [run name]");
        CHECK(message("[a]\n\n[a]\n") == "line 3: there are two runs called 'a'");
        CHECK(message("[a\n") == "line 1: missing ]");
        CHECK(message("[a]\ntemperature\n") == "line 2: expected  key = value");
        CHECK(message("[a]\ntemperature = -1\n") == "run 'a': temperature must be positive");
        CHECK(message("[a]\nstart = cubic\n") == "run 'a': start must be fcc or random");
        CHECK(message("[a]\nproduction = 0\n") == "run 'a': production must be at least 1");
        CHECK_THROWS(readConfigFile("/no/such/file.cfg"), std::runtime_error);
    }

    section("the state points of the handout");
    {
        RunConfig gas = preset("gas", "MD"), liquid = preset("liquid", "MC"), solid = preset("solid", "MD");
        CHECK_CLOSE(gas.temperature, 0.835, 1e-12);
        CHECK_CLOSE(gas.density, 0.0029, 1e-12);
        CHECK_CLOSE(liquid.temperature, 0.751, 1e-12);
        CHECK_CLOSE(liquid.density, 0.82, 1e-12);
        CHECK_CLOSE(solid.temperature, 0.584, 1e-12);
        CHECK_CLOSE(solid.density, 0.98, 1e-12);
        CHECK(gas.start == "random" && liquid.start == "fcc" && solid.start == "fcc");
        CHECK(gas.timeStep >= 0.002 && gas.timeStep <= 0.005 && solid.timeStep >= 0.002 && solid.timeStep <= 0.005);
        CHECK(liquid.method == "MC" && liquid.name == "liquid-mc" && gas.name == "gas-md");
        CHECK_THROWS(preset("plasma", "MD"), std::invalid_argument);
        // T* = T / T0 and the units of the handout
        for (const StatePoint& p : STATE_POINTS) CHECK_CLOSE(p.kelvin / Units::TEMPERATURE_KELVIN, p.temperature, 6e-4);
        CHECK_CLOSE(Units::bar(1.0), 419.0, 1e-9);
        CHECK_CLOSE(Units::megapascal(1.0), 41.9, 1e-9);
        std::vector<RunConfig> six = hackathonSet();
        CHECK(six.size() == 6);
        for (const RunConfig& c : six) c.validate();
    }

    section("the factory");
    {
        SimulationFactory standard = SimulationFactory::standard();
        CHECK(standard.knows("MD") && standard.knows("MC") && !standard.knows("PROBE"));
        CHECK(standard.methods().size() == 2);
        System system(2, 0.8, 1.0);
        RunConfig c = small("MD", 10, 10);
        CHECK(standard.create(system, c)->method() == "MD");
        c.method = "MC";
        CHECK(standard.create(system, c)->method() == "MC");
        c.method = "PROBE";
        CHECK_THROWS(standard.create(system, c), std::invalid_argument);
        CHECK_THROWS(Run(c, standard), std::invalid_argument);

        // a new method is one call to add(); the Run does not change
        ProbeFactory probes;
        CHECK(probes.factory.knows("PROBE") && probes.factory.methods().size() == 3);
        CHECK(probes.factory.create(system, c)->method() == "PROBE");
    }

    section("a run: phases, samples and observers");
    {
        ProbeFactory probes;
        RunConfig c = small("PROBE", 30, 70);
        Run run(c, probes.factory);
        auto witness = std::make_shared<Witness>();
        run.addObserver(witness, 7);
        CHECK(run.state() == Run::State::READY && run.step() == 0 && !run.ended());
        CHECK(run.particles() == 32 && run.config().name == "test");
        CHECK(run.snapshot().positions.size() == 32);   // the starting positions can be shown before the run

        run.start();
        run.wait();
        CHECK(run.state() == Run::State::FINISHED && run.ended());
        CHECK(run.step() == 100);
        CHECK_CLOSE(run.progress(), 1.0, 1e-12);
        CHECK(run.error().empty());
        CHECK(probes.last->warm == 30 && probes.last->production == 70 && !probes.last->outOfOrder);

        // samples at steps 0, 10, ..., 100; production from step 31 on
        std::vector<Sample> samples = run.samples();
        CHECK(samples.size() == 11 && run.sampleCount() == 11);
        bool right = samples.size() == 11;
        for (size_t i = 0; right && i < samples.size(); ++i)
            right = samples[i].step == 10 * i && samples[i].production == (10 * i > 30) && samples[i].potential == 10.0 * i;
        CHECK(right);
        CHECK(run.samples(8).size() == 3 && run.samples(8)[0].step == 80);
        CHECK(run.samples(11).empty() && run.samples(99).empty());

        // the extra observer every 7 steps: 0, 7, ..., 98
        CHECK(witness->steps.size() == 15);
        bool every7 = witness->steps.size() == 15;
        for (size_t i = 0; every7 && i < witness->steps.size(); ++i)
            every7 = witness->steps[i] == 7 * i && witness->production[i] == (7 * i > 30);
        CHECK(every7);
        CHECK(witness->particles == 32);

        // g(r) every 20 steps, production only: 40, 60, 80, 100
        CHECK(run.radialDistribution().configurations() == 4);
        Snapshot snapshot = run.snapshot();
        CHECK(snapshot.step == 100 && snapshot.production && snapshot.positions.size() == 32);
        CHECK_CLOSE(snapshot.boxLength, run.boxLength(), 1e-15);

        // an observer added with addObserver is read like this
        size_t calls = 0;
        run.read([&] { calls = witness->steps.size(); });
        CHECK(calls == 15);
        CHECK_THROWS(run.addObserver(witness, 5), std::logic_error);   // too late
        run.start();   // a finished run does not start again
        CHECK(run.state() == Run::State::FINISHED);
    }

    section("pause, resume and stop");
    {
        ProbeFactory probes;
        probes.microseconds = 200;
        RunConfig c = small("PROBE", 1000, 1000000);
        Run run(c, probes.factory);
        run.start();
        CHECK(run.state() == Run::State::RUNNING);
        CHECK(waitFor([&] { return run.step() > 20; }));

        run.pause();
        CHECK(waitFor([&] { return run.state() == Run::State::PAUSED; }));
        unsigned long held = run.step();
        double seconds = run.secondsRunning();
        std::this_thread::sleep_for(100ms);
        CHECK(run.step() == held);                         // nothing moves while paused
        CHECK(run.secondsRunning() == seconds);            // and the clock stands still
        CHECK(run.samples().size() == held / 10 + 1);      // but the data can be read

        run.resume();
        CHECK(waitFor([&] { return run.step() > held + 20; }));
        CHECK(run.state() == Run::State::RUNNING);
        CHECK(run.stepsPerSecond() > 100 && run.stepsPerSecond() < 6000);   // 200 microseconds a step

        run.stop();
        run.wait();
        CHECK(run.state() == Run::State::STOPPED && run.ended());
        CHECK(run.step() < c.steps());
        unsigned long final = run.step();
        std::this_thread::sleep_for(20ms);
        CHECK(run.step() == final);

        // stopping a paused run, and a run that never started
        Run paused(c, probes.factory);
        paused.start();
        CHECK(waitFor([&] { return paused.step() > 5; }));
        paused.pause();
        CHECK(waitFor([&] { return paused.state() == Run::State::PAUSED; }));
        paused.stop();
        paused.wait();
        CHECK(paused.state() == Run::State::STOPPED);

        Run never(c, probes.factory);
        never.stop();
        CHECK(never.state() == Run::State::STOPPED);
        never.start();
        CHECK(never.state() == Run::State::STOPPED && never.step() == 0);

        // a run that is destroyed while going stops by itself
        {
            Run doomed(c, probes.factory);
            doomed.start();
            CHECK(waitFor([&] { return doomed.step() > 5; }));
        }
        CHECK(true);   // we got here, so the destructor did not hang
    }

    section("a run that fails says why and harms nobody");
    {
        ProbeFactory probes;
        probes.failAt = 25;
        RunConfig c = small("PROBE", 10, 90);
        Run broken(c, probes.factory);
        probes.failAt = -1;
        Run healthy(c, probes.factory);
        broken.start();
        healthy.start();
        broken.wait();
        healthy.wait();
        CHECK(broken.state() == Run::State::FAILED && broken.ended());
        CHECK(broken.error() == "the probe broke");
        CHECK(broken.step() == 24);                 // the step that threw is not counted
        CHECK(broken.samples().size() == 3);        // 0, 10, 20 are kept
        CHECK(healthy.state() == Run::State::FINISHED && healthy.error().empty());

        // an observer that throws is caught the same way
        Run observed(c, probes.factory);
        auto witness = std::make_shared<Witness>();
        witness->failAt = 40;
        observed.addObserver(witness, 20);
        observed.start();
        observed.wait();
        CHECK(observed.state() == Run::State::FAILED && observed.error() == "the witness broke");

        // a wrong configuration never becomes a run
        RunConfig bad = c;
        bad.density = -1;
        CHECK_THROWS(Run(bad, probes.factory), std::invalid_argument);
    }

    section("the queue of the manager");
    {
        ProbeFactory probes;
        probes.microseconds = 500;
        RunManager manager(probes.factory, 2);
        CHECK(manager.maxThreads() == 2);
        RunConfig c = small("PROBE", 0, 100);   // about 50 ms each
        for (int i = 0; i < 5; ++i) manager.add(c);
        CHECK(manager.size() == 5);
        CHECK(manager.run(0).config().name == "test" && manager.run(1).config().name == "test-2" &&
              manager.run(4).config().name == "test-5");
        CHECK(!manager.busy());

        manager.startAll();
        CHECK(manager.busy());
        unsigned int most = 0;
        bool firstTwoFirst = manager.run(0).state() != Run::State::READY && manager.run(1).state() != Run::State::READY &&
                             manager.queued(2) && manager.queued(3) && manager.queued(4);
        manager.waitAll([&] { most = std::max(most, manager.active()); }, 2);
        CHECK(firstTwoFirst);
        CHECK(most == 2);   // never more than two at once, and two were used
        CHECK(!manager.busy());
        for (size_t i = 0; i < manager.size(); ++i) CHECK(manager.run(i).state() == Run::State::FINISHED);

        // stopAll empties the queue as well
        RunManager second(probes.factory, 1);
        RunConfig slow = small("PROBE", 0, 100000);
        for (int i = 0; i < 3; ++i) second.add(slow);
        second.startAll();
        CHECK(second.active() == 1 && second.queued(1) && second.queued(2));
        second.stopAll();
        second.waitAll();
        CHECK(!second.busy());
        for (size_t i = 0; i < second.size(); ++i) CHECK(second.run(i).state() == Run::State::STOPPED);
        CHECK(second.run(1).step() == 0);

        // removing a run that is going
        RunManager third(probes.factory, 4);
        third.add(slow);
        third.add(slow);
        third.startAll();
        third.remove(0);
        CHECK(third.size() == 1 && third.run(0).config().name == "test-2");
        third.clear();
        CHECK(third.size() == 0);

        RunManager automatic;
        CHECK(automatic.maxThreads() >= 1);
        CHECK(automatic.factory().knows("MD"));
        RunConfig unknown = c;
        unknown.method = "NOPE";
        CHECK_THROWS(automatic.add(unknown), std::invalid_argument);
        CHECK(automatic.size() == 0);
    }

    section("runs side by side give the same numbers as a run alone");
    for (const char* method : {"MD", "MC"}) {
        RunConfig c = small(method, 200, 400);
        c.cells = 3;
        c.sampleEvery = 5;
        Run alone(c, SimulationFactory::standard());
        alone.start();
        alone.wait();
        CHECK(alone.state() == Run::State::FINISHED);

        RunManager manager(SimulationFactory::standard(), 6);
        for (int i = 0; i < 6; ++i) manager.add(c);
        manager.startAll();
        manager.waitAll({}, 2);
        std::vector<Sample> reference = alone.samples();
        CHECK(reference.size() == 121);
        for (size_t i = 0; i < manager.size(); ++i) CHECK(sameSamples(reference, manager.run(i).samples()));

        // another seed is another run
        RunConfig other = c;
        other.seed = 2;
        Run different(other, SimulationFactory::standard());
        different.start();
        different.wait();
        CHECK(!sameSamples(reference, different.samples()));
    }

    section("reading while the runs are going");
    {
        RunManager manager(SimulationFactory::standard(), 4);
        for (const char* method : {"MD", "MC", "MD", "MC"}) {
            RunConfig c = small(method, 300, 1500);
            c.cells = 3;
            c.sampleEvery = 2;
            c.rdfEvery = 4;
            manager.add(c);
        }
        manager.startAll();
        long reads = 0;
        bool sane = true;
        while (manager.busy()) {
            manager.update();
            for (size_t i = 0; i < manager.size(); ++i) {
                const Run& run = manager.run(i);
                size_t count = run.sampleCount();
                std::vector<Sample> all = run.samples();
                Snapshot snapshot = run.snapshot();
                RadialDistribution rdf = run.radialDistribution();
                Summary summary = summarize(run);
                if (all.size() < count) sane = false;   // samples only ever grow
                if (snapshot.positions.size() != run.particles()) sane = false;
                for (const System::Vector& p : snapshot.positions)
                    for (int k = 0; k < 3; ++k)
                        if (!(p[k] >= 0 && p[k] < run.boxLength())) sane = false;
                if (rdf.configurations() > 1500 / 4) sane = false;
                if (summary.samples > all.size() + 1000) sane = false;
                ++reads;
            }
        }
        std::printf("  %ld reads of four runs while they ran\n", reads);
        CHECK(sane);
        CHECK(reads > 4);
        for (size_t i = 0; i < manager.size(); ++i) {
            CHECK(manager.run(i).state() == Run::State::FINISHED);
            CHECK(manager.run(i).sampleCount() == 1800 / 2 + 1);
            CHECK(manager.run(i).radialDistribution().configurations() == 1500 / 4);
        }
    }

    section("a process: the state changes on the way");
    {
        // the configuration
        std::istringstream text("[melt]\ntemperature = 0.5\nendtemperature = 1.5\nenddensity = 0.6\nframes = 10\npace = 250\n");
        std::vector<RunConfig> read = readConfig(text);
        CHECK(read.size() == 1 && read[0].process());
        CHECK_CLOSE(read[0].endTemperature, 1.5, 1e-15);
        CHECK_CLOSE(read[0].endDensity, 0.6, 1e-15);
        CHECK(read[0].frames == 10);
        CHECK_CLOSE(read[0].pace, 250.0, 1e-12);
        CHECK_CLOSE(read[0].temperatureAt(0.25), 0.75, 1e-12);
        CHECK_CLOSE(read[0].densityAt(0.5), 0.5 * (0.82 + 0.6), 1e-12);
        std::ostringstream out;
        writeConfig(out, read);
        std::istringstream in(out.str());
        std::vector<RunConfig> back = readConfig(in);
        CHECK(back.size() == 1 && back[0].endTemperature == 1.5 && back[0].endDensity == 0.6 && back[0].frames == 10 && back[0].pace == 250);
        RunConfig plain;
        CHECK(!plain.process());
        CHECK_CLOSE(plain.temperatureAt(0.7), plain.temperature, 1e-15);
        CHECK(processNames().size() == 6 && processSet().size() == 6);
        for (const RunConfig& c : processSet()) {
            c.validate();
            CHECK(c.process() && c.frames > 0);
        }
        CHECK_THROWS(process("boil"), std::invalid_argument);
        RunConfig bad = small("MD", 10, 10);
        bad.endTemperature = -1;
        CHECK_THROWS(bad.validate(), std::invalid_argument);

        // the run asks the simulation for the temperature of the moment, every
        // five steps, in production only, in a straight line
        ProbeFactory probes;
        RunConfig c = small("PROBE", 20, 100);
        c.temperature = 0.5;
        c.endTemperature = 1.5;
        Run run(c, probes.factory);
        run.start();
        run.wait();
        const Probe& probe = *probes.last;
        CHECK(run.state() == Run::State::FINISHED);
        CHECK(probe.asked.size() == 20);     // steps 25, 30, ..., 120
        bool straight = probe.asked.size() == 20;
        for (size_t i = 0; straight && i < probe.asked.size(); ++i) {
            long step = 25 + 5 * long(i);
            straight = probe.askedAt[i] == step - 1 && std::fabs(probe.asked[i] - (0.5 + (step - 20) / 100.0)) < 1e-12;
        }
        CHECK(straight);
        CHECK_CLOSE(run.samples().back().wanted, 1.5, 1e-12);
        CHECK_CLOSE(run.wantedTemperature(), 1.5, 1e-12);

        // a run that stays where it is asks for nothing
        Run still(small("PROBE", 20, 100), probes.factory);
        still.start();
        still.wait();
        CHECK(probes.last->asked.empty());

        // a method that cannot change its temperature fails with a clear message
        SimulationFactory factory = SimulationFactory::standard();
        factory.add("STUBBORN", [](System& system, const RunConfig&) { return std::make_unique<Stubborn>(system); });
        c.method = "STUBBORN";
        Run stubborn(c, factory);
        stubborn.start();
        stubborn.wait();
        CHECK(stubborn.state() == Run::State::FAILED);
        CHECK(stubborn.error() == "STUBBORN cannot change its temperature during a run");

        // real molecular dynamics, heated and squeezed at the same time
        RunConfig md = small("MD", 1000, 3000);
        md.cells = 3;
        md.temperature = 0.8;
        md.density = 0.5;
        md.endTemperature = 1.4;
        md.endDensity = 0.8;
        Run heated(md, SimulationFactory::standard());
        heated.start();
        heated.wait();
        CHECK(heated.state() == Run::State::FINISHED);
        Sample last = heated.samples().back();
        std::printf("  heated and squeezed: T = %.3f (asked %.3f), rho = %.4f (asked 0.8)\n", last.temperature, last.wanted, last.density);
        CHECK_CLOSE(last.temperature, 1.4, 0.1);
        CHECK_CLOSE(last.density, 0.8, 0.005);
        CHECK(heated.radialDistribution().configurations() == 0);   // no g(r) summed over a box that changes
    }

    section("frames");
    {
        RunConfig c = small("MD", 200, 1000);
        c.cells = 3;
        c.endTemperature = 1.2;
        c.frames = 10;
        Run run(c, SimulationFactory::standard());
        CHECK(run.frameCount() == 0);
        CHECK(run.lastFrame().atoms() == 108);              // the start can be shown before anything runs
        run.start();
        run.wait();
        std::vector<Frame> frames = run.frames();
        CHECK(run.frameCount() == 11 && frames.size() == 11);   // steps 200, 300, ..., 1200
        bool whole = frames.size() == 11;
        for (size_t i = 0; whole && i < frames.size(); ++i) {
            const Frame& f = frames[i];
            whole = f.sample.step == 200 + 100 * i && f.atoms() == 108 && f.speed2.size() == 108 && f.travel.size() == 108 &&
                    f.neighbours.size() == 108 && f.g.size() == 160 && f.boxLength > 0 && f.sample.density > 0;
        }
        CHECK(whole);
        CHECK(run.frame(10).sample.step == 1200 && run.lastFrame().sample.step == 1200);
        CHECK(frames.back().sample.temperature > frames.front().sample.temperature);   // it was heated
        // a liquid: atoms have moved since the window began, and each has neighbours
        double travelled = 0, near = 0;
        for (size_t i = 0; i < 108; ++i) {
            travelled += frames.back().travel[i] / 108;
            near += frames.back().neighbours[i] / 108.0;
        }
        CHECK(travelled > 0.2 && near > 8);
        CHECK_THROWS(run.frame(11), std::out_of_range);

        // written and read back
        namespace fs = std::filesystem;
        fs::path file = fs::temp_directory_path() / "argon_test_frames.bin";
        writeFrames(file.string(), frames);
        std::vector<Frame> back = readFrames(file.string());
        CHECK(back.size() == 11);
        bool same = back.size() == 11;
        for (size_t i = 0; same && i < back.size(); ++i) {
            const Frame &a = frames[i], &b = back[i];
            same = a.sample.step == b.sample.step && a.sample.temperature == b.sample.temperature && a.sample.order == b.sample.order &&
                   a.sample.density == b.sample.density && a.boxLength == b.boxLength && a.speed2 == b.speed2 && a.travel == b.travel &&
                   a.neighbours == b.neighbours && a.g == b.g && a.atoms() == b.atoms() &&
                   (a.positions[7] - b.positions[7]).norm() < 1e-5;
        }
        CHECK(same);
        std::ofstream(file) << "this is not a film";
        CHECK_THROWS(readFrames(file.string()), std::runtime_error);
        CHECK_THROWS(readFrames("/no/such/frames.bin"), std::runtime_error);
        fs::remove(file);

        // the same film as text: for every frame the number of atoms, a line
        // with the box and the state, and a line per atom
        fs::path text = fs::temp_directory_path() / "argon_test_frames.xyz";
        writeFramesAsXYZ(text.string(), frames);
        {
            std::ifstream in(text);
            std::string line, first, second;
            int count = 0;
            while (std::getline(in, line)) {
                if (count == 0) first = line;
                if (count == 1) second = line;
                ++count;
            }
            CHECK(count == 11 * (108 + 2) && first == "108");
            CHECK(second.find("Lattice=\"") == 0 && second.find("step=200 ") != std::string::npos &&
                  second.find("temperature=") != std::string::npos && second.find("order=") != std::string::npos);
        }
        Snapshot start = readConfiguration(text.string());   // its first frame reads like any configuration
        CHECK(start.positions.size() == 108 && start.step == 200);
        CHECK_CLOSE(start.boxLength, frames[0].boxLength, 1e-7);
        CHECK((start.positions[7] - frames[0].positions[7]).norm() < 1e-4);
        CHECK_THROWS(writeFramesAsXYZ("/no/such/folder/film.xyz", frames), std::runtime_error);
        fs::remove(text);

        // a run that records nothing still has a frame of the present
        RunConfig plain = small("MC", 50, 100);
        Run quiet(plain, SimulationFactory::standard());
        quiet.start();
        quiet.wait();
        Frame now = quiet.lastFrame();
        CHECK(quiet.frameCount() == 0 && now.atoms() == 32 && now.speed2.size() == 32 && now.neighbours.size() == 32);
        CHECK(now.travel.empty() && now.sample.step == 150);
    }

    section("an endless run, steered by hand");
    {
        RunConfig c = small("MD", 0, 1);
        c.cells = 3;
        c.temperature = 0.8;
        c.density = 0.8;
        c.endless = true;
        Run run(c, SimulationFactory::standard());
        CHECK_CLOSE(run.progress(), 0.0, 1e-15);
        run.start();
        CHECK(waitFor([&] { return run.step() > 500; }));
        CHECK(run.state() == Run::State::RUNNING);     // it does not stop at a last step
        CHECK(run.samples().empty());                  // it keeps frames, not history
        Frame before = run.lastFrame();
        CHECK(before.atoms() == 108 && !before.travel.empty());
        CHECK_CLOSE(before.sample.temperature, 0.8, 0.12);

        // hotter and thinner: the temperature follows at once, the box a little at a time
        run.steer(1.6, 0.4);
        CHECK_CLOSE(run.wantedTemperature(), 1.6, 1e-15);
        CHECK(waitFor([&] { return std::fabs(run.lastFrame().sample.density - 0.4) < 1e-6; }));
        CHECK(waitFor([&] { return std::fabs(run.lastFrame().sample.temperature - 1.6) < 0.15; }));
        Frame after = run.lastFrame();
        CHECK_CLOSE(after.boxLength, std::cbrt(108 / 0.4), 1e-4);
        CHECK(after.sample.step > before.sample.step);
        CHECK_CLOSE(after.sample.wanted, 1.6, 1e-12);

        // one correction changes the box by a third of a percent at most
        run.pause();
        CHECK(waitFor([&] { return run.state() == Run::State::PAUSED; }));
        const double paused = run.lastFrame().sample.density;
        run.steer(1.6, 0.8);
        run.resume();
        CHECK(waitFor([&] { return run.lastFrame().sample.density > paused * 1.02; }));
        CHECK(waitFor([&] { return std::fabs(run.lastFrame().sample.density - 0.8) < 1e-6; }));

        CHECK_THROWS(run.steer(-1.0, 0.5), std::invalid_argument);
        run.stop();
        run.wait();
        CHECK(run.state() == Run::State::STOPPED);

        // only an endless run takes orders
        Run finite(small("MD", 10, 10), SimulationFactory::standard());
        CHECK_THROWS(finite.steer(1.0, 0.5), std::logic_error);
    }

    section("a paced run");
    {
        ProbeFactory probes;
        RunConfig c = small("PROBE", 0, 100000);
        c.pace = 500;
        Run run(c, probes.factory);
        CHECK_CLOSE(run.pace(), 500.0, 1e-12);
        run.start();
        std::this_thread::sleep_for(400ms);
        unsigned long slow = run.step();
        std::printf("  500 steps a second asked: %lu steps in 0.4 s\n", slow);
        CHECK(slow > 120 && slow < 280);
        run.setPace(0);                     // and now as fast as it goes
        CHECK(waitFor([&] { return run.ended(); }));
        CHECK(run.state() == Run::State::FINISHED);
    }

    section("the phase diagram");
    {
        using namespace PhaseDiagram;
        // the two fluids become one at the critical point
        CHECK_CLOSE(gasDensity(CRITICAL_TEMPERATURE - 1e-9), CRITICAL_DENSITY, 2e-3);
        CHECK_CLOSE(liquidDensity(CRITICAL_TEMPERATURE - 1e-9), CRITICAL_DENSITY, 2e-3);
        // the table of NIST, and no jump where the scaling law takes over
        CHECK_CLOSE(gasDensity(0.85), 9.6404e-3, 1e-9);
        CHECK_CLOSE(liquidDensity(1.00), 0.70094, 1e-9);
        CHECK_CLOSE(liquidDensity(1.2001), liquidDensity(1.2), 2e-3);
        CHECK_CLOSE(gasDensity(1.2001), gasDensity(1.2), 2e-3);
        // the liquid line and the freezing line meet at the triple point; the crystal is denser
        CHECK_CLOSE(liquidDensity(TRIPLE_TEMPERATURE), freezingDensity(TRIPLE_TEMPERATURE), 3e-3);
        CHECK_CLOSE(meltingDensity(TRIPLE_TEMPERATURE), sublimationDensity(TRIPLE_TEMPERATURE), 3e-3);
        bool ordered = true;
        for (double t = 0.7; t < 2.1; t += 0.05) {
            ordered = ordered && freezingDensity(t) < meltingDensity(t) && freezingDensity(t + 0.05) > freezingDensity(t);
            if (t < 1.25) ordered = ordered && gasDensity(t) < liquidDensity(t) && liquidDensity(t) < freezingDensity(t);
        }
        CHECK(ordered);
        CHECK_CLOSE(sublimationDensity(0.0), 1.0915, 1e-12);   // the lattice at zero pressure and temperature

        CHECK(phaseAt(0.0029, 0.835) == Phase::GAS);            // the gas of the handout
        CHECK(phaseAt(0.90, 1.0) == Phase::LIQUID);
        CHECK(phaseAt(0.30, 1.0) == Phase::GAS_LIQUID);
        CHECK(phaseAt(0.30, 1.5) == Phase::FLUID);
        CHECK(phaseAt(1.10, 1.0) == Phase::SOLID);
        CHECK(phaseAt(0.98, 1.2) == Phase::LIQUID_SOLID);
        CHECK(phaseAt(0.50, 0.5) == Phase::GAS_SOLID);
        CHECK(phaseAt(1.05, 0.5) == Phase::SOLID);
        // the liquid and the solid of the handout sit on their lines, to within the two digits given
        CHECK_CLOSE(liquidDensity(0.751), 0.82, 0.005);
        CHECK_CLOSE(sublimationDensity(0.584), 0.98, 0.012);
        CHECK(std::string(name(Phase::LIQUID_SOLID)) == "solid + liquid");
        CHECK(gasLine().size() > 100 && liquidLine().size() > 100);
        CHECK_CLOSE(freezingLine(2.0).back().second, 2.0, 1e-12);
    }

    section("constant temperature, constant pressure, and a start from a file");
    {
        namespace fs = std::filesystem;
        // the keys in a file, written and read back
        std::istringstream text("[held]\nthermostat = andersen\ncollisions = 2.5\npressure = 0.5\nstartfile = some/final.xyz\n");
        RunConfig held = readConfig(text)[0];
        CHECK(held.thermostat == "andersen" && held.collisions == 2.5 && held.barostat && held.pressure == 0.5 && held.startFile == "some/final.xyz");
        CHECK(held.canonical() && !RunConfig().canonical() && !RunConfig().barostat);
        std::ostringstream out;
        writeConfig(out, {held});
        std::istringstream again(out.str());
        RunConfig back = readConfig(again)[0];
        CHECK(back.thermostat == "andersen" && back.collisions == 2.5 && back.barostat && back.pressure == 0.5 && back.startFile == held.startFile);
        RunConfig wrong = small("MD", 10, 10);
        wrong.thermostat = "magic";
        CHECK_THROWS(wrong.validate(), std::invalid_argument);
        wrong = small("MD", 10, 10);
        wrong.barostat = true;
        wrong.endDensity = 0.5;
        CHECK_THROWS(wrong.validate(), std::invalid_argument);
        CHECK(process("isobar").barostat && process("isobar").canonical());

        // a liquid let go at a pressure above its own: the box shrinks until the mean pressure is the one asked for
        RunConfig c = small("MD", 3000, 30000);
        c.cells = 3;
        c.temperature = 1.0;
        c.density = 0.80;       // P* is about 1 here
        c.thermostat = "andersen";
        c.barostat = true;
        c.pressure = 2.0;
        Run squeezed(c, SimulationFactory::standard());
        squeezed.start();
        squeezed.wait();
        CHECK(squeezed.state() == Run::State::FINISHED && squeezed.holdsPressure());
        std::vector<Sample> samples = squeezed.samples();
        double pressure = 0, density = 0, temperature = 0;
        size_t late = 0;
        for (const Sample& s : samples)
            if (s.step > 18000) {
                pressure += s.pressure + s.pressureCorrection;
                density += s.density;
                temperature += s.temperature;
                ++late;
            }
        pressure /= late;
        density /= late;
        temperature /= late;
        std::printf("  asked P* = 2.0 at T* = 1.0 from rho* = 0.80: P* = %.2f, rho* = %.3f, T* = %.3f\n", pressure, density, temperature);
        CHECK_CLOSE(pressure, 2.0, 0.3);
        CHECK(density > 0.83 && density < 0.90);
        CHECK_CLOSE(temperature, 1.0, 0.04);
        CHECK(squeezed.radialDistribution().configurations() == 0);   // g(r) summed over a changing box would mean nothing
        Summary summary = summarize(squeezed);
        CHECK(summary.acceptance < 0 && summary.energyDrift == 0);   // molecular dynamics, but not at constant energy

        // an endless run is switched to constant pressure and back
        RunConfig live = small("MD", 0, 1);
        live.cells = 3;
        live.temperature = 1.0;
        live.density = 0.80;
        live.thermostat = "andersen";
        live.endless = true;
        Run going(live, SimulationFactory::standard());
        going.start();
        going.steerAtPressure(1.0, 3.0);
        CHECK(going.holdsPressure() && going.wantedPressure() == 3.0);
        CHECK(waitFor([&] { return going.lastFrame().sample.density > 0.84; }, 20000));
        going.steer(1.0, 0.80);
        CHECK(!going.holdsPressure());
        CHECK(waitFor([&] { return std::fabs(going.lastFrame().sample.density - 0.80) < 1e-6; }, 20000));
        going.stop();
        going.wait();
        CHECK_THROWS(squeezed.steerAtPressure(1.0, 1.0), std::logic_error);

        // a run that starts where another one ended
        RunConfig first = small("MD", 500, 1500);
        first.cells = 3;
        first.name = "first";
        Run one(first, SimulationFactory::standard());
        one.start();
        one.wait();
        fs::path file = fs::temp_directory_path() / "argon_test_start.xyz";
        writeConfiguration(file.string(), one.snapshot());
        RunConfig second = first;
        second.name = "second";
        second.startFile = file.string();
        Run two(second, SimulationFactory::standard());
        Snapshot ended = one.snapshot(), begun = two.snapshot();
        CHECK(begun.positions.size() == 108);
        CHECK((begun.positions[17] - ended.positions[17]).norm() < 1e-6 && (begun.velocities[17] - ended.velocities[17]).norm() < 1e-6);
        CHECK(std::fabs(two.lastFrame().sample.potential - one.lastFrame().sample.potential) < 1e-3);   // the same atoms, the same energy
        CHECK(two.lastFrame().sample.order < 0.5);        // a liquid from the first step, not a lattice
        two.start();
        two.wait();
        CHECK(two.state() == Run::State::FINISHED);
        // into a denser box: the arrangement is kept, the box is the run's own
        second.density = 0.90;
        Run denser(second, SimulationFactory::standard());
        CHECK_CLOSE(denser.snapshot().boxLength, std::cbrt(108 / 0.90), 1e-9);
        CHECK((denser.snapshot().positions[17] - ended.positions[17] * std::cbrt(first.density / 0.90)).norm() < 1e-6);
        // the wrong number of atoms, or no file
        second.cells = 2;
        CHECK_THROWS(Run(second, SimulationFactory::standard()), std::invalid_argument);
        second.cells = 3;
        second.startFile = "/no/such/final.xyz";
        CHECK_THROWS(Run(second, SimulationFactory::standard()), std::runtime_error);
        fs::remove(file);
    }

    section("summaries and files");
    {
        RunManager manager;
        RunConfig md = small("MD", 2000, 4000), mc = small("MC", 500, 2000);
        md.cells = mc.cells = 3;
        md.name = "md";
        mc.name = "mc";
        mc.sampleEvery = 1;
        mc.rdfEvery = 10;
        manager.add(md);
        manager.add(mc);
        manager.startAll();
        manager.waitAll({}, 5);
        Summary a = summarize(manager.run(0)), b = summarize(manager.run(1));

        CHECK(a.particles == 108 && a.state == "finished" && a.samples == 400);
        CHECK_CLOSE(a.temperature.value, md.temperature, 0.05);
        CHECK(a.temperature.error > 0);
        CHECK(a.acceptance < 0);
        CHECK(std::fabs(a.energyDrift) < 1e-3 && a.energyFluctuation > 0 && a.energyFluctuation < 1e-3);
        CHECK(a.heatCapacity.value > 1.5 && a.heatCapacity.value < 6);
        CHECK_CLOSE(a.stepSize, md.timeStep, 1e-15);

        CHECK(b.samples == 2000 && b.rdfConfigurations == 200);
        CHECK(b.temperature.value == mc.temperature && b.temperature.error == 0);
        CHECK(b.acceptance > 0.3 && b.acceptance < 0.7);
        CHECK(b.heatCapacity.value > 1.5 && b.heatCapacity.value < 6);
        CHECK(b.correlationTime >= 0.5);

        // the two methods and the two ways of measuring tell the same story
        CHECK_CLOSE(a.energy.value, b.energy.value, 0.15);
        CHECK_CLOSE(b.rdfEnergy, b.energy.value, 0.02);
        CHECK(b.pressure.value < b.pressureModel.value);   // the correction lowers the pressure
        CHECK(b.rdfPeak > 1.0 && b.rdfPeak < 1.2 && b.rdfPeakHeight > 2);

        // a run with no production samples yet gives an empty summary, not a crash
        Run fresh(md, SimulationFactory::standard());
        Summary empty = summarize(fresh);
        CHECK(empty.samples == 0 && empty.state == "ready");

        namespace fs = std::filesystem;
        fs::path folder = fs::temp_directory_path() / "argon_test_framework";
        fs::create_directories(folder);
        writeSamples((folder / "series.dat").string(), manager.run(0).samples(), 108);
        writeRadialDistribution((folder / "rdf.dat").string(), manager.run(1).radialDistribution());
        writeAutocorrelation((folder / "autocorrelation.dat").string(), manager.run(1).samples(), 50);
        writeSummaries((folder / "summary.txt").string(), {a, b});
        writeConfigFile((folder / "runs.cfg").string(), {md, mc});
        auto lines = [](const fs::path& path) {
            std::ifstream in(path);
            std::string line;
            int n = 0;
            while (std::getline(in, line)) ++n;
            return n;
        };
        CHECK(lines(folder / "series.dat") == 601 + 1);
        CHECK(lines(folder / "rdf.dat") == int(manager.run(1).radialDistribution().bins()) + 2);
        CHECK(lines(folder / "autocorrelation.dat") == 51 + 2);
        CHECK(lines(folder / "summary.txt") > 10);
        CHECK(readConfigFile((folder / "runs.cfg").string()).size() == 2);
        CHECK_THROWS(writeSummaries("/no/such/folder/summary.txt", {a}), std::runtime_error);
        fs::remove_all(folder);

        // --- everything a set of runs leaves behind
        fs::path set = fs::temp_directory_path() / "argon_test_results";
        fs::remove_all(set);
        std::vector<Summary> written = writeResults(set.string(), {&manager.run(0), &manager.run(1)});
        CHECK(written.size() == 2 && written[0].config.name == "md");
        for (const char* name : {"summary.txt", "summary.csv", "runs.cfg", "md/series.dat", "md/rdf.dat", "md/autocorrelation.dat",
                                 "md/final.xyz", "mc/series.dat", "mc/final.xyz"})
            CHECK(fs::exists(set / name));
        CHECK(!fs::exists(set / "md" / "frames.bin"));   // neither run recorded frames

        // --- and reading it back.  The time series, by the names of its columns:
        Table series = readTable((set / "md" / "series.dat").string());
        std::vector<Sample> samples = manager.run(0).samples();
        CHECK(series.rows() == 601 && series.names().size() == 16 && series.columns().size() == 16);
        CHECK(series.has("U/N") && series.has("T_wanted") && !series.has("nothing"));
        CHECK(series["step"].back() == double(samples.back().step));
        CHECK_CLOSE(series["T"][300], samples[300].temperature, 1e-8);
        CHECK_CLOSE(series["Phi/N"][300], samples[300].potential / 108, 1e-8);
        std::vector<double> measured = series.where("production", "T");
        CHECK(measured.size() == 400);
        CHECK_CLOSE(Statistics::mean(measured), a.temperature.value, 1e-7);
        CHECK_THROWS(series["nothing"], std::out_of_range);
        try {
            series["nothing"];
        } catch (const std::out_of_range& e) {   // the message says what there is instead
            CHECK(std::string(e.what()).find("P_model") != std::string::npos);
        }

        Table g = readTable((set / "mc" / "rdf.dat").string());
        CHECK(g.rows() == manager.run(1).radialDistribution().bins() && g.names() == std::vector<std::string>({"r", "g"}));
        CHECK_CLOSE(g["g"][g.rows() / 2], manager.run(1).radialDistribution().g(static_cast<unsigned int>(g.rows() / 2)), 1e-6);
        Table lags = readTable((set / "mc" / "autocorrelation.dat").string());
        CHECK(lags.names().size() == 2 && lags["C"].front() == 1.0);

        // the table of results
        std::vector<Record> records = readSummaryTable((set / "summary.csv").string());
        CHECK(records.size() == 2 && records[0].name == "md" && records[0].method == "MD" && records[1].method == "MC");
        const Record& row = find(records, "mc");
        CHECK_CLOSE(row["U"], b.energy.value, 1e-9);
        CHECK_CLOSE(row["U_err"], b.energy.error, 1e-3 * b.energy.error);
        CHECK_CLOSE(row["P"], b.pressure.value, 1e-9);
        CHECK_CLOSE(row["Cv"], b.heatCapacity.value, 1e-6);
        CHECK(row["atoms"] == 108 && row["samples"] == 2000 && row["process"] == 0 && row.has("tau") && !row.has("nothing"));
        CHECK_CLOSE(row["T_kelvin"], Units::kelvin(mc.temperature), 1e-4);
        CHECK_CLOSE(row["U_kJ_per_mol"], Units::kJPerMol(b.energy.value), 1e-6);
        CHECK_THROWS(row["nothing"], std::out_of_range);
        CHECK_THROWS(find(records, "nobody"), std::out_of_range);

        // the atoms of the last moment
        Snapshot last = readConfiguration((set / "md" / "final.xyz").string()), kept = manager.run(0).snapshot();
        CHECK(last.positions.size() == 108 && last.velocities.size() == 108 && last.step == kept.step);
        CHECK_CLOSE(last.boxLength, kept.boxLength, 1e-9);
        CHECK((last.positions[50] - kept.positions[50]).norm() < 1e-7 && (last.velocities[50] - kept.velocities[50]).norm() < 1e-7);

        // files that are not what they should be are refused, with the line
        std::ofstream(set / "bad.dat") << "# a b\n1 2\n3 four\n";
        CHECK_THROWS(readTable((set / "bad.dat").string()), std::runtime_error);
        try {
            readTable((set / "bad.dat").string());
        } catch (const std::runtime_error& e) {
            CHECK(std::string(e.what()).find("line 3") != std::string::npos && std::string(e.what()).find("four") != std::string::npos);
        }
        std::ofstream(set / "bad.dat") << "# a b\n1 2\n3\n";
        CHECK_THROWS(readTable((set / "bad.dat").string()), std::runtime_error);
        std::ofstream(set / "plain.dat") << "1 2 3\n4 5 6\n";   // no names: the columns are numbered
        Table plain = readTable((set / "plain.dat").string());
        CHECK(plain.rows() == 2 && plain.names().size() == 3 && plain["2"][1] == 5);
        CHECK_THROWS(readTable("/no/such/series.dat"), std::runtime_error);
        CHECK_THROWS(readSummaryTable("/no/such/summary.csv"), std::runtime_error);
        std::ofstream(set / "bad.csv") << "name,method,T\nx,MD\n";
        CHECK_THROWS(readSummaryTable((set / "bad.csv").string()), std::runtime_error);
        std::ofstream(set / "bad.csv") << "name,method,T\nx,MD,warm\n";
        CHECK_THROWS(readSummaryTable((set / "bad.csv").string()), std::runtime_error);
        std::ofstream(set / "bad.xyz") << "3\nno box here\nAr 0 0 0\n";
        CHECK_THROWS(readConfiguration((set / "bad.xyz").string()), std::runtime_error);
        std::ofstream(set / "bad.xyz") << "3\nLattice=\"5 0 0 0 5 0 0 0 5\"\nAr 0 0 0\n";   // two atoms short
        CHECK_THROWS(readConfiguration((set / "bad.xyz").string()), std::runtime_error);
        CHECK_THROWS(readConfiguration("/no/such/final.xyz"), std::runtime_error);
        CHECK_THROWS(Table({"a", "b"}, {{1.0, 2.0}}), std::invalid_argument);
        CHECK_THROWS(Table({"a", "b"}, {{1.0, 2.0}, {1.0}}), std::invalid_argument);
        fs::remove_all(set);
    }

    return report("test_framework");
}
