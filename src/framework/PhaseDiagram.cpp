#include "PhaseDiagram.h"
#include <algorithm>
#include <cmath>

namespace PhaseDiagram {

namespace {

// NIST SAT-TMMC, Lennard-Jones cut at 3 sigma with long-range corrections
const int ROWS = 11;
const double TABLE_T[ROWS] = {0.70, 0.75, 0.80, 0.85, 0.90, 0.95, 1.00, 1.05, 1.10, 1.15, 1.20};
const double TABLE_GAS[ROWS] = {1.9956e-3, 3.6293e-3, 6.1007e-3, 9.6404e-3, 1.4510e-2, 2.1019e-2,
                                2.9556e-2, 4.0647e-2, 5.5061e-2, 7.4077e-2, 1.0030e-1};
const double TABLE_LIQUID[ROWS] = {0.84341, 0.82201, 0.79981, 0.77681, 0.75284, 0.72761,
                                   0.70094, 0.67223, 0.64075, 0.60529, 0.56329};

// above the table: rho = rho_c + A (Tc - T) +- B (Tc - T)^BETA, matched at T = 1.20
const double BETA = 0.325, A = 0.1626, B = 0.5045;

// straight lines between the rows; below the first row the first slope goes on
double interpolate(const double* values, double temperature, bool logarithm) {
    int i = 0;
    while (i < ROWS - 2 && temperature > TABLE_T[i + 1]) ++i;
    double x = (temperature - TABLE_T[i]) / (TABLE_T[i + 1] - TABLE_T[i]);
    if (logarithm) return std::exp(std::log(values[i]) + x * (std::log(values[i + 1]) - std::log(values[i])));
    return values[i] + x * (values[i + 1] - values[i]);
}

// Agrawal and Kofke: rho = beta^(-1/4) (c0 + c1 beta + ... + c5 beta^5), beta = 1 / T
double solidFluid(const double c[6], double temperature) {
    const double beta = 1.0 / temperature;
    double sum = 0, power = 1;
    for (int k = 0; k < 6; ++k) {
        sum += c[k] * power;
        power *= beta;
    }
    return std::pow(beta, -0.25) * sum;
}
const double FREEZING[6] = {0.91070, -0.25124, 0.85861, -1.08918, 0.63932, -0.14433};
const double MELTING[6] = {0.92302, -0.09218, 0.62381, -0.82672, 0.49124, -0.10847};

}   // namespace

double gasDensity(double temperature) {
    if (temperature >= CRITICAL_TEMPERATURE) return CRITICAL_DENSITY;
    if (temperature > 1.20) {
        double t = CRITICAL_TEMPERATURE - temperature;
        return CRITICAL_DENSITY + A * t - B * std::pow(t, BETA);
    }
    return interpolate(TABLE_GAS, temperature, true);
}

double liquidDensity(double temperature) {
    if (temperature >= CRITICAL_TEMPERATURE) return CRITICAL_DENSITY;
    if (temperature > 1.20) {
        double t = CRITICAL_TEMPERATURE - temperature;
        return CRITICAL_DENSITY + A * t + B * std::pow(t, BETA);
    }
    return interpolate(TABLE_LIQUID, temperature, false);
}

double freezingDensity(double temperature) {
    return solidFluid(FREEZING, temperature);
}

double meltingDensity(double temperature) {
    return solidFluid(MELTING, temperature);
}

double sublimationDensity(double temperature) {
    // through (0, 1.0915), (0.584, 0.9895) and the crystal at the triple point
    return 1.0915 - 0.1011 * temperature - 0.1259 * temperature * temperature;
}

Phase phaseAt(double density, double temperature) {
    if (temperature < TRIPLE_TEMPERATURE) return density < sublimationDensity(temperature) ? Phase::GAS_SOLID : Phase::SOLID;
    if (density >= meltingDensity(temperature)) return Phase::SOLID;
    if (density >= freezingDensity(temperature)) return Phase::LIQUID_SOLID;
    if (temperature >= CRITICAL_TEMPERATURE) return Phase::FLUID;
    if (density >= liquidDensity(temperature)) return Phase::LIQUID;
    if (density > gasDensity(temperature)) return Phase::GAS_LIQUID;
    return Phase::GAS;
}

const char* name(Phase phase) {
    switch (phase) {
    case Phase::GAS: return "gas";
    case Phase::LIQUID: return "liquid";
    case Phase::FLUID: return "supercritical fluid";
    case Phase::SOLID: return "solid";
    case Phase::GAS_LIQUID: return "liquid + gas";
    case Phase::LIQUID_SOLID: return "solid + liquid";
    case Phase::GAS_SOLID: return "solid + gas";
    }
    return "?";
}

Line gasLine() {
    Line line;
    for (int i = 0; i <= 200; ++i) {
        double t = TRIPLE_TEMPERATURE + (CRITICAL_TEMPERATURE - TRIPLE_TEMPERATURE) * (1 - std::pow(1 - i / 200.0, 2.0));
        line.push_back({gasDensity(t), t});
    }
    return line;
}

Line liquidLine() {
    Line line;
    for (int i = 0; i <= 200; ++i) {
        double t = CRITICAL_TEMPERATURE - (CRITICAL_TEMPERATURE - TRIPLE_TEMPERATURE) * std::pow(i / 200.0, 2.0);
        line.push_back({liquidDensity(t), t});
    }
    return line;
}

Line freezingLine(double highest) {
    Line line;
    for (int i = 0; i <= 100; ++i) {
        double t = TRIPLE_TEMPERATURE + (highest - TRIPLE_TEMPERATURE) * i / 100.0;
        line.push_back({freezingDensity(t), t});
    }
    return line;
}

Line meltingLine(double highest) {
    Line line;
    for (int i = 0; i <= 100; ++i) {
        double t = TRIPLE_TEMPERATURE + (highest - TRIPLE_TEMPERATURE) * i / 100.0;
        line.push_back({meltingDensity(t), t});
    }
    return line;
}

Line sublimationLine(double lowest) {
    Line line;
    for (int i = 0; i <= 50; ++i) {
        double t = TRIPLE_TEMPERATURE - (TRIPLE_TEMPERATURE - lowest) * i / 50.0;
        line.push_back({sublimationDensity(t), t});
    }
    return line;
}

}   // namespace PhaseDiagram
