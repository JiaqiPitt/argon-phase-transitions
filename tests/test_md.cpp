// Tests of the molecular dynamics: the conservation laws of velocity Verlet,
// its order, time reversal, and the temperature after warming up.
#include "Check.h"
#include "MolecularDynamics.h"
#include <cmath>
#include <stdexcept>
#include <vector>

using Vector = System::Vector;

static double energy(const System& s) {
    return (s.kineticEnergy() + s.potentialEnergy()) / s.size();
}

// Scatter of E/N about its mean over a stretch of time
static double energyScatter(double dt, double duration) {
    System system(4, 0.82, 0.751, 3);
    MolecularDynamics warm(system, 0.004, 0.751);
    for (int i = 0; i < 1500; ++i) warm.advance(Simulation::Phase::WARMUP);   // melt the lattice first
    MolecularDynamics md(system, dt, 0.751);
    std::vector<double> e;
    for (long i = 0, n = std::lround(duration / dt); i < n; ++i) {
        md.advance(Simulation::Phase::PRODUCTION);
        e.push_back(energy(system));
    }
    double mean = 0, sum = 0;
    for (double v : e) mean += v / e.size();
    for (double v : e) sum += (v - mean) * (v - mean);
    return std::sqrt(sum / e.size());
}

int main() {
    section("energy is conserved in production");
    {
        System system(4, 0.82, 0.751, 1);   // the liquid state point, 256 atoms
        MolecularDynamics md(system, 0.004, 0.751);
        for (int i = 0; i < 2000; ++i) md.advance(Simulation::Phase::WARMUP);
        const double start = energy(system);
        double worst = 0;
        for (int i = 0; i < 5000; ++i) {
            md.advance(Simulation::Phase::PRODUCTION);
            worst = std::max(worst, std::fabs(energy(system) - start));
        }
        std::printf("  dt = 0.004, 5000 steps: largest change of E/N = %.1e (E/N = %.3f)\n", worst, start);
        CHECK(worst < 1e-3);
        CHECK(std::fabs(energy(system) - start) < 5e-4);   // and no steady drift
    }

    section("the energy error falls as dt^2");
    {
        // halving the step should divide the scatter of the energy by four
        double coarse = energyScatter(0.008, 12.0), fine = energyScatter(0.004, 12.0);
        std::printf("  dt = 0.008: %.2e   dt = 0.004: %.2e   ratio %.2f\n", coarse, fine, coarse / fine);
        CHECK(coarse / fine > 3.0 && coarse / fine < 5.5);
    }

    section("momentum is conserved");
    {
        System system(3, 0.8, 1.0, 2);
        MolecularDynamics md(system, 0.004, 1.0);
        for (int i = 0; i < 2000; ++i) md.advance(i < 500 ? Simulation::Phase::WARMUP : Simulation::Phase::PRODUCTION);
        Vector momentum = Vector::Zero();
        for (unsigned int i = 0; i < system.size(); ++i) momentum += system.velocity(i);
        CHECK(momentum.norm() < 1e-10);
    }

    section("time reversal");
    {
        // forward, turn all velocities round, forward again: back at the start
        System system(3, 0.8, 1.0, 4);
        MolecularDynamics md(system, 0.004, 1.0);
        for (int i = 0; i < 1000; ++i) md.advance(Simulation::Phase::WARMUP);
        std::vector<Vector> start = system.positions();
        for (int i = 0; i < 100; ++i) md.step();
        double moved = 0;
        for (unsigned int i = 0; i < system.size(); ++i) {
            moved = std::max(moved, system.minimumImage(system.position(i) - start[i]).norm());
            system.setVelocity(i, -system.velocity(i));
        }
        for (int i = 0; i < 100; ++i) md.step();
        double off = 0;
        for (unsigned int i = 0; i < system.size(); ++i)
            off = std::max(off, system.minimumImage(system.position(i) - start[i]).norm());
        std::printf("  atoms moved up to %.2f sigma and came back to within %.1e\n", moved, off);
        CHECK(moved > 0.1);
        CHECK(off < 1e-8);
    }

    section("the temperature after warming up");
    for (double density : {0.8, 1.0}) {
        const double wanted = 0.9;
        System system(3, density, wanted, 5);
        MolecularDynamics md(system, 0.004, wanted);
        for (int i = 0; i < 12000; ++i) md.advance(Simulation::Phase::WARMUP);
        const double start = energy(system);
        double sum = 0;
        const int n = 8000;
        for (int i = 0; i < n; ++i) {
            md.advance(Simulation::Phase::PRODUCTION);
            sum += system.temperature();
        }
        std::printf("  rho = %.1f: wanted T = %.3f, got %.4f\n", density, wanted, sum / n);
        CHECK_CLOSE(sum / n, wanted, 0.02 * wanted);
        CHECK(std::fabs(energy(system) - start) < 1e-3);   // nothing was rescaled in production
    }

    section("holding and changing the temperature");
    {
        System system(3, 0.8, 1.0, 7);
        MolecularDynamics md(system, 0.004, 1.0);
        for (int i = 0; i < 2000; ++i) md.advance(Simulation::Phase::WARMUP);

        // one call moves the temperature a quarter of the way
        const double before = system.temperature();
        md.setTemperature(1.6);
        CHECK_CLOSE(system.temperature(), before + 0.25 * (1.6 - before), 1e-12);

        // called every five steps it takes the system there and keeps it there
        double sum = 0;
        int count = 0;
        for (int i = 1; i <= 3000; ++i) {
            if (i % 5 == 0) md.setTemperature(1.6);
            md.advance(Simulation::Phase::PRODUCTION);
            if (i > 1000) {
                sum += system.temperature();
                ++count;
            }
        }
        std::printf("  asked for T = 1.600, held %.4f\n", sum / count);
        CHECK_CLOSE(sum / count, 1.6, 0.03);
        CHECK_THROWS(md.setTemperature(0.0), std::invalid_argument);
    }

    section("what a sample holds");
    {
        System system(3, 0.8, 1.0, 6);
        MolecularDynamics md(system, 0.005, 1.0);
        for (int i = 0; i < 40; ++i) md.advance(Simulation::Phase::PRODUCTION);
        Sample s = md.sample();
        CHECK(md.method() == "MD");
        CHECK(&md.system() == &system);
        CHECK_CLOSE(s.time, 40 * 0.005, 1e-12);
        CHECK_CLOSE(md.time(), 0.2, 1e-12);
        CHECK_CLOSE(s.temperature, system.temperature(), 1e-15);
        CHECK_CLOSE(s.kinetic, system.kineticEnergy(), 1e-12);
        CHECK_CLOSE(s.potential, system.potentialEnergy(), 1e-12);
        CHECK_CLOSE(s.virial, system.virial(), 1e-12);
        CHECK_CLOSE(s.pressure, (system.size() * s.temperature - 2.0 / 3.0 * s.virial) / system.volume(), 1e-12);
        CHECK_CLOSE(s.energyCorrection, system.energyCorrection(), 1e-12);
        CHECK(s.pressureCorrection < 0);   // the attraction beyond the cutoff lowers the pressure
        CHECK(s.acceptance < 0);
        CHECK_CLOSE(s.stepSize, 0.005, 1e-15);
    }

    section("a heat bath gives the canonical ensemble");
    {
        // At constant temperature the kinetic energy has mean 3/2 N T and
        // variance 3/2 N T^2.  Rescaling gets the first right and not the
        // second; collisions with a bath get both.
        const double T = 0.9;
        System system(3, 0.8, T, 11);
        const double n = system.size();
        MolecularDynamics md(system, 0.004, T);
        md.setBath(2.0, 5);
        CHECK(md.bath() == 2.0);
        for (int i = 0; i < 4000; ++i) md.advance(Simulation::Phase::WARMUP);
        double sum = 0, squares = 0;
        const int steps = 60000;
        for (int i = 0; i < steps; ++i) {
            md.advance(Simulation::Phase::PRODUCTION);
            const double k = system.kineticEnergy();
            sum += k;
            squares += k * k;
        }
        const double mean = sum / steps, variance = squares / steps - mean * mean;
        std::printf("  <K> / (3/2 N T) = %.4f,  var(K) / (3/2 N T^2) = %.3f\n", mean / (1.5 * n * T), variance / (1.5 * n * T * T));
        CHECK_CLOSE(mean / (1.5 * n * T), 1.0, 0.01);
        CHECK_CLOSE(variance / (1.5 * n * T * T), 1.0, 0.12);

        // a new temperature is the bath's: nothing is rescaled at the call, and the atoms follow
        const double before = system.kineticEnergy();
        md.setTemperature(1.8);
        CHECK(system.kineticEnergy() == before);
        for (int i = 0; i < 3000; ++i) md.advance(Simulation::Phase::PRODUCTION);
        sum = 0;
        for (int i = 0; i < 6000; ++i) {
            md.advance(Simulation::Phase::PRODUCTION);
            sum += system.kineticEnergy() / 6000;
        }
        CHECK_CLOSE(sum / (1.5 * n), 1.8, 0.08);

        // the same seed gives the same run; without a bath the energy is conserved as before
        System a(2, 0.8, 1.0, 3), b(2, 0.8, 1.0, 3);
        MolecularDynamics first(a, 0.004, 1.0), second(b, 0.004, 1.0);
        first.setBath(1.0, 9);
        second.setBath(1.0, 9);
        for (int i = 0; i < 300; ++i) {
            first.advance(Simulation::Phase::PRODUCTION);
            second.advance(Simulation::Phase::PRODUCTION);
        }
        CHECK(a.position(5) == b.position(5) && a.velocity(5) == b.velocity(5));
        CHECK_THROWS(first.setBath(-1.0, 1), std::invalid_argument);
    }

    section("bad arguments");
    {
        System system(2, 0.8, 1.0);
        CHECK_THROWS(MolecularDynamics(system, 0.0, 1.0), std::invalid_argument);
        CHECK_THROWS(MolecularDynamics(system, 0.004, -1.0), std::invalid_argument);
        CHECK_THROWS(MolecularDynamics(system, 0.004, 1.0, 0), std::invalid_argument);
    }

    return report("test_md");
}
