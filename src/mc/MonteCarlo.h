// Markov chain Monte Carlo: Metropolis sampling of exp(-Phi / T), moving one
// atom at a time.
//
// One call of advance() is a sweep of N attempted moves.  A move shifts a
// randomly chosen atom by up to +-displacement in x, y and z and is accepted
// with probability min(1, exp(-dPhi / T)).  While warming up, the displacement
// is tuned towards an acceptance of one half; in production it is fixed, so
// that the chain satisfies detailed balance.
#ifndef MONTECARLO_H
#define MONTECARLO_H
#include "Simulation.h"
#include "System.h"
#include <random>

class MonteCarlo : public Simulation {
public:
    MonteCarlo(System& system, double temperature, double displacement, unsigned int seed = 1);

    std::string method() const override { return "MC"; }
    void advance(Phase phase) override;
    Sample sample() const override;
    const System& system() const override { return _system; }

    // The chain goes on at another temperature.  From then on the step size
    // keeps adapting, because the right step depends on the temperature.
    void setTemperature(double temperature) override;

    double temperature() const { return _temperature; }
    double displacement() const { return _displacement; }
    double acceptance() const { return _acceptance; }      // of the last sweep
    unsigned long sweeps() const { return _sweeps; }

    // One attempted move.  Returns true if it was accepted.
    bool move();

private:
    static constexpr double TARGET = 0.5;         // acceptance aimed at while warming up
    static constexpr unsigned int REFRESH = 100;  // sweeps between full recalculations of the energy

    System& _system;
    double _temperature;
    double _displacement;
    double _acceptance = 0;
    bool _driven = false;          // the temperature is being changed from outside
    unsigned long _sweeps = 0;
    std::mt19937_64 _engine;
    std::uniform_real_distribution<double> _uniform{0.0, 1.0};
};

#endif
