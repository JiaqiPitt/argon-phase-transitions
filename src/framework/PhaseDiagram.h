// The phase diagram of the Lennard-Jones system in the plane of density and
// temperature, the two things a simulation in a fixed box controls.
//
//  - liquid-gas: the coexistence densities of NIST (SAT-TMMC, potential cut at
//    3 sigma) from T* = 0.70 to 1.20, continued to the critical point
//    T* = 1.291, rho* = 0.317 with the scaling law
//    rho = rho_c + a (T_c - T) +- b (T_c - T)^0.325
//  - solid-liquid: the fits of Agrawal and Kofke, Mol. Phys. 85, 43 (1995),
//    to the densities of the liquid and of the crystal that coexist
//  - triple point: where the two meet, T* = 0.687
//  - solid-gas, below the triple point: a parabola through the density of the
//    crystal at zero pressure at T = 0 (1.0915, exact), at T* = 0.584
//    (0.9895, from our own runs) and at the triple point
//
// How far this can be trusted.  The lines are not ours; what we did is check
// them with our own runs (results in docs/TESTING.md):
//  - liquid and gas at the densities of the table have the same pressure, at
//    T* = 0.8 and 1.0, within the error of the liquid (0.005)
//  - liquid and crystal at the densities of the two fits have the same
//    pressure, at T* = 0.75, 1.0 and 2.0, to half a percent, and it is the
//    coexistence pressure Agrawal and Kofke give
//  - the liquid let go at 10 bar settles at the density of the table to 0.2 %
// Equal pressure is necessary for coexistence, not sufficient: the chemical
// potentials were not compared.  Three things are less firm than the rest.
// The critical temperature is an estimate (NIST: 1.291) and the last piece of
// the dome a scaling law, not data.  The solid-gas line is an interpolation.
// And the atoms in the box feel a potential that ends at 3 sigma, without the
// attraction beyond it; added as a correction to the numbers, that attraction
// does not act on a drop.  So drops form in the box at a somewhat lower
// temperature than the dome says (NIST finds 1.08 for the critical
// temperature of a potential shifted in force at 3 sigma, an upper limit of
// the effect).
//
// Between two lines the system splits into two phases if it is given time.
// A small simulation often does not take that time, which is how a crystal
// can be found on the wrong side of its melting line.
#ifndef PHASEDIAGRAM_H
#define PHASEDIAGRAM_H
#include <utility>
#include <vector>

namespace PhaseDiagram {

constexpr double TRIPLE_TEMPERATURE = 0.687;
constexpr double CRITICAL_TEMPERATURE = 1.291;   // NIST, from the same simulations as the table
constexpr double CRITICAL_DENSITY = 0.317;

// Densities of the two fluids that coexist, for T between the triple and the
// critical point
double gasDensity(double temperature);
double liquidDensity(double temperature);

// Densities of the liquid that starts to freeze and of the crystal that
// starts to melt, for T above the triple point
double freezingDensity(double temperature);
double meltingDensity(double temperature);

// Density of the crystal in equilibrium with its (very thin) vapour, for T
// below the triple point
double sublimationDensity(double temperature);

enum class Phase { GAS, LIQUID, FLUID, SOLID, GAS_LIQUID, LIQUID_SOLID, GAS_SOLID };

// What equilibrium has at this density and temperature
Phase phaseAt(double density, double temperature);
const char* name(Phase phase);

// The lines as lists of (density, temperature), for drawing.  They stop at
// the given highest temperature.
using Line = std::vector<std::pair<double, double>>;
Line gasLine();                          // triple point up to the critical point
Line liquidLine();                       // critical point down to the triple point
Line freezingLine(double highest);
Line meltingLine(double highest);
Line sublimationLine(double lowest);     // triple point down to the given temperature

}   // namespace PhaseDiagram

#endif
