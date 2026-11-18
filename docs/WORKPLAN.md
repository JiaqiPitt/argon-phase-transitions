# Work plan: who does what

Hackathon 2026, "Thermodynamics of Argon Across a Phase Transition".
This is my proposal for how the eight jobs of the handout fit together: which
files each job owns, what it hands to the others, and when. It is written from
the seat of the integration specialist, because that is the job that has to
make the pieces meet. The integration job itself is described in
[INTEGRATION.md](INTEGRATION.md).

Everything named here exists in this folder and has been run, so the plan is a
description of something that works, not a wish list. Each team is free to
replace the code in its own folder; the interfaces and the tests are what
should stay.

## 1. The picture

```
                 Analyst             report/, apps/makeplots.cpp
                    |  reads results/
   +----------------+-----------------------------------------------+
   |  Integration   apps/argon.cpp  apps/argonbatch.cpp   src/gui/  |
   |                src/framework/  Run, RunManager, RunConfig, ... |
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
                          src/model/System            the Model

   Project manager: CMakeLists.txt, README.md, the repository, around all of it
```

An arrow downwards means "uses". Nobody uses anything above itself: the System
knows nothing about MD, MD knows nothing about the window. That is why the
System has to come first, and why the handout wants its interface on day 1.

## 2. Rules for everybody

These are the agreements that make results from different people comparable.
They are worth settling in the first meeting.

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
random number generators. Whoever needs data from a running simulation gets a
copy from the framework (see INTEGRATION.md, section 5). Then nobody except
the integration specialist has to write a lock.

**Random numbers.** Every random choice comes from a `std::mt19937_64` owned
by the object and seeded from the configuration. The same seed must give the
same run, alone or next to nine others. The tests check this.

**Errors.** Wrong arguments throw `std::invalid_argument`, misuse throws
`std::logic_error`. A run that throws is shown as failed with the message; it
does not take the program down.

**Code.** C++20, standard library, Eigen, Qt, Qat, Coin/SoQt and nothing else.
One class per header, the header says what the class promises, and the
comments say why rather than what.

## 3. The jobs

For each job: what the handout asks, the files, what the others need from it,
and when it counts as done. "Test" always means a program in `tests/` that
`ctest` runs.

### 3.1 The Model: `src/model/`

*Handout:* a System class with N particles in a cubic box; starting positions
and velocities; periodic boundaries and nearest image; move particle i and
get the change of energy; kinetic energy, potential energy, virial; rescale to
a temperature; safe to use in several threads.

*Files:* `System.h`, `System.cpp`, `tests/test_system.cpp`.

*What the others call:*

| who | functions |
|---|---|
| everyone | `size()`, `boxLength()`, `volume()`, `density()`, `cutoff()`, `position(i)`, `positions()`, `separation(i, j)`, `minimumImage(d)`, `wrap(r)` |
| MD | `velocity(i)`, `setVelocity(i, v)`, `setPosition(i, r)`, `computeForces()`, `forces()`, `rescale(T)`, `temperature()` |
| processes | `setDensity(rho)`: the box and all positions are scaled, so that a run can be compressed or expanded on the way |
| MC | `tryMove(i, r)` (returns the change of energy and virial, changes nothing), `accept(move)` |
| all three | `kineticEnergy()`, `potentialEnergy()`, `virial()`, `pressure(T)`, `energyCorrection()`, `virialCorrection()` |

*Decisions inside it:* N = 4 n^3 atoms on an fcc lattice, or at random for a
gas; Maxwell-Boltzmann velocities with no net momentum and exactly the wanted
temperature; all pairs are summed directly (fine up to about 1000 atoms).
After `setPosition` the energies are out of date until `computeForces()`, and
asking for them in between throws, so that a forgotten update cannot go
unnoticed.

*Done when:* `test_system` passes. It checks the lattice (12 neighbours at
a/sqrt(2)), the energy and virial against a slow sum over all 27 copies of the
box, the forces against numerical derivatives of the energy, the virial
against the change of energy with volume, that 5000 single-atom moves keep the
energy right to 1e-9, and that eight systems in eight threads give the same
numbers as one after the other.

*Day 1:* `System.h` agreed and frozen. *Day 2:* the tests pass.

### 3.2 Molecular dynamics: `src/md/`

*Handout:* velocity Verlet (ACP 18.3.1); temperature selection during a short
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

*Done when:* `test_md` passes: the energy stays within 1e-3 per atom over
5000 steps and does not drift, the energy error falls by four when the step is
halved, the momentum stays zero, a run reversed in time comes back to its
start to 1e-8, the temperature after warm-up is within 2 % of the wanted
one, and the thermostat holds a temperature it is given.

*Days 2-3:* gas, then liquid and solid. *Day 4:* the time step study.

### 3.3 Monte Carlo: `src/mc/`

*Handout:* Metropolis sampling, one particle at a time through the System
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

*Done when:* `test_mc` passes: acceptance between 30 and 70 % in the liquid
and the solid with a fixed delta in production; the running energy equals a
full recalculation; the same seed gives the same chain; and a dilute gas has
the energy that the second virial coefficient predicts, to 5 %.

*One thing the handout's rule cannot do:* in the gas nearly every move is
accepted whatever delta is, because there is nothing to bump into. Delta ends
at its upper limit, half the box, with 94 % accepted. That is the best
possible sampling, not a failure.

*Days 2-3:* the sampler. *Day 4:* autocorrelation and error bars.

### 3.4 Post-processing: `src/post/`

*Handout:* g(r) from a histogram of pair distances, for either method; energy
and pressure from g(r) as an independent check; reusable classes.

*Files:* `RadialDistribution.h/.cpp`, `Statistics.h/.cpp`,
`Structure.h/.cpp`, `tests/test_post.cpp`.

*Interface:* `RadialDistribution` implements `Observer` (section 3.6): it is
shown the System every so many steps and adds the configuration.
`Statistics` gives means, errors, autocorrelation functions and times; the
Monte Carlo expert and the analyst use it. `Structure` gives the numbers that
tell the phases apart from one configuration: the bond order Q6 (1 for a
perfect fcc crystal, near 0 for a liquid), the number of neighbours, g(r) of
one moment. The framework puts them in every sample and every frame.

*Decisions inside it:* each pair is counted once and g is normalised with
N(N - 1) as in the handout, so that g = 1 for atoms that ignore each other.
The handout's integrals for U and P then need a factor (N - 1)/N in front of
the measured part; without it the energy of 256 atoms is off by 0.4 %. The
bins are 0.002 sigma wide: g rises so steeply near r = sigma that bins of
0.01 already shift the pressure by 0.02.

*Done when:* `test_post` passes: an fcc crystal has 12, 18 and 42 neighbours
inside its first three shells; uncorrelated atoms give g = 1; the energy and
the pressure from g(r) agree with the direct sums on the same configurations
to 0.002 and 0.005; and the autocorrelation time of a series with a known
memory comes out right.

*Days 2-3:* g(r). *Day 4:* the integrals, with the Monte Carlo expert.

### 3.5 Visualization: `src/vis/`

*Handout:* real-time 3D views of the molecules in the box with Open Inventor;
a visual check of the starting positions; later, spy on the configuration
while MD or MC runs; reusable classes; work with the integration specialist.

*Files:* `MoleculeScene.h/.cpp` (the scene graph, Coin only),
`AtomColours.h/.cpp` (the colour of each atom from its speed, its neighbours
or how far it has wandered), `MoleculeViewer.h/.cpp` (a Qt widget with an SoQt
examiner viewer), `OffscreenRenderer.h/.cpp` (the same scene drawn into a
picture without a window), `apps/viewsystem.cpp` (the test program),
`apps/snapshot.cpp` (a picture from the command line).

*Interface:* `MoleculeViewer::showFrame(frame, colouring)`. The frame is a
copy (`Run::lastFrame()`), because Open Inventor is not thread safe and must
only be touched from the thread that draws.

*Done when:* `viewsystem solid` shows the fcc lattice (day 2);
`viewsystem liquid MD` shows it melt (day 3); the stage of the main program
shows the atoms of the live view and of the selected run, coloured (day 4).

### 3.6 Integration: `src/framework/`, `src/gui/`, `apps/`

*Handout:* a framework that runs MD and MC under different configurations in
several threads and shows the results as they accumulate; a user interface
and a configuration tool; interfaces for the MD, MC and post-processing
teams; tester of the whole.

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

*Day 1:* these two headers, `RunConfig`, and a fake Simulation that lets
everything above be built and tested before MD and MC exist.

*By the end of the week:* processes (runs led across a phase boundary),
frames and films, and the live view in which one simulation is steered on
the phase diagram.

*For everybody who plots:* `PlotPane` and `SeriesPlot` in `src/gui/`. All
plots of the project are Qat `PlotView`s; these two make one fit into a
window with others and fill it from a list of curves.

*For the analyst:* the result files and `src/framework/Data.h`, which reads
them back in C++ (INTEGRATION.md, section 7, "Getting the data out").

### 3.7 Analyst: `report/`, `apps/makeplots.cpp`, `apps/analyse.cpp`

*Handout:* runs the procedures and writes the report in LaTeX: introduction,
methods, plots, limitations and failures, conclusions; raises a flag when a
result looks wrong.

*Files:* `report/report.tex`, `report/figures/`, `apps/makeplots.cpp` (the
figures and tables of the report), `apps/analyse.cpp` (an example of analysis
to start from), `config/*.cfg`.

*Interface:* the files that `argonbatch` writes: `summary.csv` with one row
per run, and per run `series.dat`, `rdf.dat`, `autocorrelation.dat`,
`final.xyz` and, for a process, `frames.bin`. Their columns are named in the
first line of each file. `argondata <folder>` says what is in a folder;
`Data.h` reads the files in C++ (`readTable`, `readSummaryTable`,
`readFrames`, `readConfiguration`); the plots are made with Qat. The analyst
writes no Python and needs nothing that the course does not use.

*Done when:* `argonbatch config/production.cfg results/production` followed by
`makeplots` reproduces every figure and table of the report, and
`argonbatch config/processes.cfg results/processes` followed by `animate`
reproduces the films.

*From day 2:* a skeleton with the methods section. *Days 4-5:* numbers.

### 3.8 Project manager

*Handout:* the repository, `CMakeLists.txt`, `README.md`, communication.

*Files:* `CMakeLists.txt`, `src/gui/CMakeLists.txt`, `README.md`.

*What the others need:* one command to build (`cmake -S . -B build && cmake
--build build`), one to test (`ctest --test-dir build`), and a rule that
nothing is merged while a test fails. The core builds without Qt
(`-DARGON_GUI=OFF`), so a broken window never blocks the physics.

*Before day 1:* the repository with this layout and an empty build.

## 4. Calendar

The handout says roles are assigned in the week before the hackathon, the
hackathon is the week after Thanksgiving, and class meets on December 1, 3
and 8. (Its sentence reads "the 1st, 3rd, and of November"; I take that to be
December 1 and 3.)

| when | what must exist | who |
|---|---|---|
| by Fri Nov 27 | roles fixed; repository, layout and an empty build | everyone; project manager |
| Mon Nov 30 (day 1) | `System.h` frozen; `Simulation.h`, `RunConfig.h` and the fake simulation published; conventions of section 2 agreed | Model; integration |
| Tue Dec 1 (class) | `test_system` passes; MD and MC run the gas from a small main program; the viewer shows the lattice | Model; MD, MC; visualization |
| Wed Dec 2 | MD and MC implement `Simulation`; g(r) implements `Observer`; `argonbatch` runs all six runs | MD, MC, post; integration |
| Thu Dec 3 (class) | first table: MD against MC against g(r) for three states; the window shows live plots | analyst; integration |
| Fri Dec 4 | time step study, autocorrelation and error bars, atoms on the stage; processes across the phase boundaries and the live view; all tests pass | MD, MC, post, visualization; integration |
| Tue Dec 8 (class) | report draft with final numbers; demonstration | analyst; everyone |
| finals week | larger systems, extra state points, polish | everyone |

## 5. Hand-overs

| from | to | what | when |
|---|---|---|---|
| Model | MD, MC, post, vis | `System.h` | day 1 |
| integration | MD, MC | `Simulation.h`, `Sample` | day 1 |
| integration | post | `Observer` | day 1 |
| integration | vis | `Run::snapshot()` | day 2 |
| MD, MC | integration | classes that implement `Simulation` | day 3 |
| post | integration, MC | `RadialDistribution`, `Statistics` | day 3 |
| vis | integration | `MoleculeViewer`, `AtomColours` | day 4 |
| Model, MD, MC | integration | `setDensity`, `setTemperature` for processes | day 4 |
| post | integration | `Structure` (bond order, neighbours) | day 4 |
| integration | analyst | `argonbatch` and its files | day 3 |
| analyst | everyone | results that look wrong | at once |

## 6. What could go wrong

- **The System is late.** Then nothing above it can be tested. The framework
  and the window do not have to wait: they are tested with the fake
  simulation. MD and MC can start from the System of the textbook examples
  and switch when the real one arrives.
- **An interface changes on day 3.** Each interface is small on purpose.
  `Simulation` has four functions and `Observer` has one. If something is
  missing, the place to add it is the `Sample` struct, which costs nobody a
  rewrite.
- **Two methods disagree and nobody knows which is wrong.** That is what the
  tests of section 3 are for: each class is checked alone against something
  known (a lattice sum, a virial coefficient, a numerical derivative) before
  it is compared with another class.
- **The window hides a physics problem.** Every number in the window comes
  from the same `summarize()` that `argonbatch` prints, and `argonbatch` needs
  no window.

## 7. Questions for the professor

Things in the handout I would check before relying on them:

1. The heat capacity is printed as C_V* = 3/2 N T* + (<Phi^2> - <Phi>^2) / T*^2.
   The first term should be 3/2 N: the kinetic energy is 3/2 N T*, and its
   derivative is 3/2 N. The code uses 3/2 N.
2. V = L^2 and "square box" should be L^3 and a cube.
3. The time unit is given as epsilon / (m sigma^2); it is sigma sqrt(m / epsilon),
   which does give the 2.15 ps quoted. And t* = T / T0 should be t / t0.
4. The repository is called github in one place and gitlab in another.
5. The sentence about the integration specialist stops at "providing a".
6. g(r): "for each particle ... every other particle" counts each pair twice,
   while the factor 2V / N(N - 1) is right for counting each pair once. The
   code counts each pair once.
7. The densities are given to two digits. At rho* = 0.98 the Lennard-Jones
   solid is at about -120 bar, not 5 bar; it reaches 5 bar at rho* = 0.990.
   For the liquid, rho* = 0.8220 instead of 0.82 already moves the pressure
   by 10 bar (section 5 of the report). Should we take the pressures of
   Table 2 as targets, or only the densities?

Jiaqi Gan, 2026-11-17
