// The two interfaces that the framework is built on.
//
// Simulation is what the molecular dynamics and the Monte Carlo classes
// implement: something that moves a System forward by one unit of work and can
// report the observables of the present configuration.
//
// Observer is what the post-processing classes implement: something that is
// shown the System every so many steps and measures what it likes.
//
// Neither needs to know about threads, the GUI or files.  A Run (Run.h) calls
// advance() and observe() from one thread and never at the same time.
#ifndef SIMULATION_H
#define SIMULATION_H
#include <stdexcept>
#include <string>

class System;

// The observables at one moment.  Everything is in Lennard-Jones units and for
// the whole box, not per atom.
struct Sample {
    unsigned long step = 0;       // MD time steps or MC sweeps since the run began
    double time = 0;              // MD: time in units of t0.  MC: the same as step
    double temperature = 0;       // MD: 2K/(3N-3) at this moment.  MC: the temperature of the chain
    double kinetic = 0;           // MD: kinetic energy at this moment.  MC: 3/2 N T
    double potential = 0;         // potential energy of the cut and shifted model
    double virial = 0;            // -1/2 sum r.F of the model
    double pressure = 0;          // N T / V - (2/3) virial / V with the temperature above
    double energyCorrection = 0;  // add to potential for the full Lennard-Jones estimate
    double pressureCorrection = 0;   // add to pressure for the full Lennard-Jones estimate
    double acceptance = -1;       // MC: accepted fraction of the last sweep.  MD: -1
    double stepSize = 0;          // MD: time step.  MC: largest displacement
    bool production = false;      // false while warming up

    // filled in by the Run, for following a system from one phase to another
    double density = 0;           // N / V at this moment
    double wanted = 0;            // the temperature the run asks for at this moment
    double order = 0;             // how crystalline (bond order Q6): 1 for perfect fcc, about 0 for a fluid
    double neighbours = 0;        // mean number of atoms within the cutoff of an atom
};

class Simulation {
public:
    enum class Phase { WARMUP, PRODUCTION };

    virtual ~Simulation() = default;

    // "MD", "MC", ... the name used in configuration files
    virtual std::string method() const = 0;

    // One unit of work: an MD time step or an MC sweep of N attempted moves.
    // During WARMUP the simulation may steer itself (rescale velocities, tune
    // the step size).  During PRODUCTION it must not.
    virtual void advance(Phase phase) = 0;

    // The observables of the configuration as it is now.  step, time and
    // production are filled in by the Run.
    virtual Sample sample() const = 0;

    // The system being simulated
    virtual const System& system() const = 0;

    // Asks for another temperature from now on.  A run that heats or cools
    // its system calls this every few steps.  Molecular dynamics moves the
    // velocities towards it, Monte Carlo samples at it.  A method that cannot
    // change its temperature keeps this default.
    virtual void setTemperature(double temperature) {
        (void)temperature;
        throw std::logic_error(method() + " cannot change its temperature during a run");
    }
};

class Observer {
public:
    virtual ~Observer() = default;

    // Called from the thread that runs the simulation, between two steps.
    virtual void observe(const System& system, const Sample& sample) = 0;
};

#endif
