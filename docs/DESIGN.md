# Design: how the parts fit together

The program has seven parts: a model of the atoms, two methods that move them
(molecular dynamics and Monte Carlo), post-processing, visualization, the
framework with its window, and the report. This document says for each part
what it has to do, which files belong to it, what the other parts call, which
decisions were taken inside it and how it is tested. The framework and the
window have a document of their own, [INTEGRATION.md](INTEGRATION.md).

The parts are those of the handout of the course, "Thermodynamics of Argon
Across a Phase Transition", which describes them one by one. Everything named
here exists in this folder and has been run.

## 1. The picture

```
                 Report              report/, apps/makeplots.cpp
                    |  reads results/
   +----------------+-----------------------------------------------+
   |  Framework     apps/argon.cpp  apps/argonbatch.cpp   src/gui/  |
   |  and window    src/framework/  Run, RunManager, RunConfig, ... |
   +-------+--------------+----------------+----------------+-------+
           |              |                |                |
     Simulation       Simulation        Observer        Snapshot
           |              |                |                |
        src/md/        src/mc/         src/post/         src/vis/
     MolecularDynamics MonteCarlo   RadialDistribution  MoleculeScene
           |              |          Statistics         MoleculeViewer
           |              |          Structure          AtomColours
           +--------------+----------------+----------------+
                                 |
                          src/model/System            the model

   Build: CMakeLists.txt and tests/, around all of it
```

An arrow downwards means "uses". Nothing uses anything above itself: the System
knows nothing about MD, MD knows nothing about the window. That is why the
System came first, and why its interface was fixed before anything else was
written.

## 2. Conventions

These hold everywhere in the code. They are what makes the results of the two
methods comparable.

**Units.** Lennard-Jones units everywhere in the code: lengths in sigma,
energies in epsilon, mass 1, k_B 1. So T* = T / 119.8 K, the time unit is
t0 = sigma sqrt(m / epsilon) = 2.15 ps and the pressure unit is 41.9 MPa =
419 bar. Conversions to kelvin, bar and kJ/mol happen only when printing
(`src/framework/Units.h`).

**The potential.** Lennard-Jones, cut at r_c = 3 sigma and shifted to zero
there, with the nearest-image convention. The shift keeps the energy
continuous, which molecular dynamics needs to conserve it. Because the cut
leaves out the attraction beyond r_c, the System also provides the standard
long-range corrections (the shift undone, plus the tail with g = 1). Results
are quoted with the corrections; the uncorrected ones are called "model".
Without the corrections the pressure of the liquid is off by 0.4, twenty
times the pressure we are looking for.

**The virial.** As in the handout: V = -1/2 sum over pairs of r_ij . F_ij, and
P = N T / V - (2/3) V / V. Attraction gives a positive virial.

**Internal energy.** U/N = 3/2 T + <Phi>/N for every method. In molecular
dynamics the kinetic energy is really (3N - 3)/2 T because the total momentum
is fixed, which makes a difference of 3T/2N; adding 3/2 T instead keeps MD,
MC and g(r) comparable in a small box.

**A step.** One molecular dynamics time step, or one Monte Carlo sweep of N
attempted moves. Runs are `warmup` steps without measuring, then `production`
steps with.

**Threads.** One System belongs to one thread. No static variables, no shared
random number generators. Whatever needs data from a running simulation gets a
copy from the framework (see INTEGRATION.md, section 5). So nothing outside
the framework contains a lock.

**Random numbers.** Every random choice comes from a `std::mt19937_64` owned
by the object and seeded from the configuration. The same seed must give the
same run, alone or next to nine others. The tests check this.

**Errors.** Wrong arguments throw `std::invalid_argument`, misuse throws
`std::logic_error`. A run that throws is shown as failed with the message; it
does not take the program down.

**Code.** C++20, standard library, Eigen, Qt, Qat, Coin/SoQt and nothing else.
One class per header, the header says what the class promises, and the
comments say why rather than what.

## 3. The parts

For each part: what the handout asks for, the files, what the other parts need
from it, the decisions inside it and how it is tested. "Test" always means a
program in `tests/` that `ctest` runs.

### 3.1 The model: `src/model/`

*Asked for:* a System class with N particles in a cubic box; starting positions
and velocities; periodic boundaries and nearest image; move particle i and
get the change of energy; kinetic energy, potential energy, virial; rescale to
a temperature; safe to use in several threads.

*Files:* `System.h`, `System.cpp`, `tests/test_system.cpp`.

*What the other parts call:*

| caller | functions |
|---|---|
| every part | `size()`, `boxLength()`, `volume()`, `density()`, `cutoff()`, `position(i)`, `positions()`, `separation(i, j)`, `minimumImage(d)`, `wrap(r)` |
| MD | `velocity(i)`, `setVelocity(i, v)`, `setPosition(i, r)`, `computeForces()`, `forces()`, `rescale(T)`, `temperature()` |
| processes | `setDensity(rho)`: the box and all positions are scaled, so that a run can be compressed or expanded on the way |
| MC | `tryMove(i, r)` (returns the change of energy and virial, changes nothing), `accept(move)` |
| MD, MC and the framework | `kineticEnergy()`, `potentialEnergy()`, `virial()`, `pressure(T)`, `energyCorrection()`, `virialCorrection()` |

*Decisions inside it:* N = 4 n^3 atoms on an fcc lattice, or at random for a
gas; Maxwell-Boltzmann velocities with no net momentum and exactly the wanted
temperature; all pairs are summed directly (fine up to about 1000 atoms).
After `setPosition` the energies are out of date until `computeForces()`, and
asking for them in between throws, so that a forgotten update cannot go
unnoticed.

*Tested by:* `test_system`. It checks the lattice (12 neighbours at
a/sqrt(2)), the energy and virial against a slow sum over all 27 copies of the
box, the forces against numerical derivatives of the energy, the virial
against the change of energy with volume, that 5000 single-atom moves keep the
energy right to 1e-9, and that eight systems in eight threads give the same
numbers as one after the other.

### 3.2 Molecular dynamics: `src/md/`

*Asked for:* velocity Verlet (ACP 18.3.1); temperature selection during a short
warm-up (ACP 18.3.2), switched off before measuring; time steps from 0.002 to
0.005; temperature, internal energy and pressure; several runs in several
threads; the gas first; a reusable class.

*Files:* `MolecularDynamics.h`, `MolecularDynamics.cpp`, `tests/test_md.cpp`.

*Interface:* it implements `Simulation` (section 3.6): `advance(phase)` is one
time step, `sample()` returns the observables.

*Decisions inside it:* while warming up, the velocities are rescaled after
200, 400, 800, ... steps, using the mean temperature since the last time. A
plain rescaling by sqrt(T_wanted / T_mean) never quite arrives, because only
the fraction (3N/2) / C_V of the energy put in stays kinetic; so the
correction is enlarged by C_V / (3N/2), with C_V from the fluctuations of the
kinetic energy. This brings the liquid to T* = 0.7512 for a wanted 0.751.

For runs that change their temperature on the way there is also a thermostat,
`setTemperature(T)`: each call moves the kinetic temperature a quarter of the
way to T. The framework calls it every five steps.

*Tested by:* `test_md`: the energy stays within 1e-3 per atom over
5000 steps and does not drift, the energy error falls by four when the step is
halved, the momentum stays zero, a run reversed in time comes back to its
start to 1e-8, the temperature after warm-up is within 2 % of the wanted
one, and the thermostat holds a temperature it is given.

### 3.3 Monte Carlo: `src/mc/`

*Asked for:* Metropolis sampling, one particle at a time through the System
interface; acceptance kept between 30 % and 70 % by tuning the proposal; time
series and autocorrelation to judge the burn-in; average potential energy,
pressure from the virial, heat capacity from the fluctuations; a reusable
class.

*Files:* `MonteCarlo.h`, `MonteCarlo.cpp`, `tests/test_mc.cpp`.

*Interface:* it implements `Simulation`: `advance(phase)` is one sweep.

*Decisions inside it:* a move shifts a random atom by up to +-delta in each
direction. While warming up, delta goes up or down by 2 % after every sweep,
aiming at 50 %; in production it is fixed, because a step size that keeps
changing breaks detailed balance. The energy is updated move by move and
recalculated from scratch every 100 sweeps. `setTemperature(T)` lets the
chain go on at another temperature; from then on delta adapts again.

*Tested by:* `test_mc`: acceptance between 30 and 70 % in the liquid
and the solid with a fixed delta in production; the running energy equals a
full recalculation; the same seed gives the same chain; and a dilute gas has
the energy that the second virial coefficient predicts, to 5 %.

*One thing the handout's rule cannot do:* in the gas nearly every move is
accepted whatever delta is, because there is nothing to bump into. Delta ends
at its upper limit, half the box, with 94 % accepted. That is the best
possible sampling, not a failure.

### 3.4 Post-processing: `src/post/`

*Asked for:* g(r) from a histogram of pair distances, for either method; energy
and pressure from g(r) as an independent check; reusable classes.

*Files:* `RadialDistribution.h/.cpp`, `Statistics.h/.cpp`,
`Structure.h/.cpp`, `tests/test_post.cpp`.

*Interface:* `RadialDistribution` implements `Observer` (section 3.6): it is
shown the System every so many steps and adds the configuration.
`Statistics` gives means, errors, autocorrelation functions and times;
Monte Carlo and the report use it. `Structure` gives the numbers that
tell the phases apart from one configuration: the bond order Q6 (1 for a
perfect fcc crystal, near 0 for a liquid), the number of neighbours, g(r) of
one moment. The framework puts them in every sample and every frame.

*Decisions inside it:* each pair is counted once and g is normalised with
N(N - 1) as in the handout, so that g = 1 for atoms that ignore each other.
The handout's integrals for U and P then need a factor (N - 1)/N in front of
the measured part; without it the energy of 256 atoms is off by 0.4 %. The
bins are 0.002 sigma wide: g rises so steeply near r = sigma that bins of
0.01 already shift the pressure by 0.02.

*Tested by:* `test_post`: an fcc crystal has 12, 18 and 42 neighbours
inside its first three shells; uncorrelated atoms give g = 1; the energy and
the pressure from g(r) agree with the direct sums on the same configurations
to 0.002 and 0.005; and the autocorrelation time of a series with a known
memory comes out right.

### 3.5 Visualization: `src/vis/`

*Asked for:* real-time 3D views of the molecules in the box with Open Inventor;
a visual check of the starting positions; later, a look at the configuration
while MD or MC runs; reusable classes.

*Files:* `MoleculeScene.h/.cpp` (the scene graph, Coin only),
`AtomColours.h/.cpp` (the colour of each atom from its speed, its neighbours
or how far it has wandered), `MoleculeViewer.h/.cpp` (a Qt widget with an SoQt
examiner viewer), `OffscreenRenderer.h/.cpp` (the same scene drawn into a
picture without a window), `apps/viewsystem.cpp` (the test program),
`apps/snapshot.cpp` (a picture from the command line).

*Interface:* `MoleculeViewer::showFrame(frame, colouring)`. The frame is a
copy (`Run::lastFrame()`), because Open Inventor is not thread safe and must
only be touched from the thread that draws.

*Tested by:* `viewsystem solid` shows the fcc lattice; `viewsystem liquid MD`
shows it melt; the stage of the main program shows the atoms of the live view
and of the selected run, coloured. The scene, the colours and the pictures
drawn without a window are also checked by `test_gui`.

### 3.6 The framework and the window: `src/framework/`, `src/gui/`, `apps/`

*Asked for:* a framework that runs MD and MC under different configurations in
several threads and shows the results as they accumulate; a user interface
and a configuration tool; interfaces for the simulation methods and the
measurements; tests of the whole.

*The two interfaces* (`src/framework/Simulation.h`):

```cpp
class Simulation {                 // implemented by MD and MC
public:
    enum class Phase { WARMUP, PRODUCTION };
    virtual std::string method() const = 0;      // "MD", "MC"
    virtual void advance(Phase phase) = 0;       // one time step or one sweep
    virtual Sample sample() const = 0;           // observables of this moment
    virtual const System& system() const = 0;
};

class Observer {                   // implemented by post-processing
public:
    virtual void observe(const System& system, const Sample& sample) = 0;
};
```

The rest is in [INTEGRATION.md](INTEGRATION.md).

*Written first:* these two headers, `RunConfig`, and a fake Simulation that
let everything above be built and tested before MD and MC existed.

*Built on top:* processes (runs led across a phase boundary), frames and
films, and the live view in which one simulation is steered on the phase
diagram.

*For everything that plots:* `PlotPane` and `SeriesPlot` in `src/gui/`. All
plots of the project are Qat `PlotView`s; these two make one fit into a
window with others and fill it from a list of curves.

*For the report:* the result files and `src/framework/Data.h`, which reads
them back in C++ (INTEGRATION.md, section 7, "Getting the data out").

*Tested by:* `test_framework`, with a fake simulation that only counts its
calls; `test_agreement`, MD against MC against g(r); and `test_gui`, the
window without a screen (INTEGRATION.md, section 9).

### 3.7 The report: `report/`, `apps/makeplots.cpp`, `apps/analyse.cpp`

*Asked for:* the final runs, and a report in LaTeX: introduction, methods,
plots, limitations and failures, conclusions.

*Files:* `report/report.tex`, `report/figures/`, `apps/makeplots.cpp` (the
figures and tables of the report), `apps/analyse.cpp` (an example of analysis
to start from), `config/*.cfg`.

*Interface:* the files that `argonbatch` writes: `summary.csv` with one row
per run, and per run `series.dat`, `rdf.dat`, `autocorrelation.dat`,
`final.xyz` and, for a process, `frames.bin`. Their columns are named in the
first line of each file. `argondata <folder>` says what is in a folder;
`Data.h` reads the files in C++ (`readTable`, `readSummaryTable`,
`readFrames`, `readConfiguration`); the plots are made with Qat. There is
no Python in it, and nothing that the course does not use.

*Tested by:* `argonbatch config/production.cfg results/production` followed by
`makeplots` reproduces every figure and table of the report, and
`argonbatch config/processes.cfg results/processes` followed by `animate`
reproduces the films.

### 3.8 The build

*Asked for:* the repository, `CMakeLists.txt`, `README.md`.

*Files:* `CMakeLists.txt`, `src/gui/CMakeLists.txt`, `README.md`.

*What it gives:* one command to build (`cmake -S . -B build && cmake
--build build`), one to test (`ctest --test-dir build`), and the rule that
no change is finished while a test fails. The core builds without Qt
(`-DARGON_GUI=OFF`), so a broken window never blocks the physics.

## 4. What each part needs from the others

| from | to | what |
|---|---|---|
| model | MD, MC, post-processing, visualization | `System.h` |
| framework | MD, MC | `Simulation.h`, `Sample` |
| framework | post-processing | `Observer` |
| framework | visualization | `Run::snapshot()` |
| MD, MC | framework | classes that implement `Simulation` |
| post-processing | framework, MC | `RadialDistribution`, `Statistics` |
| visualization | framework | `MoleculeViewer`, `AtomColours` |
| model, MD, MC | framework | `setDensity`, `setTemperature` for processes |
| post-processing | framework | `Structure` (bond order, neighbours) |
| framework | report | `argonbatch` and its files |

## 5. What keeps the parts independent

- **The framework does not need the simulations to be right.** It is tested
  with a fake simulation that only counts its calls, so it could be written
  and tested before MD and MC existed.
- **The interfaces are small on purpose.** `Simulation` has four functions
  and `Observer` has one. If something is missing, the place to add it is the
  `Sample` struct, which costs no part a rewrite.
- **Every class is checked alone before it is compared with another**,
  against something known: a lattice sum, a virial coefficient, a numerical
  derivative. So when two methods disagree it is clear where to look.
- **The window cannot hide a physics problem.** Every number in the window
  comes from the same `summarize()` that `argonbatch` prints, and
  `argonbatch` needs no window.

## 6. Where the code departs from the handout

1. The heat capacity is printed as C_V* = 3/2 N T* + (<Phi^2> - <Phi>^2) / T*^2.
   The first term should be 3/2 N: the kinetic energy is 3/2 N T*, and its
   derivative is 3/2 N. The code uses 3/2 N.
2. V = L^2 and "square box" are taken as L^3 and a cube.
3. The time unit is given as epsilon / (m sigma^2); it is sigma sqrt(m / epsilon),
   which does give the 2.15 ps quoted. And t* = T / T0 is taken as t / t0.
4. g(r): "for each particle ... every other particle" counts each pair twice,
   while the factor 2V / N(N - 1) is right for counting each pair once. The
   code counts each pair once.
5. The densities are given to two digits. At rho* = 0.98 the Lennard-Jones
   solid is at about -120 bar, not 5 bar; it reaches 5 bar at rho* = 0.990.
   For the liquid, rho* = 0.8220 instead of 0.82 already moves the pressure
   by 10 bar (section 5 of the report). The runs take the densities of the
   handout as given, and `config/pressure.cfg` has the densities at which the
   model has the handout's pressures.

Jiaqi Gan, 2026-11-26
