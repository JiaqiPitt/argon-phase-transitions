// Post-processing: the pair correlation function g(r), and the energy and
// pressure that follow from it.
//
// Every configuration that is added puts the distance of each pair of atoms
// (nearest image, each pair once) into a histogram.  With n(r) the average
// number of pairs in the bin at r,
//     g(r) = 2 V / (N (N - 1)) * n(r) / (volume of the shell),
// where the shell volume is 4 pi r^2 dr for a thin bin.
//
// It is an Observer, so it can be attached to a run of either method.  Only
// production samples are counted.
#ifndef RADIALDISTRIBUTION_H
#define RADIALDISTRIBUTION_H
#include "Simulation.h"
#include <vector>

class RadialDistribution : public Observer {
public:
    // Distances up to rMax, which must not be more than half the box length
    explicit RadialDistribution(double rMax, double binWidth = 0.002);

    void observe(const System& system, const Sample& sample) override;
    void add(const System& system);

    unsigned int bins() const { return static_cast<unsigned int>(_counts.size()); }
    double binWidth() const { return _width; }
    double rMax() const { return _width * _counts.size(); }
    double r(unsigned int bin) const { return (bin + 0.5) * _width; }
    double g(unsigned int bin) const;
    unsigned long configurations() const { return _configurations; }

    // The same data in bins that are `factor` times wider, for smoother plots.
    // The integrals below are best taken from the fine bins.
    RadialDistribution merged(unsigned int factor) const;

    // Number of neighbours within r of an atom, 4 pi rho times the integral of g r^2
    double neighbours(double r) const;

    // For the full Lennard-Jones potential, with g = 1 beyond rMax:
    //   potential energy per atom  2 pi rho  int u(r) g(r) r^2 dr
    //   pressure                   rho T - (2 pi / 3) rho^2 int u'(r) g(r) r^3 dr
    // The bins should be narrow (0.002 sigma): g rises steeply near r = sigma,
    // and with bins of 0.01 the pressure is already off by 0.02.
    double potentialPerAtom() const;
    double energyPerAtom(double temperature) const { return 1.5 * temperature + potentialPerAtom(); }
    double pressure(double temperature) const;

private:
    double _width;
    std::vector<double> _counts;        // pairs per bin, summed over configurations
    unsigned long _configurations = 0;
    unsigned int _n = 0;                // atoms
    double _volume = 0;
};

#endif
