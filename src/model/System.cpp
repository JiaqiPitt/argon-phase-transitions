#include "System.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>

namespace {

// Lennard-Jones energy u and r.F = w of a pair at squared distance r2
inline void pairTerms(double r2, double& u, double& w) {
    double ir2 = 1.0 / r2, ir6 = ir2 * ir2 * ir2;
    u = 4.0 * ir6 * (ir6 - 1.0);
    w = 24.0 * ir6 * (2.0 * ir6 - 1.0);
}

inline double fold(double x, double L) {
    x -= L * std::floor(x / L);
    return x < L ? x : 0.0;
}

}   // namespace

System::System(unsigned int nCells, double density, double temperature, unsigned int seed, double cutoff, Start start)
    : _n(4 * nCells * nCells * nCells) {
    if (nCells == 0) throw std::invalid_argument("System: nCells must be at least 1");
    if (!(density > 0)) throw std::invalid_argument("System: the density must be positive");
    if (!(temperature > 0)) throw std::invalid_argument("System: the temperature must be positive");
    if (!(cutoff > 0)) throw std::invalid_argument("System: the cutoff must be positive");

    _length = std::cbrt(_n / density);
    _cutoffWanted = cutoff;
    fitCutoff();
    _r.resize(_n);
    _v.resize(_n);
    _f.resize(_n);

    if (start == Start::FCC) placeOnLattice(nCells);
    else placeAtRandom(seed);

    // Maxwell-Boltzmann velocities with no net momentum, then the exact temperature
    std::mt19937_64 engine(seed);
    std::normal_distribution<double> gauss(0.0, std::sqrt(temperature));
    Vector mean = Vector::Zero();
    for (Vector& v : _v) {
        v = Vector(gauss(engine), gauss(engine), gauss(engine));
        mean += v;
    }
    mean /= _n;
    for (Vector& v : _v) v -= mean;
    rescale(temperature);

    computeForces();
}

// The cutoff may not be more than half the box
void System::fitCutoff() {
    _cutoff = std::min(_cutoffWanted, 0.5 * _length);
    _cutoff2 = _cutoff * _cutoff;
    _shift = pairPotential(_cutoff);
}

void System::setDensity(double density) {
    if (!(density > 0)) throw std::invalid_argument("System: the density must be positive");
    const double length = std::cbrt(_n / density), factor = length / _length;
    _length = length;
    for (Vector& r : _r) r = wrap(r * factor);
    fitCutoff();
    computeForces();
}

// Face-centred cubic: four atoms in each of the nCells^3 cubes
void System::placeOnLattice(unsigned int nCells) {
    static const double BASIS[4][3] = {{0.0, 0.0, 0.0}, {0.5, 0.5, 0.0}, {0.5, 0.0, 0.5}, {0.0, 0.5, 0.5}};
    const double a = _length / nCells;
    unsigned int k = 0;
    for (unsigned int ix = 0; ix < nCells; ++ix)
        for (unsigned int iy = 0; iy < nCells; ++iy)
            for (unsigned int iz = 0; iz < nCells; ++iz)
                for (const double* b : BASIS)
                    _r[k++] = Vector((ix + b[0] + 0.25) * a, (iy + b[1] + 0.25) * a, (iz + b[2] + 0.25) * a);
}

// Random points, none closer than 0.9 sigma to another.  Only works for a gas.
void System::placeAtRandom(unsigned int seed) {
    const double CLOSEST2 = 0.9 * 0.9;
    const int TRIES = 10000;
    std::mt19937_64 engine(seed + 7919u);
    std::uniform_real_distribution<double> uniform(0.0, _length);
    for (unsigned int i = 0; i < _n; ++i) {
        bool placed = false;
        for (int t = 0; t < TRIES && !placed; ++t) {
            Vector p(uniform(engine), uniform(engine), uniform(engine));
            placed = true;
            for (unsigned int j = 0; j < i && placed; ++j)
                if (minimumImage(p - _r[j]).squaredNorm() < CLOSEST2) placed = false;
            if (placed) _r[i] = p;
        }
        if (!placed) throw std::runtime_error("System: a random start does not fit at this density, use the FCC start");
    }
}

const System::Vector& System::force(unsigned int i) const {
    if (!_forcesValid) throw std::logic_error("System: the forces are out of date, call computeForces()");
    return _f[i];
}

const std::vector<System::Vector>& System::forces() const {
    if (!_forcesValid) throw std::logic_error("System: the forces are out of date, call computeForces()");
    return _f;
}

System::Vector System::wrap(const Vector& r) const {
    return Vector(fold(r[0], _length), fold(r[1], _length), fold(r[2], _length));
}

System::Vector System::minimumImage(const Vector& d) const {
    const double L = _length;
    return Vector(d[0] - L * std::rint(d[0] / L), d[1] - L * std::rint(d[1] / L), d[2] - L * std::rint(d[2] / L));
}

System::Vector System::separation(unsigned int i, unsigned int j) const {
    return minimumImage(_r[i] - _r[j]);
}

void System::setPosition(unsigned int i, const Vector& r) {
    _r[i] = wrap(r);
    _energyValid = false;
    _forcesValid = false;
}

// All pairs, each one once.  Fills the forces, the potential energy, the
// virial and the number of pairs inside the cutoff.
void System::computeForces() {
    const double L = _length, iL = 1.0 / L;
    for (Vector& f : _f) f.setZero();
    double potential = 0, rF = 0;
    long pairs = 0;
    for (unsigned int i = 0; i + 1 < _n; ++i) {
        const double xi = _r[i][0], yi = _r[i][1], zi = _r[i][2];
        double fx = 0, fy = 0, fz = 0;
        for (unsigned int j = i + 1; j < _n; ++j) {
            double dx = xi - _r[j][0], dy = yi - _r[j][1], dz = zi - _r[j][2];
            dx -= L * std::rint(dx * iL);
            dy -= L * std::rint(dy * iL);
            dz -= L * std::rint(dz * iL);
            double r2 = dx * dx + dy * dy + dz * dz;
            if (r2 < _cutoff2) {
                double u, w;
                pairTerms(r2, u, w);
                potential += u - _shift;
                rF += w;
                ++pairs;
                double s = w / r2;          // F = s d
                fx += s * dx;
                fy += s * dy;
                fz += s * dz;
                _f[j][0] -= s * dx;
                _f[j][1] -= s * dy;
                _f[j][2] -= s * dz;
            }
        }
        _f[i][0] += fx;
        _f[i][1] += fy;
        _f[i][2] += fz;
    }
    _potential = potential;
    _virial = -0.5 * rF;
    _pairs = pairs;
    _energyValid = true;
    _forcesValid = true;
}

System::Move System::tryMove(unsigned int i, const Vector& newPosition) const {
    checkEnergy();
    Move move{i, wrap(newPosition), 0.0, 0.0, 0};
    const double L = _length, iL = 1.0 / L;
    const Vector& before = _r[i];
    const Vector& after = move.position;
    double du = 0, dw = 0;
    long dp = 0;
    for (unsigned int j = 0; j < _n; ++j) {
        if (j == i) continue;
        const Vector& other = _r[j];
        double u, w;

        double dx = before[0] - other[0], dy = before[1] - other[1], dz = before[2] - other[2];
        dx -= L * std::rint(dx * iL);
        dy -= L * std::rint(dy * iL);
        dz -= L * std::rint(dz * iL);
        double r2 = dx * dx + dy * dy + dz * dz;
        if (r2 < _cutoff2) {
            pairTerms(r2, u, w);
            du -= u - _shift;
            dw -= w;
            --dp;
        }

        dx = after[0] - other[0], dy = after[1] - other[1], dz = after[2] - other[2];
        dx -= L * std::rint(dx * iL);
        dy -= L * std::rint(dy * iL);
        dz -= L * std::rint(dz * iL);
        r2 = dx * dx + dy * dy + dz * dz;
        if (r2 < _cutoff2) {
            pairTerms(r2, u, w);
            du += u - _shift;
            dw += w;
            ++dp;
        }
    }
    move.dPotential = du;
    move.dVirial = -0.5 * dw;
    move.dPairs = dp;
    return move;
}

void System::accept(const Move& move) {
    checkEnergy();
    _r[move.index] = move.position;
    _potential += move.dPotential;
    _virial += move.dVirial;
    _pairs += move.dPairs;
    _forcesValid = false;
}

void System::checkEnergy() const {
    if (!_energyValid) throw std::logic_error("System: the positions have changed, call computeForces() first");
}

double System::kineticEnergy() const {
    double sum = 0;
    for (const Vector& v : _v) sum += v.squaredNorm();
    return 0.5 * sum;
}

double System::potentialEnergy() const {
    checkEnergy();
    return _potential;
}

double System::virial() const {
    checkEnergy();
    return _virial;
}

double System::temperature() const {
    return 2.0 * kineticEnergy() / (3.0 * _n - 3.0);
}

double System::pressure(double temperature) const {
    return (_n * temperature - 2.0 / 3.0 * virial()) / volume();
}

long System::pairsInRange() const {
    checkEnergy();
    return _pairs;
}

double System::energyCorrection() const {
    checkEnergy();
    const double rc3 = 1.0 / (_cutoff * _cutoff2), rc9 = rc3 * rc3 * rc3;
    double tail = 8.0 / 3.0 * std::numbers::pi * _n * density() * (rc9 / 3.0 - rc3);
    return _pairs * _shift + tail;
}

double System::virialCorrection() const {
    const double rc3 = 1.0 / (_cutoff * _cutoff2), rc9 = rc3 * rc3 * rc3;
    return -8.0 * std::numbers::pi * _n * density() * (2.0 / 3.0 * rc9 - rc3);
}

void System::rescale(double temperature) {
    double now = this->temperature();
    if (!(now > 0)) throw std::logic_error("System: cannot rescale velocities that are all zero");
    double factor = std::sqrt(temperature / now);
    for (Vector& v : _v) v *= factor;
}

double System::pairPotential(double r) {
    double ir6 = 1.0 / (r * r * r * r * r * r);
    return 4.0 * ir6 * (ir6 - 1.0);
}

double System::pairVirial(double r) {
    double ir6 = 1.0 / (r * r * r * r * r * r);
    return 24.0 * ir6 * (2.0 * ir6 - 1.0);
}
