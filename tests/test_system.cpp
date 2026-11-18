// Tests of the System class: the lattice, the periodic box, energies, forces,
// the virial, single-atom moves, and that separate systems do not share data.
#include "Check.h"
#include "System.h"
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

using Vector = System::Vector;

// Shake the atoms of a lattice so that the configuration is not special
static void shake(System& system, double amount, unsigned int seed) {
    std::mt19937 engine(seed);
    std::uniform_real_distribution<double> u(-amount, amount);
    for (unsigned int i = 0; i < system.size(); ++i)
        system.setPosition(i, system.position(i) + Vector(u(engine), u(engine), u(engine)));
    system.computeForces();
}

// The energy and virial again, the slow and obvious way: every pair, every
// one of the 27 neighbouring copies of the box
static void bruteForce(const System& system, double& potential, double& virial, long& pairs) {
    const double L = system.boxLength(), rc = system.cutoff(), shift = System::pairPotential(rc);
    potential = virial = 0;
    pairs = 0;
    for (unsigned int i = 0; i < system.size(); ++i)
        for (unsigned int j = i + 1; j < system.size(); ++j)
            for (int a = -1; a <= 1; ++a)
                for (int b = -1; b <= 1; ++b)
                    for (int c = -1; c <= 1; ++c) {
                        double r = (system.position(i) - system.position(j) + L * Vector(a, b, c)).norm();
                        if (r < rc) {
                            potential += System::pairPotential(r) - shift;
                            virial -= 0.5 * System::pairVirial(r);
                            ++pairs;
                        }
                    }
}

// A deterministic piece of work, to compare threads with no threads
static double job(unsigned int seed) {
    System system(3, 0.8, 1.0, seed);
    std::mt19937 engine(seed);
    std::uniform_real_distribution<double> u(-0.2, 0.2);
    std::uniform_int_distribution<unsigned int> pick(0, system.size() - 1);
    for (int k = 0; k < 2000; ++k) {
        unsigned int i = pick(engine);
        System::Move move = system.tryMove(i, system.position(i) + Vector(u(engine), u(engine), u(engine)));
        if (move.dPotential < 1.0) system.accept(move);
    }
    system.computeForces();
    return system.potentialEnergy() + 3.0 * system.virial() + system.position(17).sum();
}

int main() {
    const double pi = std::numbers::pi;

    section("size, box and velocities");
    {
        System s(3, 0.8, 1.2, 5);
        CHECK(s.size() == 108);
        CHECK_CLOSE(s.boxLength(), std::cbrt(108 / 0.8), 1e-12);
        CHECK_CLOSE(s.density(), 0.8, 1e-12);
        CHECK_CLOSE(s.volume(), 108 / 0.8, 1e-9);
        CHECK_CLOSE(s.temperature(), 1.2, 1e-12);
        CHECK_CLOSE(s.kineticEnergy(), 0.5 * (3 * 108 - 3) * 1.2, 1e-9);
        Vector momentum = Vector::Zero();
        for (unsigned int i = 0; i < s.size(); ++i) momentum += s.velocity(i);
        CHECK(momentum.norm() < 1e-11);
        s.rescale(0.7);
        CHECK_CLOSE(s.temperature(), 0.7, 1e-12);
        for (unsigned int i = 0; i < s.size(); ++i)
            for (int k = 0; k < 3; ++k) CHECK(s.position(i)[k] >= 0 && s.position(i)[k] < s.boxLength());
    }

    section("face-centred cubic start");
    {
        System s(3, 1.0, 1.0);
        const double a = s.boxLength() / 3, nearest = a / std::sqrt(2.0);
        long first = 0, second = 0;
        double closest = 1e9;
        for (unsigned int i = 0; i < s.size(); ++i)
            for (unsigned int j = i + 1; j < s.size(); ++j) {
                double d = s.separation(i, j).norm();
                closest = std::min(closest, d);
                if (std::fabs(d - nearest) < 1e-9) ++first;
                if (std::fabs(d - a) < 1e-9) ++second;
            }
        CHECK_CLOSE(closest, nearest, 1e-9);
        CHECK(first == 12 * 108 / 2);    // twelve nearest neighbours each
        CHECK(second == 6 * 108 / 2);    // six second neighbours each
    }

    section("random start");
    {
        System s(3, 0.01, 1.0, 3, 3.0, System::Start::RANDOM);
        CHECK(s.size() == 108);
        double closest = 1e9;
        for (unsigned int i = 0; i < s.size(); ++i)
            for (unsigned int j = i + 1; j < s.size(); ++j) closest = std::min(closest, s.separation(i, j).norm());
        CHECK(closest >= 0.9);
        CHECK_THROWS(System(3, 1.2, 1.0, 3, 3.0, System::Start::RANDOM), std::runtime_error);
    }

    section("periodic box");
    {
        System s(3, 0.8, 1.0);
        const double L = s.boxLength();
        Vector w = s.wrap(Vector(-0.25 * L, 1.5 * L, 7.25 * L));
        CHECK_CLOSE(w[0], 0.75 * L, 1e-12);
        CHECK_CLOSE(w[1], 0.5 * L, 1e-12);
        CHECK_CLOSE(w[2], 0.25 * L, 1e-12);
        CHECK(s.wrap(Vector(-1e-18, 0, 0))[0] < L);
        Vector d = s.minimumImage(Vector(0.6 * L, -0.6 * L, 0.2 * L));
        CHECK_CLOSE(d[0], -0.4 * L, 1e-12);
        CHECK_CLOSE(d[1], 0.4 * L, 1e-12);
        CHECK_CLOSE(d[2], 0.2 * L, 1e-12);
        for (unsigned int i = 0; i < s.size(); i += 7)
            for (unsigned int j = 0; j < s.size(); j += 5) {
                Vector sij = s.separation(i, j);
                CHECK((sij + s.separation(j, i)).norm() < 1e-12);
                for (int k = 0; k < 3; ++k) CHECK(std::fabs(sij[k]) <= 0.5 * L + 1e-12);
            }
        // moving an atom by a whole box changes nothing
        shake(s, 0.1, 1);
        double before = s.potentialEnergy();
        s.setPosition(10, s.position(10) + Vector(L, -2 * L, 3 * L));
        s.computeForces();
        CHECK_CLOSE(s.potentialEnergy(), before, 1e-9);
    }

    section("cutoff");
    {
        System big(4, 0.8, 1.0);
        CHECK_CLOSE(big.cutoff(), 3.0, 1e-12);
        System small(2, 0.8, 1.0);
        CHECK_CLOSE(small.cutoff(), 0.5 * small.boxLength(), 1e-12);
        System custom(4, 0.8, 1.0, 1, 2.5);
        CHECK_CLOSE(custom.cutoff(), 2.5, 1e-12);
        CHECK_THROWS(System(0, 0.8, 1.0), std::invalid_argument);
        CHECK_THROWS(System(3, -0.8, 1.0), std::invalid_argument);
        CHECK_THROWS(System(3, 0.8, 0.0), std::invalid_argument);
        CHECK_THROWS(System(3, 0.8, 1.0, 1, 0.0), std::invalid_argument);
    }

    section("energy and virial against the sum over all copies of the box");
    for (double density : {0.3, 0.8, 1.0}) {
        System s(3, density, 1.0);
        shake(s, 0.08, 11);
        double potential, virial;
        long pairs;
        bruteForce(s, potential, virial, pairs);
        CHECK_CLOSE(s.potentialEnergy(), potential, 1e-9 * std::fabs(potential));
        CHECK_CLOSE(s.virial(), virial, 1e-9 * std::fabs(virial));
        CHECK(s.pairsInRange() == pairs);
        CHECK_CLOSE(s.pressure(1.0), (s.size() * 1.0 - 2.0 / 3.0 * virial) / s.volume(), 1e-9);
    }

    section("forces");
    {
        System s(3, 0.8, 1.0);
        shake(s, 0.08, 4);
        Vector total = Vector::Zero();
        double largest = 0;
        for (unsigned int i = 0; i < s.size(); ++i) {
            total += s.force(i);
            largest = std::max(largest, s.force(i).norm());
        }
        CHECK(total.norm() < 1e-9 * largest * s.size());   // action = reaction

        // F = -dPhi/dr by central differences
        const double h = 1e-5;
        std::vector<Vector> force = s.forces();
        for (unsigned int i : {0u, 31u, 77u}) {
            for (int k = 0; k < 3; ++k) {
                Vector r0 = s.position(i), e = Vector::Zero();
                e[k] = h;
                s.setPosition(i, r0 + e);
                s.computeForces();
                double up = s.potentialEnergy();
                s.setPosition(i, r0 - e);
                s.computeForces();
                double down = s.potentialEnergy();
                s.setPosition(i, r0);
                s.computeForces();
                CHECK_CLOSE(force[i][k], -(up - down) / (2 * h), 1e-5 * largest);
            }
        }
    }

    section("virial against the change of energy with volume");
    {
        // The same atoms at the same fractional positions in two boxes of
        // slightly different size: dPhi / d ln L = sum r du/dr = 2 * virial
        // (the cutoff is fixed at 2 so that it is the same in all three boxes)
        const double h = 1e-5, density = 0.8, rc = 2.0;
        System middle(3, density, 1.0, 1, rc), larger(3, density / std::pow(1 + h, 3), 1.0, 1, rc),
            smaller(3, density / std::pow(1 - h, 3), 1.0, 1, rc);
        shake(middle, 0.08, 9);
        for (unsigned int i = 0; i < middle.size(); ++i) {
            larger.setPosition(i, middle.position(i) * (1 + h));
            smaller.setPosition(i, middle.position(i) * (1 - h));
        }
        larger.computeForces();
        smaller.computeForces();
        double derivative = (larger.potentialEnergy() - smaller.potentialEnergy()) / (2 * h);
        CHECK_CLOSE(derivative, 2 * middle.virial(), 1e-4 * std::fabs(middle.virial()));
        // repulsion dominates in a dense shaken lattice: negative virial, pressure above ideal
        System dense(3, 1.3, 1.0);
        CHECK(dense.virial() < 0);
        CHECK(dense.pressure(1.0) > dense.density() * 1.0);
    }

    section("single-atom moves");
    {
        System s(3, 0.8, 1.0);
        shake(s, 0.05, 2);
        std::mt19937 engine(8);
        std::uniform_real_distribution<double> u(-0.3, 0.3);
        std::uniform_int_distribution<unsigned int> pick(0, s.size() - 1);

        // tryMove changes nothing
        double potential = s.potentialEnergy(), virial = s.virial();
        Vector where = s.position(5);
        System::Move trial = s.tryMove(5, where + Vector(0.2, -0.1, 0.05));
        CHECK(s.potentialEnergy() == potential && s.virial() == virial && s.position(5) == where);
        CHECK(trial.index == 5);

        // the predicted change is the change
        s.accept(trial);
        double predicted = potential + trial.dPotential, predictedVirial = virial + trial.dVirial;
        s.computeForces();
        CHECK_CLOSE(s.potentialEnergy(), predicted, 1e-10 * std::fabs(predicted));
        CHECK_CLOSE(s.virial(), predictedVirial, 1e-10 * std::fabs(predictedVirial));

        // and stays right over many moves, also across the box boundary
        int made = 0;
        for (int k = 0; k < 5000; ++k) {
            unsigned int i = pick(engine);
            System::Move move = s.tryMove(i, s.position(i) + Vector(u(engine), u(engine), u(engine)));
            if (move.dPotential < 2.0) {
                s.accept(move);
                ++made;
            }
        }
        CHECK(made > 500);
        double kept = s.potentialEnergy(), keptVirial = s.virial();
        long keptPairs = s.pairsInRange();
        s.computeForces();
        CHECK_CLOSE(kept, s.potentialEnergy(), 1e-9 * std::fabs(kept));
        CHECK_CLOSE(keptVirial, s.virial(), 1e-9 * std::fabs(keptVirial));
        CHECK(keptPairs == s.pairsInRange());

        // an atom put on top of another one costs an infinite or huge energy
        System::Move clash = s.tryMove(3, s.position(4) + Vector(1e-4, 0, 0));
        CHECK(clash.dPotential > 1e20);
    }

    section("out-of-date values are refused");
    {
        System s(3, 0.8, 1.0);
        s.setPosition(0, s.position(0) + Vector(0.01, 0, 0));
        CHECK_THROWS(s.potentialEnergy(), std::logic_error);
        CHECK_THROWS(s.virial(), std::logic_error);
        CHECK_THROWS(s.force(0), std::logic_error);
        CHECK_THROWS(s.tryMove(1, s.position(1)), std::logic_error);
        s.computeForces();
        s.potentialEnergy();
        s.force(0);
        s.accept(s.tryMove(1, s.position(1) + Vector(0.01, 0, 0)));
        s.potentialEnergy();   // kept up to date by accept()
        CHECK_THROWS(s.forces(), std::logic_error);   // but the forces are not
    }

    section("long-range corrections");
    {
        // tail of the energy by numerical integration of 2 pi N rho u r^2 from the cutoff outwards
        System s(4, 0.8, 1.0);
        const double rc = s.cutoff(), rho = s.density();
        double tail = 0, virialTail = 0;
        const int steps = 400000;
        const double far = 400.0, dr = (far - rc) / steps;
        for (int k = 0; k < steps; ++k) {
            double r = rc + (k + 0.5) * dr;
            tail += 2 * pi * s.size() * rho * System::pairPotential(r) * r * r * dr;
            virialTail += -0.5 * 2 * pi * s.size() * rho * System::pairVirial(r) * r * r * dr;
        }
        double shiftPart = s.pairsInRange() * System::pairPotential(rc);
        CHECK_CLOSE(s.energyCorrection() - shiftPart, tail, 1e-4 * std::fabs(tail));
        CHECK_CLOSE(s.virialCorrection(), virialTail, 1e-4 * std::fabs(virialTail));

        // A perfect fcc crystal at rho = 1: the exact lattice sum is
        // U/N = A12 rho^4 / 2 - A6 rho^2 with A12 = 12.13188, A6 = 14.45392
        System crystal(4, 1.0, 1.0);
        double exact = 12.13188 / 2 - 14.45392;
        double model = crystal.potentialEnergy() / crystal.size();
        double corrected = (crystal.potentialEnergy() + crystal.energyCorrection()) / crystal.size();
        std::printf("  fcc at rho = 1: lattice sum %.4f, model %.4f, with correction %.4f\n", exact, model, corrected);
        // The correction assumes g = 1 beyond the cutoff.  A crystal has shells
        // of neighbours there (48 of them at r = 2.97, just inside), so the
        // estimate is only good to about 0.05.
        CHECK_CLOSE(corrected, exact, 0.08);
        CHECK(std::fabs(model - exact) > 0.3);
    }

    section("changing the density");
    {
        System s(3, 0.8, 1.0);
        shake(s, 0.08, 5);
        const double before = s.potentialEnergy(), length = s.boxLength(), temperature = s.temperature();
        std::vector<Vector> fraction;
        for (unsigned int i = 0; i < s.size(); ++i) fraction.push_back(s.position(i) / length);

        s.setDensity(0.5);
        CHECK_CLOSE(s.density(), 0.5, 1e-12);
        CHECK_CLOSE(s.boxLength(), std::cbrt(108 / 0.5), 1e-12);
        CHECK_CLOSE(s.temperature(), temperature, 1e-12);   // the velocities are left alone
        double worst = 0;
        for (unsigned int i = 0; i < s.size(); ++i) worst = std::max(worst, (s.position(i) / s.boxLength() - fraction[i]).norm());
        CHECK(worst < 1e-12);                                // every atom keeps its place in the box
        double potential, virial;
        long pairs;
        bruteForce(s, potential, virial, pairs);
        CHECK_CLOSE(s.potentialEnergy(), potential, 1e-9 * std::fabs(potential));   // and the energy is that of the new box
        CHECK(s.potentialEnergy() > before);                 // further apart: less bound

        s.setDensity(0.8);
        CHECK_CLOSE(s.potentialEnergy(), before, 1e-9 * std::fabs(before));        // and back again

        // a box too small for the cutoff gets a smaller one, a larger box gets it back
        System small(2, 0.1, 1.0);
        CHECK_CLOSE(small.cutoff(), 3.0, 1e-12);
        small.setDensity(1.0);
        CHECK_CLOSE(small.cutoff(), 0.5 * small.boxLength(), 1e-12);
        small.setDensity(0.1);
        CHECK_CLOSE(small.cutoff(), 3.0, 1e-12);
        CHECK_THROWS(small.setDensity(0.0), std::invalid_argument);
    }

    section("same seed, same system");
    {
        System a(3, 0.8, 1.0, 42), b(3, 0.8, 1.0, 42), c(3, 0.8, 1.0, 43);
        bool same = true, different = false;
        for (unsigned int i = 0; i < a.size(); ++i) {
            if (a.velocity(i) != b.velocity(i) || a.position(i) != b.position(i)) same = false;
            if (a.velocity(i) != c.velocity(i)) different = true;
        }
        CHECK(same);
        CHECK(different);
    }

    section("systems in different threads do not disturb each other");
    {
        const unsigned int n = 8;
        std::vector<double> alone(n), together(n);
        for (unsigned int k = 0; k < n; ++k) alone[k] = job(k + 1);
        std::vector<std::thread> threads;
        for (unsigned int k = 0; k < n; ++k) threads.emplace_back([&together, k] { together[k] = job(k + 1); });
        for (std::thread& t : threads) t.join();
        for (unsigned int k = 0; k < n; ++k) CHECK(alone[k] == together[k]);
    }

    return report("test_system");
}
