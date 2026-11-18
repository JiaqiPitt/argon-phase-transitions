// Molecular dynamics: velocity Verlet at constant energy (ACP 18.3.1).
//
// While warming up, the velocities are rescaled towards the wanted temperature
// (ACP 18.3.2), using the mean temperature since the last rescaling.  The
// first rescaling comes after rescaleEvery steps and the wait doubles each
// time: 200, 400, 800, ...  The early ones take out the heat of the melting
// lattice quickly, the late ones average over a long stretch and set the
// energy accurately.  In production nothing is rescaled and the total energy
// should stay constant.
//
// With a heat bath (setBath) the run is at constant temperature instead, in
// warm-up and in production alike: after every step each atom has a small
// chance of colliding with the bath, which gives it a new velocity drawn from
// the Maxwell distribution of the wanted temperature (Andersen, J. Chem.
// Phys. 72, 2384 (1980)).  That samples the canonical ensemble, which
// rescaling does not; the price is that the atoms no longer follow Newton's
// equations between collisions only, so diffusion comes out too slow.
#ifndef MOLECULARDYNAMICS_H
#define MOLECULARDYNAMICS_H
#include "Simulation.h"
#include "System.h"
#include <random>

class MolecularDynamics : public Simulation {
public:
    MolecularDynamics(System& system, double timeStep, double temperature, unsigned int rescaleEvery = 200);

    std::string method() const override { return "MD"; }
    void advance(Phase phase) override;
    Sample sample() const override;
    const System& system() const override { return _system; }

    // A thermostat for runs that change their temperature: every call moves
    // the kinetic temperature a quarter of the way to the wanted one.  Called
    // every few steps this holds the temperature without freezing its
    // fluctuations completely.
    // With a heat bath the wanted temperature is simply that of the bath.
    void setTemperature(double temperature) override;

    // Couples the atoms to a heat bath: `collisions` per atom and unit of time
    // (one per t0 thermalises in a few t0 and leaves the motion recognisable).
    // 0 uncouples it.
    void setBath(double collisions, unsigned int seed);
    double bath() const { return _bath; }

    double timeStep() const { return _dt; }
    double time() const { return _time; }

    // One velocity Verlet step, with no rescaling
    void step();

private:
    System& _system;
    double _dt;
    double _target;                // wanted temperature
    unsigned long _wait;           // steps until the next rescaling
    double _time = 0;
    unsigned long _count = 0;      // steps since the last rescaling
    unsigned long _used = 0;       // of which this many are in the sums
    double _sumK = 0;              // kinetic energy and its square, summed
    double _sumK2 = 0;
    double _bath = 0;              // collisions with the heat bath per atom and unit of time
    std::mt19937_64 _random;
};

#endif
