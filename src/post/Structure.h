// Post-processing: numbers that tell the phases apart, from one configuration.
#ifndef STRUCTURE_H
#define STRUCTURE_H
#include "System.h"
#include <vector>

namespace Structure {

// How crystalline the configuration is: | sum over atoms of exp(i k.r) | / N
// for the wave vector k = (2 pi / a)(1, 1, 1) of the fcc lattice that fits the
// box, a = L / cells.  The perfect lattice gives 1, thermal motion lowers it
// (0.8 in the solid at 70 K), and a liquid or gas gives about 1 / sqrt(N).
double crystalOrder(const System& system);

// The same question asked without knowing how the crystal lies in the box:
// the bond order parameter Q6 of Steinhardt, Nelson and Ronchetti (Phys. Rev.
// B 28, 784 (1983)).  Every pair closer than 1.4 sigma is a bond; the
// directions of all bonds are expanded in spherical harmonics of order 6, and
// Q6 measures how much of that survives the average.  It is divided by its
// value for perfect fcc (0.5745), so the result is 1 for the fcc lattice,
// 0.84 for hcp, and close to 0 for a liquid.  A thin gas has too few bonds
// for it to mean much; with less than one bond per atom the value is scaled
// down in proportion.
double bondOrder(const std::vector<System::Vector>& positions, double boxLength);
inline double bondOrder(const System& system) { return bondOrder(system.positions(), system.boxLength()); }

// Mean number of atoms within the cutoff of the potential around an atom.
// It follows the local density: it jumps when a gas condenses.
double neighbours(const System& system);

// g(r) of this one configuration, in bins of the given width from 0 to rMax.
// Bins beyond half the box stay empty.
std::vector<double> pairCorrelation(const std::vector<System::Vector>& positions, double boxLength, double rMax,
                                    double binWidth);

// For every atom, the number of others closer than `distance`
std::vector<int> coordination(const std::vector<System::Vector>& positions, double boxLength, double distance);

}   // namespace Structure

#endif
