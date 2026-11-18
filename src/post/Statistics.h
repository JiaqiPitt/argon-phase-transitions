// Averages, errors and autocorrelations of a series of measurements.
#ifndef STATISTICS_H
#define STATISTICS_H
#include <functional>
#include <vector>

struct Estimate {
    double value = 0;
    double error = 0;
};

namespace Statistics {

double mean(const std::vector<double>& x);

// <x^2> - <x>^2
double variance(const std::vector<double>& x);

// <x y> - <x> <y> of two series of the same length
double covariance(const std::vector<double>& x, const std::vector<double>& y);

// C(k) = <dx_i dx_(i+k)> / <dx^2> for k = 0 ... maxLag, so C(0) = 1
std::vector<double> autocorrelation(const std::vector<double>& x, unsigned int maxLag);

// Integrated autocorrelation time tau = 1/2 + C(1) + C(2) + ..., in units of
// the spacing between measurements.  The sum stops at the first lag k >= 10 tau
// (with 5 tau the errors of the Monte Carlo runs came out a fifth too small
// compared with block averages).  Independent measurements give tau = 1/2.
double correlationTime(const std::vector<double>& x);

// The mean, with error sqrt(2 tau variance / n)
Estimate average(const std::vector<double>& x);

// Any function of the series (a variance, a ratio, ...), with the error taken
// from the scatter of that function over nBlocks consecutive blocks
Estimate blocked(const std::vector<double>& x, const std::function<double(const std::vector<double>&)>& f,
                 unsigned int nBlocks = 10);

}   // namespace Statistics

#endif
