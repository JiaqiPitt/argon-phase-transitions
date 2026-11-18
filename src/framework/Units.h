// Lennard-Jones units for argon, and the three state points of the handout.
#ifndef UNITS_H
#define UNITS_H

namespace Units {

constexpr double SIGMA_ANGSTROM = 3.405;       // length
constexpr double TEMPERATURE_KELVIN = 119.8;   // epsilon / k_B
constexpr double PRESSURE_BAR = 419.0;         // epsilon / sigma^3 = 41.9 MPa
constexpr double TIME_PS = 2.15;               // sigma sqrt(m / epsilon)
constexpr double ENERGY_KJ_PER_MOL = 0.9961;   // N_A epsilon = R * 119.8 K
constexpr double HEAT_CAPACITY_J_PER_MOL_K = 8.314;   // R, for heat capacities per atom in units of k_B

inline double kelvin(double temperature) { return temperature * TEMPERATURE_KELVIN; }
constexpr double PRESSURE_MPA = 41.9;          // the same in megapascals, the unit the programs show
inline double bar(double pressure) { return pressure * PRESSURE_BAR; }
inline double megapascal(double pressure) { return pressure * PRESSURE_MPA; }
inline double kJPerMol(double energyPerAtom) { return energyPerAtom * ENERGY_KJ_PER_MOL; }
inline double picoseconds(double time) { return time * TIME_PS; }

}   // namespace Units

// A point in the phase diagram, as in Table 2 of the handout
struct StatePoint {
    const char* name;
    double kelvin;
    double bar;
    double temperature;    // T* = T / T0
    double density;        // rho* = N sigma^3 / V
};

inline constexpr StatePoint STATE_POINTS[3] = {
    {"gas", 100.0, 1.0, 0.835, 0.0029},
    {"liquid", 90.0, 10.0, 0.751, 0.82},
    {"solid", 70.0, 5.0, 0.584, 0.98},
};

#endif
