// The physics test of the whole chain: molecular dynamics and Monte Carlo are
// run at the same state through the framework and have to agree, with each
// other, with g(r), and (for the gas) with the virial expansion.
#include "Check.h"
#include "Results.h"
#include "Run.h"
#include "SimulationFactory.h"
#include <cmath>
#include <numbers>

static Summary finish(Run& run) {
    run.start();
    run.wait();
    if (run.state() != Run::State::FINISHED) std::printf("  run %s: %s %s\n", run.config().name.c_str(), toString(run.state()), run.error().c_str());
    return summarize(run);
}

int main() {
    const SimulationFactory factory = SimulationFactory::standard();

    section("liquid: MD and MC at the same temperature");
    {
        RunConfig c;
        c.name = "md";
        c.method = "MD";
        c.cells = 3;
        c.temperature = 1.0;
        c.density = 0.8;
        c.cutoff = 2.5;
        c.warmup = 10000;
        c.production = 200000;
        c.sampleEvery = 10;
        c.rdfEvery = 100;
        Run mdRun(c, factory);
        Summary md = finish(mdRun);

        c.name = "mc";
        c.method = "MC";
        c.temperature = md.temperature.value;   // the temperature the MD run really had
        c.warmup = 2000;
        c.production = 120000;
        c.sampleEvery = 1;
        c.rdfEvery = 20;
        Run mcRun(c, factory);
        Summary mc = finish(mcRun);

        std::printf("          T          U/N               P                 C_V/N       U/N g(r)   P g(r)\n");
        for (const Summary* s : {&md, &mc})
            std::printf("  %s  %.4f   %.4f +- %.4f   %.4f +- %.4f   %.2f +- %.2f   %.4f   %.4f\n", s->config.method.c_str(),
                        s->temperature.value, s->energy.value, s->energy.error, s->pressure.value, s->pressure.error,
                        s->heatCapacity.value, s->heatCapacity.error, s->rdfEnergy, s->rdfPressure);

        CHECK(mdRun.state() == Run::State::FINISHED && mcRun.state() == Run::State::FINISHED);
        CHECK_CLOSE(md.temperature.value, 1.0, 0.02);
        std::printf("  MD: E/N drifted by %.1e in %.0f t0, scatter %.1e\n", md.energyDrift, md.config.production * md.config.timeStep,
                    md.energyFluctuation);
        CHECK(std::fabs(md.energyDrift) < 5e-3);   // 108 hot atoms; the production runs do far better
        CHECK(mc.acceptance > 0.3 && mc.acceptance < 0.7);

        // The two methods.  The MD temperature is only known to its error
        // bar, and that moves U by C_V dT and P by (dP/dT) dT.
        double dT = md.temperature.error;
        double energyError = std::sqrt(std::pow(mc.energy.error, 2) + std::pow(mc.heatCapacity.value * dT, 2));
        double pressureError = std::sqrt(std::pow(mc.pressure.error, 2) + std::pow(md.pressure.error, 2) +
                                         std::pow(mc.thermalPressure.value * dT, 2));
        std::printf("  difference MD - MC:  U/N %+.4f (error %.4f)   P %+.4f (error %.4f)   dP/dT = %.2f\n",
                    md.energy.value - mc.energy.value, energyError, md.pressure.value - mc.pressure.value, pressureError,
                    mc.thermalPressure.value);
        CHECK_CLOSE(md.energy.value, mc.energy.value, 4 * energyError);
        CHECK_CLOSE(md.pressure.value, mc.pressure.value, 4 * pressureError);
        CHECK(energyError < 0.01 && pressureError < 0.02);   // and the test is sharp enough to mean something
        CHECK_CLOSE(md.heatCapacity.value, mc.heatCapacity.value, 0.3);
        CHECK(mc.thermalPressure.value > 2 && mc.thermalPressure.value < 10);

        // each method against its own g(r)
        CHECK_CLOSE(md.rdfEnergy, md.energy.value, 0.01);
        CHECK_CLOSE(mc.rdfEnergy, mc.energy.value, 0.01);
        CHECK_CLOSE(md.rdfPressure, md.pressure.value, 0.03);
        CHECK_CLOSE(mc.rdfPressure, mc.pressure.value, 0.03);

        // and the two g(r) against each other, in bins of 0.05 sigma
        RadialDistribution a = mdRun.radialDistribution().merged(25), b = mcRun.radialDistribution().merged(25);
        double worst = 0;
        for (unsigned int bin = 0; bin < a.bins(); ++bin) worst = std::max(worst, std::fabs(a.g(bin) - b.g(bin)));
        std::printf("  largest difference between the two g(r): %.3f (peak height %.2f)\n", worst, md.rdfPeakHeight);
        CHECK(worst < 0.06);
    }

    section("gas: pressure and energy against the second virial coefficient");
    {
        // P = rho T (1 + B2 rho),  B2 = -2 pi int (exp(-u/T) - 1) r^2 dr
        // <Phi>/N = 2 pi rho int u exp(-u/T) r^2 dr
        // for the cut and shifted potential.  The next terms are about 1e-4 of these.
        RunConfig c;
        c.name = "gas";
        c.method = "MC";
        c.cells = 3;
        c.temperature = 0.835;
        c.density = 0.0029;
        c.start = "random";
        c.displacement = 1.0;
        c.warmup = 1000;
        c.production = 60000;
        c.sampleEvery = 1;
        c.rdfEvery = 20;
        Run run(c, factory);
        Summary mc = finish(run);

        const double T = c.temperature, rho = c.density, rc = run.cutoff(), shift = System::pairPotential(rc);
        double b2 = 0, energy = 0;
        const int steps = 300000;
        for (int k = 0; k < steps; ++k) {
            double r = (k + 0.5) * rc / steps, u = System::pairPotential(r) - shift, dr = rc / steps;
            b2 += -2 * std::numbers::pi * (std::exp(-u / T) - 1) * r * r * dr;
            energy += 2 * std::numbers::pi * rho * u * std::exp(-u / T) * r * r * dr;
        }
        double pressure = rho * T * (1 + b2 * rho);
        std::printf("  B2 = %.3f: P = %.6f expected, %.6f +- %.6f found (ideal gas %.6f)\n", b2, pressure, mc.pressureModel.value,
                    mc.pressureModel.error, rho * T);
        std::printf("  <Phi>/N = %.5f expected, %.5f +- %.5f found\n", energy, mc.potentialModel.value, mc.potentialModel.error);
        CHECK(run.state() == Run::State::FINISHED);
        // within a tenth of the departure from the ideal gas
        CHECK_CLOSE(mc.pressureModel.value, pressure, 0.1 * std::fabs(pressure - rho * T));
        CHECK_CLOSE(mc.potentialModel.value, energy, 0.05 * std::fabs(energy));
        CHECK(mc.acceptance > 0.7);
    }

    return report("test_agreement");
}
