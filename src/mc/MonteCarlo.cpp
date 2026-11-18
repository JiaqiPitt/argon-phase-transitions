#include "MonteCarlo.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

MonteCarlo::MonteCarlo(System& system, double temperature, double displacement, unsigned int seed)
    : _system(system), _temperature(temperature), _displacement(displacement), _engine(seed) {
    if (!(temperature > 0)) throw std::invalid_argument("MonteCarlo: the temperature must be positive");
    if (!(displacement > 0)) throw std::invalid_argument("MonteCarlo: the displacement must be positive");
    _displacement = std::min(_displacement, 0.5 * _system.boxLength());
    _system.computeForces();
}

bool MonteCarlo::move() {
    unsigned int i = static_cast<unsigned int>(_uniform(_engine) * _system.size());
    if (i >= _system.size()) i = _system.size() - 1;
    System::Vector shift(2.0 * _uniform(_engine) - 1.0, 2.0 * _uniform(_engine) - 1.0, 2.0 * _uniform(_engine) - 1.0);
    System::Move trial = _system.tryMove(i, _system.position(i) + _displacement * shift);
    if (trial.dPotential > 0 && _uniform(_engine) >= std::exp(-trial.dPotential / _temperature)) return false;
    _system.accept(trial);
    return true;
}

void MonteCarlo::advance(Phase phase) {
    const unsigned int n = _system.size();
    unsigned int accepted = 0;
    for (unsigned int k = 0; k < n; ++k)
        if (move()) ++accepted;
    _acceptance = double(accepted) / n;
    ++_sweeps;

    // The energy is kept up to date move by move; recalculate it now and then
    // so that rounding errors cannot build up.
    if (_sweeps % REFRESH == 0) _system.computeForces();

    if (phase == Phase::WARMUP || _driven) {
        _displacement *= _acceptance > TARGET ? 1.02 : 0.98;
        _displacement = std::clamp(_displacement, 1e-3, 0.5 * _system.boxLength());
    }
}

void MonteCarlo::setTemperature(double temperature) {
    if (!(temperature > 0)) throw std::invalid_argument("MonteCarlo: the temperature must be positive");
    _temperature = temperature;
    _driven = true;
}

Sample MonteCarlo::sample() const {
    Sample s;
    s.time = double(_sweeps);
    s.temperature = _temperature;
    s.kinetic = 1.5 * _system.size() * _temperature;
    s.potential = _system.potentialEnergy();
    s.virial = _system.virial();
    s.pressure = _system.pressure(_temperature);
    s.energyCorrection = _system.energyCorrection();
    s.pressureCorrection = -2.0 / 3.0 * _system.virialCorrection() / _system.volume();
    s.acceptance = _acceptance;
    s.stepSize = _displacement;
    return s;
}
