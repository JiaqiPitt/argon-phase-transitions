// The Model: N argon atoms in a cubic box with periodic boundaries.
//
// Everything is in Lennard-Jones units: lengths in sigma, energies in epsilon,
// mass = 1, k_B = 1, so the temperature is T* = k T / epsilon and the time unit
// is t0 = sigma sqrt(m / epsilon) = 2.15 ps.
//
// The pair potential is Lennard-Jones, cut at r_c and shifted so that it is
// zero there:
//     u(r) = 4 (r^-12 - r^-6) - u_c   for r < r_c,     0 otherwise.
// The force inside r_c is the Lennard-Jones force.  energyCorrection() and
// virialCorrection() estimate what the cut leaves out.
//
// Molecular dynamics uses setPosition / setVelocity / computeForces.
// Monte Carlo uses tryMove / accept.
//
// Threads: a System has no static or shared data, so different System objects
// can run in different threads.  One System must only be touched by one thread
// at a time.
#ifndef SYSTEM_H
#define SYSTEM_H
#include <Eigen/Dense>
#include <vector>

class System {
public:
    using Vector = Eigen::Vector3d;

    // How the atoms are placed at the start
    enum class Start { FCC, RANDOM };

    // A proposed move of one atom.  Nothing changes until accept() is called.
    struct Move {
        unsigned int index;
        Vector position;      // the new position, folded into the box
        double dPotential;    // change of potentialEnergy()
        double dVirial;       // change of virial()
        long dPairs;          // change of pairsInRange()
    };

    // N = 4 nCells^3 atoms at the given density, with velocities drawn from the
    // Maxwell-Boltzmann distribution, no net momentum, and scaled so that
    // temperature() is exactly the requested one.  The cutoff is reduced to
    // half the box length if the box is too small for it.
    System(unsigned int nCells, double density, double temperature, unsigned int seed = 1,
           double cutoff = 3.0, Start start = Start::FCC);

    // The box
    unsigned int size() const { return _n; }
    double boxLength() const { return _length; }
    double volume() const { return _length * _length * _length; }
    double density() const { return _n / volume(); }
    double cutoff() const { return _cutoff; }

    // The atoms.  Positions are always inside the box, 0 <= x, y, z < L.
    const Vector& position(unsigned int i) const { return _r[i]; }
    const Vector& velocity(unsigned int i) const { return _v[i]; }
    const Vector& force(unsigned int i) const;
    const std::vector<Vector>& positions() const { return _r; }
    const std::vector<Vector>& velocities() const { return _v; }
    const std::vector<Vector>& forces() const;

    // Periodic boundaries
    Vector wrap(const Vector& r) const;               // fold a point into the box
    Vector minimumImage(const Vector& d) const;       // nearest image of a separation
    Vector separation(unsigned int i, unsigned int j) const;   // r_i - r_j, nearest image

    // For molecular dynamics.  After the positions have changed, call
    // computeForces() before asking for forces, potential energy or virial.
    void setPosition(unsigned int i, const Vector& r);
    void setVelocity(unsigned int i, const Vector& v) { _v[i] = v; }
    void computeForces();

    // For Monte Carlo.  tryMove() works out what would change if atom i went
    // to newPosition; accept() makes the move and keeps the potential energy
    // and the virial up to date (the forces are not updated).
    Move tryMove(unsigned int i, const Vector& newPosition) const;
    void accept(const Move& move);

    // Energies, in units of epsilon
    double kineticEnergy() const;
    double potentialEnergy() const;
    double virial() const;                 // -1/2 sum over pairs of r_ij . F_ij
    double temperature() const;            // 2 K / (3N - 3)
    double pressure(double temperature) const;   // N T / V - (2/3) virial / V
    long pairsInRange() const;             // number of pairs closer than the cutoff

    // What has to be added to potentialEnergy() and virial() to estimate the
    // values for the full Lennard-Jones potential: the shift is undone and the
    // part beyond the cutoff is integrated with g(r) = 1.
    double energyCorrection() const;
    double virialCorrection() const;

    // Scale all velocities so that temperature() becomes the given value
    void rescale(double temperature);

    // Change the size of the box so that the density becomes the given value.
    // All positions are scaled with the box; the velocities stay.  Forces and
    // energies are recalculated.
    void setDensity(double density);

    // The Lennard-Jones potential itself (no cutoff), and r . F = -r du/dr
    static double pairPotential(double r);
    static double pairVirial(double r);

private:
    void placeOnLattice(unsigned int nCells);
    void placeAtRandom(unsigned int seed);
    void fitCutoff();
    void checkEnergy() const;

    unsigned int _n;
    double _length;
    double _cutoffWanted;          // as asked for; the one in use may be smaller
    double _cutoff;
    double _cutoff2;
    double _shift;                 // u_c, the Lennard-Jones potential at the cutoff
    std::vector<Vector> _r, _v, _f;
    double _potential = 0;
    double _virial = 0;
    long _pairs = 0;
    bool _energyValid = false;     // potential and virial belong to the present positions
    bool _forcesValid = false;     // forces belong to the present positions
};

#endif
