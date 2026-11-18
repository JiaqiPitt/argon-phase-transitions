// Tests of the post-processing: g(r) on configurations where it is known, the
// energy and pressure from g(r) against the direct sums, and the statistics.
#include "Check.h"
#include "MonteCarlo.h"
#include "RadialDistribution.h"
#include "MolecularDynamics.h"
#include "Statistics.h"
#include "Structure.h"
#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

int main() {
    section("g(r) of a perfect fcc crystal");
    {
        System crystal(4, 1.0, 1.0);
        RadialDistribution rdf(0.5 * crystal.boxLength(), 0.002);
        rdf.add(crystal);
        const double a = crystal.boxLength() / 4, nearest = a / std::sqrt(2.0);
        CHECK(rdf.configurations() == 1);
        // 12 nearest neighbours, then 6 more at a, then 24 more at a sqrt(3/2)
        CHECK_CLOSE(rdf.neighbours(nearest - 0.01), 0.0, 1e-12);
        CHECK_CLOSE(rdf.neighbours(nearest + 0.01), 12.0, 1e-9);
        CHECK_CLOSE(rdf.neighbours(a + 0.01), 18.0, 1e-9);
        CHECK_CLOSE(rdf.neighbours(a * std::sqrt(1.5) + 0.01), 42.0, 1e-9);
        // the highest peak is the first shell
        unsigned int best = 0;
        for (unsigned int bin = 0; bin < rdf.bins(); ++bin)
            if (rdf.g(bin) > rdf.g(best)) best = bin;
        CHECK_CLOSE(rdf.r(best), nearest, rdf.binWidth());
        // wider bins hold the same pairs
        RadialDistribution coarse = rdf.merged(10);
        CHECK_CLOSE(coarse.binWidth(), 0.02, 1e-12);
        CHECK_CLOSE(coarse.neighbours(nearest + 0.03), 12.0, 1e-9);
    }

    section("g(r) = 1 for atoms that ignore each other");
    {
        // many dilute random configurations: nothing is correlated beyond the
        // 0.9 sigma that the random start keeps free
        RadialDistribution rdf(5.0, 0.05);
        const unsigned int configurations = 300, n = 108;
        const double volume = n / 0.01;
        for (unsigned int seed = 1; seed <= configurations; ++seed)
            rdf.add(System(3, 0.01, 1.0, seed, 3.0, System::Start::RANDOM));
        double worst = 0, sum = 0;
        int count = 0;
        for (unsigned int bin = 0; bin < rdf.bins(); ++bin) {
            if (rdf.r(bin) < 1.5) continue;
            // pairs expected in this bin, and the counting noise that goes with them
            double r = rdf.r(bin), expected = configurations * 0.5 * n * (n - 1) * 4 * 3.14159265 * r * r * 0.05 / volume;
            worst = std::max(worst, std::fabs(rdf.g(bin) - 1) * std::sqrt(expected));
            sum += rdf.g(bin);
            ++count;
        }
        std::printf("  r > 1.5: mean g = %.4f, worst bin %.1f standard deviations from 1\n", sum / count, worst);
        CHECK_CLOSE(sum / count, 1.0, 0.01);
        CHECK(worst < 4.5);
        CHECK(rdf.g(5) == 0);   // r = 0.275, inside the excluded 0.9
    }

    section("energy and pressure from g(r) against the direct sums");
    {
        // a liquid sampled by Monte Carlo; both ways use the same configurations
        const double T = 0.9;
        System system(3, 0.8, T, 7, 2.5);
        MonteCarlo mc(system, T, 0.1, 7);
        for (int i = 0; i < 400; ++i) mc.advance(Simulation::Phase::WARMUP);
        // out to the cutoff only, so that both ways use the same tail
        RadialDistribution rdf(system.cutoff(), 0.001);
        double potential = 0, pressure = 0;
        const int n = 300;
        for (int i = 0; i < n; ++i) {
            for (int k = 0; k < 5; ++k) mc.advance(Simulation::Phase::PRODUCTION);
            Sample s = mc.sample();
            s.production = true;
            rdf.observe(system, s);
            potential += (s.potential + s.energyCorrection) / system.size();
            pressure += s.pressure + s.pressureCorrection;
        }
        potential /= n;
        pressure /= n;
        std::printf("  <Phi>/N: direct %.5f, from g(r) %.5f     P: direct %.5f, from g(r) %.5f\n", potential,
                    rdf.potentialPerAtom(), pressure, rdf.pressure(T));
        CHECK(rdf.configurations() == static_cast<unsigned long>(n));
        CHECK_CLOSE(rdf.potentialPerAtom(), potential, 2e-3);
        CHECK_CLOSE(rdf.energyPerAtom(T), 1.5 * T + potential, 2e-3);
        CHECK_CLOSE(rdf.pressure(T), pressure, 5e-3);

        // warm-up samples are not counted
        Sample warm = mc.sample();
        warm.production = false;
        rdf.observe(system, warm);
        CHECK(rdf.configurations() == static_cast<unsigned long>(n));
    }

    section("misuse");
    {
        System system(3, 0.8, 1.0);
        RadialDistribution tooFar(0.6 * system.boxLength(), 0.01);
        CHECK_THROWS(tooFar.add(system), std::invalid_argument);
        RadialDistribution rdf(2.0, 0.01);
        rdf.add(system);
        System other(4, 0.8, 1.0);
        CHECK_THROWS(rdf.add(other), std::invalid_argument);
        CHECK_THROWS(RadialDistribution(1.0, 0.0), std::invalid_argument);
        CHECK_THROWS(rdf.merged(0), std::invalid_argument);
        RadialDistribution empty(2.0, 0.01);
        CHECK(empty.g(50) == 0 && empty.potentialPerAtom() == 0);
    }

    section("telling the phases apart");
    {
        // the perfect lattice: both order parameters are 1, every atom has 12 neighbours
        System crystal(4, 1.0, 1.0);
        CHECK_CLOSE(Structure::bondOrder(crystal), 1.0, 1e-4);
        CHECK_CLOSE(Structure::crystalOrder(crystal), 1.0, 1e-12);
        std::vector<int> near = Structure::coordination(crystal.positions(), crystal.boxLength(), 1.3);
        bool twelve = true;
        for (int count : near) twelve = twelve && count == 12;
        CHECK(twelve);
        std::vector<double> g = Structure::pairCorrelation(crystal.positions(), crystal.boxLength(), 3.0, 0.02);
        const double nearest = crystal.boxLength() / 4 / std::sqrt(2.0);
        size_t first = 0;
        while (first < g.size() && g[first] == 0) ++first;
        CHECK(g.size() == 150);
        CHECK_CLOSE((first + 0.5) * 0.02, nearest, 0.02);     // nothing closer than the nearest neighbours

        // warm solid, liquid and gas
        double order[3], neighbours[3];
        const double density[3] = {0.98, 0.82, 0.0029}, temperature[3] = {0.584, 0.751, 0.835};
        for (int k = 0; k < 3; ++k) {
            System system(4, density[k], temperature[k], 1, 3.0, k == 2 ? System::Start::RANDOM : System::Start::FCC);
            MolecularDynamics md(system, 0.004, temperature[k]);
            for (int i = 0; i < 5000; ++i) md.advance(Simulation::Phase::WARMUP);
            order[k] = Structure::bondOrder(system);
            neighbours[k] = Structure::neighbours(system);
        }
        std::printf("  bond order: solid %.2f, liquid %.2f, gas %.2f     neighbours within the cutoff: %.0f, %.0f, %.1f\n", order[0],
                    order[1], order[2], neighbours[0], neighbours[1], neighbours[2]);
        CHECK(order[0] > 0.7 && order[1] < 0.25 && order[2] < 0.1);        // order separates solid from liquid
        CHECK(neighbours[1] > 50 && neighbours[2] < 2);                    // neighbours separate liquid from gas
    }

    section("mean, variance and blocks");
    {
        std::vector<double> x = {1, 2, 3, 4, 5, 6, 7, 8};
        CHECK_CLOSE(Statistics::mean(x), 4.5, 1e-12);
        CHECK_CLOSE(Statistics::variance(x), 5.25, 1e-12);
        Estimate e = Statistics::blocked(x, Statistics::mean, 4);   // block means 1.5, 3.5, 5.5, 7.5
        CHECK_CLOSE(e.value, 4.5, 1e-12);
        CHECK_CLOSE(e.error, std::sqrt(5.0 / 3.0), 1e-12);
        CHECK(Statistics::mean({}) == 0 && Statistics::variance({}) == 0);
    }

    section("autocorrelation of a series with a known memory");
    {
        // x(i+1) = phi x(i) + noise has C(k) = phi^k and tau = (1 + phi) / (2 (1 - phi))
        const double phi = 0.9;
        std::mt19937 engine(1);
        std::normal_distribution<double> gauss;
        std::vector<double> x(400000), white(400000);
        double value = 0;
        for (size_t i = 0; i < x.size(); ++i) {
            value = phi * value + gauss(engine);
            x[i] = value + 3.0;
            white[i] = gauss(engine);
        }
        std::vector<double> c = Statistics::autocorrelation(x, 20);
        CHECK(c.size() == 21);
        CHECK_CLOSE(c[0], 1.0, 1e-12);
        CHECK_CLOSE(c[1], phi, 0.01);
        CHECK_CLOSE(c[10], std::pow(phi, 10), 0.02);
        double tau = Statistics::correlationTime(x);
        std::printf("  tau = %.2f, expected %.2f\n", tau, (1 + phi) / (2 * (1 - phi)));
        CHECK_CLOSE(tau, 9.5, 0.6);
        CHECK_CLOSE(Statistics::correlationTime(white), 0.5, 0.05);

        // the error of the mean allows for the memory: sqrt(2 tau variance / n)
        Estimate e = Statistics::average(x);
        double expected = std::sqrt(2 * 9.5 * (1 / (1 - phi * phi)) / x.size());
        CHECK_CLOSE(e.value, 3.0, 5 * expected);
        CHECK_CLOSE(e.error, expected, 0.1 * expected);
    }

    return report("test_post");
}
