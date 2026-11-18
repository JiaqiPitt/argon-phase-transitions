#include "Statistics.h"
#include <algorithm>
#include <cmath>

namespace Statistics {

double mean(const std::vector<double>& x) {
    if (x.empty()) return 0;
    double sum = 0;
    for (double v : x) sum += v;
    return sum / x.size();
}

double variance(const std::vector<double>& x) {
    if (x.empty()) return 0;
    double m = mean(x), sum = 0;
    for (double v : x) sum += (v - m) * (v - m);
    return sum / x.size();
}

double covariance(const std::vector<double>& x, const std::vector<double>& y) {
    const size_t n = std::min(x.size(), y.size());
    if (n == 0) return 0;
    double mx = 0, my = 0, sum = 0;
    for (size_t i = 0; i < n; ++i) {
        mx += x[i];
        my += y[i];
    }
    mx /= n;
    my /= n;
    for (size_t i = 0; i < n; ++i) sum += (x[i] - mx) * (y[i] - my);
    return sum / n;
}

// <dx_i dx_(i+k)>, not normalised
static double covariance(const std::vector<double>& x, double m, size_t k) {
    double sum = 0;
    const size_t n = x.size() - k;
    for (size_t i = 0; i < n; ++i) sum += (x[i] - m) * (x[i + k] - m);
    return sum / n;
}

std::vector<double> autocorrelation(const std::vector<double>& x, unsigned int maxLag) {
    std::vector<double> c;
    if (x.size() < 2) return c;
    maxLag = std::min<size_t>(maxLag, x.size() - 1);
    double m = mean(x), c0 = covariance(x, m, 0);
    c.reserve(maxLag + 1);
    for (unsigned int k = 0; k <= maxLag; ++k) c.push_back(c0 > 0 ? covariance(x, m, k) / c0 : 0.0);
    return c;
}

double correlationTime(const std::vector<double>& x) {
    if (x.size() < 4) return 0.5;
    double m = mean(x), c0 = covariance(x, m, 0);
    if (!(c0 > 0)) return 0.5;
    const size_t longest = std::min<size_t>(x.size() / 4, 20000);
    double tau = 0.5;
    for (size_t k = 1; k <= longest; ++k) {
        tau += covariance(x, m, k) / c0;
        if (k >= 10 * tau) break;
    }
    return std::max(tau, 0.5);
}

Estimate average(const std::vector<double>& x) {
    Estimate e;
    if (x.empty()) return e;
    e.value = mean(x);
    e.error = std::sqrt(2.0 * correlationTime(x) * variance(x) / x.size());
    return e;
}

Estimate blocked(const std::vector<double>& x, const std::function<double(const std::vector<double>&)>& f,
                 unsigned int nBlocks) {
    Estimate e;
    if (x.empty()) return e;
    e.value = f(x);
    const size_t length = x.size() / nBlocks;
    if (nBlocks < 2 || length < 2) return e;
    std::vector<double> values;
    for (unsigned int b = 0; b < nBlocks; ++b) {
        std::vector<double> block(x.begin() + b * length, x.begin() + (b + 1) * length);
        values.push_back(f(block));
    }
    e.error = std::sqrt(variance(values) / (nBlocks - 1));
    return e;
}

}   // namespace Statistics
