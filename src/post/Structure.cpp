#include "Structure.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace Structure {

double crystalOrder(const System& system) {
    const double cells = std::round(std::cbrt(system.size() / 4.0));
    const double k = 2.0 * std::numbers::pi * cells / system.boxLength();
    std::complex<double> sum = 0;
    for (const System::Vector& r : system.positions()) sum += std::polar(1.0, k * (r[0] + r[1] + r[2]));
    return std::abs(sum) / system.size();
}

double bondOrder(const std::vector<System::Vector>& positions, double boxLength) {
    const size_t n = positions.size();
    const double L = boxLength, iL = 1.0 / L, reach = std::min(1.4, 0.5 * L), reach2 = reach * reach;
    // sums over bonds of P6m(z) (x + iy)^m, which is the spherical harmonic
    // Y6m without its constant factor
    std::complex<double> sum[7] = {};
    size_t bonds = 0;
    for (size_t i = 0; i + 1 < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            double dx = positions[i][0] - positions[j][0], dy = positions[i][1] - positions[j][1],
                   dz = positions[i][2] - positions[j][2];
            dx -= L * std::rint(dx * iL);
            dy -= L * std::rint(dy * iL);
            dz -= L * std::rint(dz * iL);
            double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 >= reach2 || d2 == 0) continue;
            const double r = std::sqrt(d2), z = dz / r, z2 = z * z;
            const std::complex<double> xy(dx / r, dy / r);
            const double p[7] = {(231 * z2 * z2 * z2 - 315 * z2 * z2 + 105 * z2 - 5) / 16,
                                 21.0 / 8 * z * (33 * z2 * z2 - 30 * z2 + 5),
                                 105.0 / 8 * (33 * z2 * z2 - 18 * z2 + 1),
                                 315.0 / 2 * z * (11 * z2 - 3),
                                 945.0 / 2 * (11 * z2 - 1),
                                 10395 * z,
                                 10395};
            std::complex<double> power = 1;
            for (int m = 0; m <= 6; ++m) {
                sum[m] += p[m] * power;
                power *= xy;
            }
            ++bonds;
        }
    }
    if (bonds == 0) return 0;
    // Q6^2 = sum over m = -6 ... 6 of (6 - |m|)! / (6 + |m|)! |mean|^2
    const double weight[7] = {1.0, 1.0 / 42, 1.0 / 1680, 1.0 / 60480, 1.0 / 1814400, 1.0 / 39916800, 1.0 / 479001600};
    double q2 = 0;
    for (int m = 0; m <= 6; ++m) q2 += (m == 0 ? 1 : 2) * weight[m] * std::norm(sum[m] / double(bonds));
    double order = std::sqrt(q2) / 0.57452;
    if (bonds < n) order *= double(bonds) / n;
    return order;
}

double neighbours(const System& system) {
    return 2.0 * double(system.pairsInRange()) / system.size();
}

std::vector<double> pairCorrelation(const std::vector<System::Vector>& positions, double boxLength, double rMax,
                                    double binWidth) {
    const size_t n = positions.size(), bins = static_cast<size_t>(std::floor(rMax / binWidth + 1e-9));
    std::vector<double> g(bins, 0.0);
    if (n < 2) return g;
    const double L = boxLength, iL = 1.0 / L, reach = std::min(rMax, 0.5 * L), reach2 = reach * reach;
    for (size_t i = 0; i + 1 < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            double dx = positions[i][0] - positions[j][0], dy = positions[i][1] - positions[j][1],
                   dz = positions[i][2] - positions[j][2];
            dx -= L * std::rint(dx * iL);
            dy -= L * std::rint(dy * iL);
            dz -= L * std::rint(dz * iL);
            double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < reach2) {
                size_t bin = static_cast<size_t>(std::sqrt(d2) / binWidth);
                if (bin < bins) g[bin] += 1.0;
            }
        }
    }
    const double norm = 2.0 * L * L * L / (double(n) * (n - 1));
    for (size_t bin = 0; bin < bins; ++bin) {
        double lo = bin * binWidth, hi = lo + binWidth;
        g[bin] *= norm / (4.0 / 3.0 * std::numbers::pi * (hi * hi * hi - lo * lo * lo));
    }
    return g;
}

std::vector<int> coordination(const std::vector<System::Vector>& positions, double boxLength, double distance) {
    const size_t n = positions.size();
    std::vector<int> count(n, 0);
    const double L = boxLength, iL = 1.0 / L, d2Max = distance * distance;
    for (size_t i = 0; i + 1 < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            double dx = positions[i][0] - positions[j][0], dy = positions[i][1] - positions[j][1],
                   dz = positions[i][2] - positions[j][2];
            dx -= L * std::rint(dx * iL);
            dy -= L * std::rint(dy * iL);
            dz -= L * std::rint(dz * iL);
            if (dx * dx + dy * dy + dz * dz < d2Max) {
                ++count[i];
                ++count[j];
            }
        }
    }
    return count;
}

}   // namespace Structure
