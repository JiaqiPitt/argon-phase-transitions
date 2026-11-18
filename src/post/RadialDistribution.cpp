#include "RadialDistribution.h"
#include "System.h"
#include <cmath>
#include <numbers>
#include <stdexcept>

using std::numbers::pi;

RadialDistribution::RadialDistribution(double rMax, double binWidth) : _width(binWidth) {
    if (!(binWidth > 0) || !(rMax > binWidth)) throw std::invalid_argument("RadialDistribution: bad range or bin width");
    _counts.assign(static_cast<size_t>(std::floor(rMax / binWidth + 1e-9)), 0.0);
}

void RadialDistribution::observe(const System& system, const Sample& sample) {
    if (sample.production) add(system);
}

void RadialDistribution::add(const System& system) {
    if (rMax() > 0.5 * system.boxLength() * (1 + 1e-9))
        throw std::invalid_argument("RadialDistribution: rMax is more than half the box length");
    if (_configurations == 0) {
        _n = system.size();
        _volume = system.volume();
    } else if (_n != system.size() || std::fabs(_volume - system.volume()) > 1e-9 * _volume) {
        throw std::invalid_argument("RadialDistribution: the system has changed size");
    }

    const std::vector<System::Vector>& r = system.positions();
    const double L = system.boxLength(), iL = 1.0 / L, r2Max = rMax() * rMax(), iWidth = 1.0 / _width;
    const size_t nBins = _counts.size();
    for (unsigned int i = 0; i + 1 < _n; ++i) {
        for (unsigned int j = i + 1; j < _n; ++j) {
            double dx = r[i][0] - r[j][0], dy = r[i][1] - r[j][1], dz = r[i][2] - r[j][2];
            dx -= L * std::rint(dx * iL);
            dy -= L * std::rint(dy * iL);
            dz -= L * std::rint(dz * iL);
            double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < r2Max) {
                size_t bin = static_cast<size_t>(std::sqrt(d2) * iWidth);
                if (bin < nBins) _counts[bin] += 1.0;
            }
        }
    }
    ++_configurations;
}

double RadialDistribution::g(unsigned int bin) const {
    if (_configurations == 0) return 0;
    double lo = bin * _width, hi = lo + _width;
    double shell = 4.0 / 3.0 * pi * (hi * hi * hi - lo * lo * lo);
    double pairs = _counts[bin] / _configurations;
    return 2.0 * _volume / (double(_n) * (_n - 1)) * pairs / shell;
}

double RadialDistribution::neighbours(double r) const {
    if (_configurations == 0) return 0;
    double pairs = 0;
    for (unsigned int b = 0; b < bins() && (b + 1) * _width <= r + 1e-12; ++b) pairs += _counts[b];
    return 2.0 * pairs / _configurations / _n;
}

RadialDistribution RadialDistribution::merged(unsigned int factor) const {
    if (factor == 0) throw std::invalid_argument("RadialDistribution: cannot merge by zero");
    RadialDistribution coarse(*this);
    coarse._width = _width * factor;
    coarse._counts.assign(_counts.size() / factor, 0.0);
    for (size_t bin = 0; bin < coarse._counts.size() * factor; ++bin) coarse._counts[bin / factor] += _counts[bin];
    return coarse;
}

// In both integrals g is taken constant across a bin and the rest is
// integrated exactly:
//   int u r^2 dr    = 4 [ (a^-9 - b^-9) / 9 - (a^-3 - b^-3) / 3 ]
//   int u' r^3 dr   = -24 [ 2 (a^-9 - b^-9) / 9 - (a^-3 - b^-3) / 3 ]
// g is normalised with N (N - 1), so that it is 1 for atoms that ignore each
// other.  The density of partners around an atom is then g (N - 1) / V, which
// is why the measured part carries a factor (N - 1) / N.  With it, the sums
// below are the same sums over pairs that the simulation does directly.
double RadialDistribution::potentialPerAtom() const {
    if (_configurations == 0) return 0;
    const double rho = _n / _volume, finite = double(_n - 1) / _n;
    double sum = 0;
    for (unsigned int bin = 0; bin < bins(); ++bin) {
        if (_counts[bin] == 0) continue;
        double a = bin * _width, b = a + _width;
        double a3 = 1 / (a * a * a), b3 = 1 / (b * b * b);
        sum += g(bin) * 4.0 * ((a3 * a3 * a3 - b3 * b3 * b3) / 9.0 - (a3 - b3) / 3.0);
    }
    double m3 = 1 / (rMax() * rMax() * rMax());
    double tail = 4.0 * (m3 * m3 * m3 / 9.0 - m3 / 3.0);
    return 2.0 * pi * rho * (finite * sum + tail);
}

double RadialDistribution::pressure(double temperature) const {
    if (_configurations == 0) return 0;
    const double rho = _n / _volume, finite = double(_n - 1) / _n;
    double sum = 0;
    for (unsigned int bin = 0; bin < bins(); ++bin) {
        if (_counts[bin] == 0) continue;
        double a = bin * _width, b = a + _width;
        double a3 = 1 / (a * a * a), b3 = 1 / (b * b * b);
        sum += g(bin) * -24.0 * (2.0 * (a3 * a3 * a3 - b3 * b3 * b3) / 9.0 - (a3 - b3) / 3.0);
    }
    double m3 = 1 / (rMax() * rMax() * rMax());
    double tail = -24.0 * (2.0 * m3 * m3 * m3 / 9.0 - m3 / 3.0);
    return rho * temperature - 2.0 * pi / 3.0 * rho * rho * (finite * sum + tail);
}
