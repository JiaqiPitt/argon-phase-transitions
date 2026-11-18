#include "MolecularDynamics.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

MolecularDynamics::MolecularDynamics(System& system, double timeStep, double temperature, unsigned int rescaleEvery)
    : _system(system), _dt(timeStep), _target(temperature), _wait(rescaleEvery) {
    if (!(timeStep > 0)) throw std::invalid_argument("MolecularDynamics: the time step must be positive");
    if (!(temperature > 0)) throw std::invalid_argument("MolecularDynamics: the temperature must be positive");
    if (rescaleEvery == 0) throw std::invalid_argument("MolecularDynamics: rescaleEvery must be at least 1");
    _system.computeForces();
}

// v(t + dt/2) = v(t) + (dt/2) F(t)
// r(t + dt)   = r(t) + dt v(t + dt/2)
// v(t + dt)   = v(t + dt/2) + (dt/2) F(t + dt)
void MolecularDynamics::step() {
    const unsigned int n = _system.size();
    const double half = 0.5 * _dt;
    {
        const std::vector<System::Vector>& f = _system.forces();
        for (unsigned int i = 0; i < n; ++i) {
            System::Vector v = _system.velocity(i) + half * f[i];
            _system.setVelocity(i, v);
            _system.setPosition(i, _system.position(i) + _dt * v);
        }
    }
    _system.computeForces();
    const std::vector<System::Vector>& f = _system.forces();
    for (unsigned int i = 0; i < n; ++i) _system.setVelocity(i, _system.velocity(i) + half * f[i]);
    _time += _dt;

    if (_bath > 0) {   // collisions with the heat bath
        std::uniform_real_distribution<double> chance(0.0, 1.0);
        std::normal_distribution<double> maxwell(0.0, std::sqrt(_target));
        const double likely = _bath * _dt;
        for (unsigned int i = 0; i < n; ++i)
            if (chance(_random) < likely) _system.setVelocity(i, System::Vector(maxwell(_random), maxwell(_random), maxwell(_random)));
    }
}

void MolecularDynamics::setBath(double collisions, unsigned int seed) {
    if (collisions < 0) throw std::invalid_argument("MolecularDynamics: the collision rate cannot be negative");
    _bath = collisions;
    _random.seed(seed);
}

void MolecularDynamics::advance(Phase phase) {
    step();
    if (phase != Phase::WARMUP || _bath > 0) return;   // the bath sets the temperature by itself

    ++_count;
    if (_count > _wait / 4) {   // the first quarter is for settling after the last rescaling
        double k = _system.kineticEnergy();
        _sumK += k;
        _sumK2 += k * k;
        ++_used;
    }
    if (_count < _wait) return;

    // Rescaling the kinetic energy by a factor puts energy in, but once the
    // system has settled only the part (3N/2) / C_V of it is still kinetic.
    // So the correction is made larger by C_V / (3N/2), with C_V from the
    // fluctuations of K at constant energy,
    //     <dK^2> / <K>^2 = (2 / f) (1 - f / (2 C_V)),    f = 3N - 3.
    const double f = 3.0 * _system.size() - 3.0;
    double mean = _sumK / _used, variance = _sumK2 / _used - mean * mean;
    double average = 2.0 * mean / f;   // mean temperature
    double x = std::clamp(0.5 * f * variance / (mean * mean), 0.0, 0.5);
    double factor = 1.0 + (_target / average - 1.0) / (1.0 - x);
    _system.rescale(_system.temperature() * std::max(factor, 0.25));

    _sumK = _sumK2 = 0;
    _used = _count = 0;
    _wait *= 2;
}

void MolecularDynamics::setTemperature(double temperature) {
    if (!(temperature > 0)) throw std::invalid_argument("MolecularDynamics: the temperature must be positive");
    _target = temperature;
    if (_bath > 0) return;
    double now = _system.temperature();
    _system.rescale(now + 0.25 * (temperature - now));
}

Sample MolecularDynamics::sample() const {
    Sample s;
    s.time = _time;
    s.temperature = _system.temperature();
    s.kinetic = _system.kineticEnergy();
    s.potential = _system.potentialEnergy();
    s.virial = _system.virial();
    s.pressure = _system.pressure(s.temperature);
    s.energyCorrection = _system.energyCorrection();
    s.pressureCorrection = -2.0 / 3.0 * _system.virialCorrection() / _system.volume();
    s.stepSize = _dt;
    return s;
}
