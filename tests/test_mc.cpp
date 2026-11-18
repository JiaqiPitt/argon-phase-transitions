// Tests of the Monte Carlo: bookkeeping, tuning of the step size, and one case
// where the right answer is known (a dilute gas).
#include "Check.h"
#include "MonteCarlo.h"
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

int main() {
    section("the acceptance rate is tuned into 30-70 % and then left alone");
    for (double density : {0.8, 1.0}) {
        System system(3, density, 0.9, 1);
        MonteCarlo mc(system, 0.9, 0.5, 1);
        for (int i = 0; i < 1500; ++i) mc.advance(Simulation::Phase::WARMUP);
        const double displacement = mc.displacement();
        double accepted = 0;
        const int n = 1500;
        for (int i = 0; i < n; ++i) {
            mc.advance(Simulation::Phase::PRODUCTION);
            accepted += mc.acceptance();
        }
        std::printf("  rho = %.1f: displacement %.3f sigma, accepted %.1f %%\n", density, displacement, 100 * accepted / n);
        CHECK(accepted / n > 0.3 && accepted / n < 0.7);
        CHECK(mc.displacement() == displacement);
        CHECK(mc.sweeps() == 3000);
    }

    section("the energy kept move by move is the true energy");
    {
        System system(3, 0.8, 0.9, 2);
        MonteCarlo mc(system, 0.9, 0.1, 2);
        for (int i = 0; i < 99; ++i) mc.advance(Simulation::Phase::WARMUP);   // 99: no refresh yet
        double potential = system.potentialEnergy(), virial = system.virial();
        long pairs = system.pairsInRange();
        system.computeForces();
        CHECK_CLOSE(potential, system.potentialEnergy(), 1e-9 * std::fabs(potential));
        CHECK_CLOSE(virial, system.virial(), 1e-9 * std::fabs(virial));
        CHECK(pairs == system.pairsInRange());
    }

    section("the largest displacement is half the box");
    {
        System system(3, 0.002, 1.0, 3, 3.0, System::Start::RANDOM);
        MonteCarlo mc(system, 1.0, 1.0, 3);
        for (int i = 0; i < 400; ++i) mc.advance(Simulation::Phase::WARMUP);
        CHECK_CLOSE(mc.displacement(), 0.5 * system.boxLength(), 1e-12);
        CHECK(mc.acceptance() > 0.7);   // a gas accepts nearly everything, whatever the step
    }

    section("a dilute gas has the energy of the second virial coefficient");
    {
        // To first order in the density, g(r) = exp(-u(r) / T) and
        //   <Phi> / N = 2 pi rho  int u(r) exp(-u(r) / T) r^2 dr
        // with u the cut and shifted potential that is simulated.
        const double T = 1.5, rho = 0.004;
        System system(3, rho, T, 4, 3.0, System::Start::RANDOM);
        const double rc = system.cutoff(), shift = System::pairPotential(rc);
        double expected = 0;
        const int steps = 200000;
        for (int k = 0; k < steps; ++k) {
            double r = (k + 0.5) * rc / steps, u = System::pairPotential(r) - shift;
            expected += 2 * std::numbers::pi * rho * u * std::exp(-u / T) * r * r * rc / steps;
        }

        MonteCarlo mc(system, T, 1.0, 4);
        for (int i = 0; i < 500; ++i) mc.advance(Simulation::Phase::WARMUP);
        double sum = 0;
        const int n = 30000;
        for (int i = 0; i < n; ++i) {
            mc.advance(Simulation::Phase::PRODUCTION);
            sum += system.potentialEnergy() / system.size();
        }
        std::printf("  T = %.1f, rho = %.3f: <Phi>/N = %.5f, expected %.5f\n", T, rho, sum / n, expected);
        CHECK_CLOSE(sum / n, expected, 0.05 * std::fabs(expected));
    }

    section("changing the temperature");
    {
        System system(3, 0.8, 0.9, 8);
        MonteCarlo mc(system, 0.9, 0.1, 8);
        for (int i = 0; i < 500; ++i) mc.advance(Simulation::Phase::WARMUP);
        const double cold = mc.displacement();
        for (int i = 0; i < 100; ++i) mc.advance(Simulation::Phase::PRODUCTION);
        CHECK(mc.displacement() == cold);        // fixed, as long as the temperature is
        mc.setTemperature(3.0);
        CHECK_CLOSE(mc.sample().temperature, 3.0, 1e-15);
        double accepted = 0;
        for (int i = 0; i < 600; ++i) {
            mc.advance(Simulation::Phase::PRODUCTION);
            if (i >= 400) accepted += mc.acceptance() / 200;
        }
        std::printf("  T = 0.9: step %.3f.  T = 3.0: step %.3f, accepted %.1f %%\n", cold, mc.displacement(), 100 * accepted);
        CHECK(mc.displacement() > 1.1 * cold);   // hotter atoms can take longer steps
        CHECK(accepted > 0.3 && accepted < 0.7);
        CHECK_THROWS(mc.setTemperature(-1.0), std::invalid_argument);
    }

    section("same seed, same chain");
    {
        System a(3, 0.8, 0.9, 5), b(3, 0.8, 0.9, 5), c(3, 0.8, 0.9, 5);
        MonteCarlo first(a, 0.9, 0.1, 9), second(b, 0.9, 0.1, 9), other(c, 0.9, 0.1, 10);
        for (int i = 0; i < 50; ++i) {
            first.advance(Simulation::Phase::WARMUP);
            second.advance(Simulation::Phase::WARMUP);
            other.advance(Simulation::Phase::WARMUP);
        }
        CHECK(a.potentialEnergy() == b.potentialEnergy());
        CHECK(a.position(40) == b.position(40));
        CHECK(a.potentialEnergy() != c.potentialEnergy());
    }

    section("what a sample holds");
    {
        System system(3, 0.8, 0.9, 6);
        MonteCarlo mc(system, 0.7, 0.1, 6);   // the chain has its own temperature
        for (int i = 0; i < 20; ++i) mc.advance(Simulation::Phase::PRODUCTION);
        Sample s = mc.sample();
        CHECK(mc.method() == "MC");
        CHECK(&mc.system() == &system);
        CHECK_CLOSE(s.time, 20.0, 1e-12);
        CHECK_CLOSE(s.temperature, 0.7, 1e-15);
        CHECK_CLOSE(s.kinetic, 1.5 * system.size() * 0.7, 1e-12);
        CHECK_CLOSE(s.potential, system.potentialEnergy(), 1e-12);
        CHECK_CLOSE(s.pressure, (system.size() * 0.7 - 2.0 / 3.0 * system.virial()) / system.volume(), 1e-12);
        CHECK(s.acceptance >= 0 && s.acceptance <= 1);
        CHECK_CLOSE(s.stepSize, mc.displacement(), 1e-15);
    }

    section("bad arguments");
    {
        System system(2, 0.8, 1.0);
        CHECK_THROWS(MonteCarlo(system, 0.0, 0.1), std::invalid_argument);
        CHECK_THROWS(MonteCarlo(system, 1.0, 0.0), std::invalid_argument);
    }

    return report("test_mc");
}
