// Everything that defines one run, and the text format it is saved in.
//
// A configuration file holds one section per run:
//
//     # comment
//     [liquid-md]
//     method      = MD
//     temperature = 0.751
//     density     = 0.82
//     cells       = 4
//     ...
//
// Keys that are left out keep their default values.  A key that does not
// exist is an error, so that a typing mistake cannot go unnoticed.
#ifndef RUNCONFIG_H
#define RUNCONFIG_H
#include <iosfwd>
#include <string>
#include <vector>

struct RunConfig {
    std::string name = "run";
    std::string method = "MD";          // a method known to the SimulationFactory
    double temperature = 0.751;         // T*
    double density = 0.82;              // rho*
    unsigned int cells = 4;             // FCC cells along each side, N = 4 cells^3
    double cutoff = 3.0;                // r_c in sigma (reduced to L/2 in a small box)
    std::string start = "fcc";          // "fcc" or "random"
    unsigned int seed = 1;

    unsigned long warmup = 20000;       // steps (MD) or sweeps (MC) before measuring
    unsigned long production = 100000;  // steps or sweeps that are measured
    unsigned int sampleEvery = 10;      // steps between samples of the observables
    unsigned int rdfEvery = 100;        // steps between configurations added to g(r)
    double rdfMax = 5.0;                // g(r) out to this distance (reduced to L/2)
    double rdfBin = 0.002;              // bin width of g(r)

    // A process: during production the state moves in a straight line from
    // (temperature, density) to (endTemperature, endDensity), and the run
    // holds the temperature it asks for.  0 means "stays as it is".
    double endTemperature = 0;
    double endDensity = 0;
    unsigned int frames = 0;            // moments recorded during production for replay (0: none)
    double pace = 0;                    // steps per second, for watching; 0: as fast as it goes
    bool endless = false;               // no last step; the state is steered from outside (the live view)

    // Constant pressure: the box follows the pressure of the moment until its
    // mean is the one asked for (a weak coupling: Berendsen et al., J. Chem.
    // Phys. 81, 3684 (1984)).  The density is then a result, not a setting.
    bool barostat = false;
    double pressure = 0;                // P*, used if barostat is set

    // The atoms to start from: a final.xyz of an earlier run with as many
    // atoms.  Their arrangement is fitted into the box of this run; their
    // velocities are kept if the file has any.
    std::string startFile;

    std::string thermostat = "rescale"; // MD: "rescale" (ACP 18.3.2; production at constant energy) or "andersen" (a heat bath, see MolecularDynamics.h)
    double collisions = 1.0;            // MD with the heat bath: collisions per atom and t0
    double timeStep = 0.004;            // MD: time step in t0
    unsigned int rescaleEvery = 200;    // MD: steps before the first velocity rescaling (see MolecularDynamics.h)
    double displacement = 0.1;          // MC: first guess of the largest displacement

    unsigned int particles() const { return 4 * cells * cells * cells; }
    unsigned long steps() const { return warmup + production; }

    // Is the temperature held all through, and not only set in the warm-up?
    bool canonical() const { return method != "MD" || thermostat == "andersen"; }

    // Does the state change on the way?
    bool process() const { return endTemperature > 0 || endDensity > 0; }
    // The state asked for when the given fraction (0 ... 1) of production is done
    double temperatureAt(double fraction) const {
        return endTemperature > 0 ? temperature + fraction * (endTemperature - temperature) : temperature;
    }
    double densityAt(double fraction) const { return endDensity > 0 ? density + fraction * (endDensity - density) : density; }

    // Throws std::invalid_argument naming the first value that makes no sense
    void validate() const;
};

// One of the three state points ("gas", "liquid", "solid") with either method
// and settings that give useful results in a few minutes
RunConfig preset(const std::string& state, const std::string& method);

// All six: three state points, MD and MC
std::vector<RunConfig> hackathonSet();

// A process that takes the system across a phase boundary:
//   "melt"       the solid heated at constant density until the crystal gives way
//   "freeze"     the same path back, starting from the melt
//   "condense"   a fluid at a third of the liquid density cooled until drops form
//   "evaporate"  the same path back
//   "compress"   a gas squeezed at constant temperature into a liquid
//   "isobar"     the solid heated at a constant 10 bar, with a heat bath: it expands, then melts
// Molecular dynamics, with frames recorded for replay.
RunConfig process(const std::string& name);
std::vector<std::string> processNames();
std::vector<RunConfig> processSet();

// Reading and writing configuration files.  The readers throw
// std::runtime_error with the line number when something is wrong.
std::vector<RunConfig> readConfig(std::istream& in);
std::vector<RunConfig> readConfigFile(const std::string& path);
void writeConfig(std::ostream& out, const std::vector<RunConfig>& runs);
void writeConfigFile(const std::string& path, const std::vector<RunConfig>& runs);

#endif
