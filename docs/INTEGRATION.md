# Integration: the framework, the window and the tests

This is the document for my job in the hackathon, the integration specialist.
It says what I built, which interfaces the other teams have to follow, how the
threads work, how the program is configured and used, and how the whole thing
is tested. The work of the other jobs is in [WORKPLAN.md](WORKPLAN.md); the
numbers of the tests are in [TESTING.md](TESTING.md); how to use the programs,
step by step, is in [GUIDE.md](GUIDE.md).

To try it:

```
cmake -S . -B build && cmake --build build -j
./bin/argon                                 # the window: the live view, with atoms moving
./bin/argon --hackathon                     # the window, with the six runs of the handout on the bench
./bin/argonbatch config/quick.cfg out       # the same machinery without a window
./bin/argondata out                         # what that has left behind
ctest --test-dir build --output-on-failure  # all tests
```

Everything is C++: the simulation, the window, the plots, the analysis, the
films. The plots are all made with Qat, the plotting library of the course
(section 7, "The plots").

## 1. What the handout asks, and where the answer is

| the handout | where |
|---|---|
| "brings all of the computational components into a common framework" | `src/framework/`: `Simulation`, `Observer`, `Run`, `RunManager` (sections 2-5) |
| "a user interface" that "uses both the code for MD and MC processes and runs them in multiple threads, and displays a rich set of results as the data is accumulated" | `apps/argon.cpp`, `src/gui/` (section 7) |
| "a configuration tool"; runs "under different configurations" that can be "configured, run, monitored" | `RunConfig`, the configuration files, the dialog (section 6) |
| "becomes a tester for the final software project" | `tests/`, seven test programs, 2620 checks (section 9) |
| "design a framework for executing and controlling their code" | `Run`: start, pause, resume, stop, progress, failure (section 5) |
| "Which object-oriented design principles can be applied?" | section 4 |
| "Are there interfaces that MD, MC, and post-processing teams should adhere to?" | yes, two: `Simulation` and `Observer` (section 3) |
| visualization "should work together with the integration specialist to integrate visualization of particle movements into an overall program" | `Run::lastFrame()` and the stage, on which the atoms move next to the phase diagram, g(r) and the energy (section 7) |
| the title: "across a phase transition" | processes: runs that are taken across a phase boundary, live or recorded as a film (sections 6 and 7) |
| the analyst needs the numbers of every run | text files with named columns, `summary.csv`, and `Data.h` to read them back in C++ (section 7, "Getting the data out") |

## 2. The design on one page

```
  main thread                                   one thread per run
  -----------                                   ------------------
  MainWindow / argonbatch
        |
        | add(config), startAll(), update()
        v
   RunManager  ---- owns ---->  Run  ---------->  work():
   (the queue)                   |  owns            measure(0)
        ^                        |                  for every step:
        |                        +-- System            wait here if paused, leave if stopped
        | state(), step(),       +-- Simulation        simulation.advance(phase)
        | samples(from),         |    (MD or MC)        every so often: measure(step)
        | radialDistribution(),  +-- observers
        | snapshot()             |    time series      measure(step):
        |                        |    g(r)                sample = simulation.sample()
        +---- copies made -------+    snapshot            lock; store; show observers; unlock
              under one mutex
```

A `Run` is one configured simulation with its measurements. It owns
everything it works on, so runs share nothing and any number of them can go
at once. The thread of a run does two things in turn: it advances the
simulation, and every so many steps it measures. A mutex is held only while
measuring. Whatever another thread asks for is either an atomic number or a
copy made under that mutex.

Above the runs sits the `RunManager`: the list of runs and a queue that starts
them while processor cores are free. The window and the batch program are two
front ends to the same manager; neither contains any physics.

A run is either an experiment or a process. An experiment stays at one state
and measures it. A process is led through the phase diagram, from one state
to another, and can record frames: the atoms and the numbers of a moment,
enough to draw it again later. An endless run is a process with no path of
its own; it is steered from outside, which is how the live view works.

Below, the framework knows the simulations only through `Simulation` and the
measurements only through `Observer`. It never includes `MolecularDynamics.h`
or `MonteCarlo.h`, except in the one file that builds the factory.

## 3. The interfaces the other teams follow

All of it is in one short header, `src/framework/Simulation.h`.

```cpp
struct Sample {                   // the observables at one moment, whole box
    unsigned long step;           // filled in by the Run
    double time;                  // MD: time in t0.  MC: sweeps
    double temperature;           // MD: 2K/(3N-3) now.  MC: the temperature of the chain
    double kinetic;               // MD: now.  MC: 3/2 N T
    double potential;             // of the cut and shifted model
    double virial;                // -1/2 sum r.F
    double pressure;              // N T / V - (2/3) virial / V
    double energyCorrection;      // add to potential: full Lennard-Jones estimate
    double pressureCorrection;    // add to pressure: full Lennard-Jones estimate
    double acceptance;            // MC: accepted fraction of the last sweep.  MD: -1
    double stepSize;              // MD: time step.  MC: largest displacement
    bool production;              // filled in by the Run
    double density, wanted;       // filled in by the Run: N/V now, and the temperature asked for
    double order, neighbours;     // filled in by the Run: bond order Q6, atoms within the cutoff
};

class Simulation {
public:
    enum class Phase { WARMUP, PRODUCTION };
    virtual ~Simulation() = default;
    virtual std::string method() const = 0;
    virtual void advance(Phase phase) = 0;
    virtual Sample sample() const = 0;
    virtual const System& system() const = 0;
    virtual void setTemperature(double temperature);   // optional, see below
};

class Observer {
public:
    virtual ~Observer() = default;
    virtual void observe(const System& system, const Sample& sample) = 0;
};
```

### For the MD and MC teams

1. Derive from `Simulation`. The constructor takes the `System&` and your own
   parameters.
2. `advance(phase)` does one unit of work: one time step, or one sweep of N
   attempted moves. In `WARMUP` you may steer yourself (rescale velocities,
   tune the step size). In `PRODUCTION` you must not; the measurements assume
   constant energy for MD and a fixed proposal for MC.
3. `sample()` reports the present configuration. It is `const` and should be
   cheap: the System already keeps energy and virial up to date.
4. Leave `step` and `production` alone; the Run sets them.
5. No threads, no locks, no files, no printing. The Run calls `advance` and
   `sample` from one thread, never at the same time.
6. No static variables, and your own random number generator, seeded from the
   configuration. The same seed must give the same run.
7. Throw an exception if something is wrong. The Run catches it, marks itself
   failed and keeps the message.
8. `setTemperature` is the one optional function. A process calls it every
   five steps with the temperature of the moment. Molecular dynamics answers
   by moving the velocities a quarter of the way there (a thermostat); Monte
   Carlo simply samples at the new temperature. A method that leaves the
   default cannot be used in a process, and the run says so.

### For the post-processing team

1. Derive from `Observer`. `observe` is called between two steps with the
   System as it is at that moment and the Sample that belongs to it.
2. Check `sample.production` if warm-up should be left out.
3. Write the class as if there were no threads. The Run holds its mutex
   around `observe`, and whoever reads your object from outside does it
   through `Run::read(...)` or receives a copy.
4. Keep `observe` short, or ask to be called less often; the simulation waits
   while you measure.

### What the framework needs from the System

Very little, on purpose: the constructor
`System(cells, density, temperature, seed, cutoff, start)`, and `size()`,
`boxLength()`, `cutoff()`, `positions()`, `velocities()`, and, for processes
that change the density, `setDensity()`. Everything else of the System is
between the Model and the MD and MC classes. The one hard requirement is the
thread rule: no static or shared data inside, so that two System objects in
two threads cannot touch each other.

## 4. Object-oriented design principles

The handout asks which principles apply. These are the ones I used, each with
the place where it shows.

**Program to an interface.** `Run`, `RunManager`, the window and the batch
program are written against `Simulation` and `Observer`. The proof that this
holds is in `tests/test_framework.cpp`: the framework is tested with a fake
simulation called `Probe` that only counts its calls. The framework was
finished and tested before it ever ran a real molecular dynamics step.

**Strategy.** Molecular dynamics and Monte Carlo are two interchangeable ways
of doing the same job, advancing a System. The Run holds a `Simulation` and
does not care which.

**Observer.** Measurements are attached to a run, not built into the
simulations. g(r) works on MD and on MC without either knowing about it, and
a new measurement is one new class and one call of `addObserver`.

**Factory, and open for extension.** `SimulationFactory` maps the method name
in a configuration to a function that makes the object. A third method (a
thermostat, a different Monte Carlo move) is added with one `add(...)` call;
the Run, the manager, the window, the file format and the dialog do not
change. The dialog fills its list of methods from the factory.

**One responsibility per class.** The System holds the state and the
energetics. A Simulation is an algorithm. An Observer is a measurement. A Run
executes and controls. The RunManager schedules. The window shows. `Results`
turns samples into averages. Because of this the batch program is a hundred
lines: it only connects parts that exist anyway.

**Model and view apart.** No Qt below `src/gui/` and `src/vis/`. The core
library builds with `-DARGON_GUI=OFF` on a machine that has neither Qt nor
Open Inventor, and every number the window shows comes from the same
`summarize()` that the batch program prints.

**Ownership says who may touch what (RAII).** A Run owns its System,
Simulation, observers and thread. Its destructor stops the thread and waits
for it, so a run can be removed, or the window closed, at any moment without
leaving a thread behind.

**Share nothing, hand over copies.** Instead of protecting shared data with
many locks, the design has almost no shared data. This is what lets the MD,
MC and post-processing classes be plain single-threaded code.

## 5. Threads

### Who owns what

| data | written by | read by others through |
|---|---|---|
| System, Simulation | the thread of the run only | never directly |
| samples, g(r), snapshot, extra observers | the thread of the run, inside the mutex | `samples(from)`, `radialDistribution()`, `snapshot()`, `read(f)`: copies or calls made inside the mutex |
| state, step, running time | the thread of the run | atomics: `state()`, `step()`, `progress()`, `stepsPerSecond()` |
| pause and stop requests | any thread | atomics and a condition variable |
| error message | the thread of the run, inside the mutex | `error()` |

There is one mutex per run and it is held for microseconds: while a sample is
stored and the observers look at the System. It is never held while the
simulation advances. The window therefore never waits for a time step, and a
simulation never waits for the window to draw.

### Control

`start()` launches the thread. `pause()` raises a flag; the thread sees it
before its next step and sleeps on a condition variable until `resume()` or
`stop()`. `stop()` ends the loop at the next step. All four return at once
and can be called from any thread. A run goes through these states:

```
 READY --start--> RUNNING <--pause/resume--> PAUSED
                     |                         |
                     +---- stop ----> STOPPED <+
                     +---- last step --> FINISHED
                     +---- exception --> FAILED    (error() says why)
```

A run is used once. To repeat it, add a run with the same configuration.

Two more controls exist for watching. `setPace(steps per second)` makes the
thread wait between steps, so that the atoms move at a speed the eye can
follow; 0 lets it run free. `steer(temperature, density)` tells an endless
run where to go. Both are atomic numbers that the thread reads between
steps. The temperature is handed to the thermostat at once. The density is
approached by changing the box length by at most a third of a percent every
five steps, because a box that shrinks faster than the atoms can get out of
each other's way blows the simulation up.

### The queue

`RunManager::start` only marks a run as queued. `update()` starts queued runs
while fewer than `maxThreads` are going; the default is one per processor
core. Somebody has to call `update()` now and then: the window does it from
its timer ten times a second, the batch program in `waitAll()`. With this the
user can add twenty runs and press Start; they take turns.

### Why not QThread

The textbook examples run their simulators in `QThread`s. I used `std::thread`
with `std::mutex`, `std::condition_variable` and `std::atomic` (ACP chapter 9)
so that the core needs no Qt and can be tested and run in batch without it.
The window polls with a `QTimer` instead of receiving a signal per step; at
ten thousand steps a second, signals would flood the event queue.

### What "thread safe" means for the System

Each run has its own System, so the System needs no lock. It needs to have no
hidden shared state: no static variables, no global random number generator.
`test_system` runs the same job in eight threads and one after the other and
requires identical numbers; `test_framework` does the same for whole runs,
six side by side against one alone.

### The window's own second thread

Averages with error bars take a moment for a long run (an autocorrelation
sum over 100 000 samples). The window works them out once a second with
`std::async` and picks the result up when it is ready, so the buttons never
freeze. Before a run is removed, the window waits for that task to finish.

## 6. Configuration

`RunConfig` (`src/framework/RunConfig.h`) holds everything that defines a
run. It can be filled in three ways that end in the same struct: a preset, a
configuration file, or the dialog.

### The file format

```
# comment
[liquid-md]
method      = MD
temperature = 0.751
density     = 0.82
```

One section per run; the name in brackets is the name of the run and of its
result folder. Keys that are left out keep their default.

| key | meaning | default |
|---|---|---|
| `method` | `MD` or `MC` (any name the factory knows) | MD |
| `temperature` | T* = T / 119.8 K | 0.751 |
| `density` | rho* = N sigma^3 / V | 0.82 |
| `cells` | fcc cells along each side; N = 4 cells^3 (3: 108, 4: 256, 5: 500, 6: 864) | 4 |
| `cutoff` | r_c in sigma; reduced to half the box if the box is small | 3 |
| `start` | `fcc` or `random` (random only works for a gas) | fcc |
| `seed` | for positions, velocities and Monte Carlo moves | 1 |
| `warmup` | steps or sweeps before measuring | 20000 |
| `production` | steps or sweeps that are measured | 100000 |
| `sample` | steps between samples of the observables | 10 |
| `rdf` | steps between configurations added to g(r) | 100 |
| `rdfmax`, `rdfbin` | range and bin width of g(r) in sigma | 5, 0.002 |
| `timestep` | MD: time step in t0 | 0.004 |
| `rescale` | MD: steps before the first velocity rescaling; the wait then doubles | 200 |
| `displacement` | MC: first guess of the largest displacement in sigma | 0.1 |
| `endtemperature` | a process: T* reached at the end of production, in a straight line | stays |
| `enddensity` | a process: rho* reached at the end of production | stays |
| `frames` | moments recorded during production, for replay | none |
| `pace` | steps per second during the run, for watching | as fast as it goes |
| `thermostat` | MD: `rescale` (velocities rescaled in the warm-up, constant energy after) or `andersen` (a heat bath all through: the canonical ensemble) | rescale |
| `collisions` | MD with the heat bath: collisions per atom and t0 | 1 |
| `pressure` | P* to hold: the box follows the pressure, and the density becomes a result | not held |
| `startfile` | a `final.xyz` of an earlier run to start from, with as many atoms; its arrangement is fitted into the box of this run | the lattice |

A key that does not exist is an error, not ignored, and the message carries
the line number: `runs.cfg, line 7: unknown key 'temprature'`. A value that
makes no sense is caught by `RunConfig::validate()` before any run starts:
`run 'liquid-md': density must be positive`.

### Presets and ready-made files

`preset("gas" | "liquid" | "solid", "MD" | "MC")` gives the state points of
Table 2 of the handout with settings that produce useful numbers in under a
minute. `hackathonSet()` is all six.

| file | what | time on ten cores |
|---|---|---|
| `config/quick.cfg` | three small runs to see that everything works | 1 s |
| `config/hackathon.cfg` | the six runs, 256 atoms | 40 s |
| `config/production.cfg` | the six runs, 864 atoms, cutoff 4: the numbers of the report | 13 min |
| `config/timestep.cfg` | the liquid at four time steps, and Monte Carlo | 3 min |
| `config/benchmark.cfg` | states for which NIST publishes reference values | 2 min |
| `config/density.cfg` | liquid and solid one percent denser, for dP/drho | 30 s |
| `config/pressure.cfg` | liquid and solid at the densities where the model has the 10 and 5 bar of the handout (0.8232 and 0.9898) | 30 s |
| `config/processes.cfg` | melting, freezing, condensing, evaporating, compressing | 40 s |

`process("melt" | "freeze" | "condense" | "evaporate" | "compress" |
"isobar")` gives the six processes; `processSet()` is all of them. The last
one heats the solid at a constant 10 bar with a heat bath: the crystal
expands from rho* = 1.01 to 0.89 and gives way at T* = 0.90 (107 K), where
at constant density it held until 1.62 (195 K). Argon melts at 84 K; what is
left of the difference is a crystal without a surface to start melting from.

### The dialog

![the configuration dialog](images/gui_dialog.png)

"New run..." opens it. Choosing a state point or a method loads the preset
for that pair; every value can then be changed. The last three rows turn the
run into a process. The line at the bottom repeats the numbers in ordinary
units. Values that belong to the other method are greyed out. OK is refused,
with the reason in red, while `validate()` objects.

## 7. The programs

### argon: the window

The window has two pages.

#### Explore: the live view

![the live view](images/explore.png)

This is the page the window opens with, and nothing has to be configured to
use it: a liquid of 256 atoms is already running. On the left are the atoms,
on the right four Qat plots that follow them, below them the numbers of the
moment. Together they are the stage (`StagePanel`):

- **the atoms**, at their true size (spheres of diameter sigma) and at one
  scale for a whole simulation or film, so that a change of density is seen
  as the box changing and not the atoms, in an Open Inventor viewer that can
  be turned with the
  mouse, coloured by speed (temperature becomes visible), by the number of
  neighbours (gas against liquid), or by how far each atom has wandered
  lately (solid against liquid);
- **the phase diagram** of the model, with its regions named, the path the
  system has taken, a dot for where it is and a ring for where it is being
  sent;
- **g(r)** of the last moments;
- **the energy** against temperature along the path, or the pressure against
  density if the path is a compression;
- **the two numbers that tell the phases apart**: the bond order of the
  crystal, and the number of neighbours;
- **the readouts**: temperature, density and pressure in SI units (K, kg/m³, MPa),
  the equilibrium phase from the diagram, and the structure observed in the atoms.
  The last two disagree whenever the system is caught on the wrong side of a
  line, a crystal that has not melted yet, for example.

Clicking or dragging on the phase diagram sends the system to that state, and
so do the two sliders. The first row of controls begins afresh: at one of the
three states of the handout, from the `final.xyz` of an earlier run, or with
a process, which starts from the lattice and leads the system along one of
six paths across a phase boundary, by the number of steps done, so that the
speed slider changes how fast the film runs and not the physics.

Three choices in the second row change what is simulated:

- **HOLD PRESSURE.** The run is steered with `Run::steerAtPressure` instead of
  `steer`: every five steps the box moves a hundredth of the way that the
  pressure of the moment asks for, so that the mean pressure settles at the
  one given and the density becomes a reading. A liquid at 0.80 told to hold
  1 MPa comes to rest at 0.8214; the table of NIST has 0.8216.
- **MONTE CARLO.** A second endless run, Monte Carlo, in a thread of its own,
  started from the atoms the first one has at that moment and steered to
  wherever the first one is. The stage draws its g(r) over the other and
  shows the potential energy of both. It is the cross-check of the project,
  made visible: two methods that share only the `System`.
- **ATOMS.** 256, 500 or 864.

The molecular dynamics of this page is coupled to a heat bath (Andersen), so
it is in the canonical ensemble at the temperature shown; velocities are not
rescaled.

![the melting process, playing](images/explore_melting.png)

Everything that happens is kept as a film, ten frames a second for the last
two and a half minutes. The slider at the bottom right goes back through it,
"Play" runs it forwards again, "Now" returns to the present. "Save film"
writes it as an animated GIF, with the frames in a file beside it; "Open
film" puts such a file of frames, or the `frames.bin` of any run, back on the
stage. The GIF is drawn by the `animate` program, which the window starts
and does not wait for.

The space bar pauses, and every control says what it does when the mouse
rests on it. There is no help button. Instead the window opens with a tour of
five steps (`Intro`): the page is dimmed except for the part a step is about,
a card beside it names that part, and two of the steps wait until the visitor
has used the page (a state selected on the diagram, a scenario started). The
page underneath is never blocked; the veil only paints. F1 runs the tour
again and `--no-intro` leaves it out.

![the introduction, at its second step](images/explore_intro.png)

The look is that of a flight display: black, thin rules instead of boxes,
what a thing is in small capitals and what it reads in large light figures,
and one colour, a light blue, for the system itself (its place on the
diagram, its path, the word that says which phase it should be in). All of
it is in `src/gui/Theme.h`, palette and style sheet, which the window applies
once; no widget carries colours of its own.

How it works: the page owns one endless `Run` (section 5) and a timer. Thirty
times a second the timer asks the run for its newest frame
(`Run::lastFrame()`, a copy) and hands it to the stage. If a process is
playing, the timer also calls `Run::steer` with the state the path has
reached. Nothing else connects the page to the simulation.

#### Experiments: the bench

![five runs: three started and held for the picture, two waiting their turn](images/gui_running.png)

On the left is the table of runs: state, a progress bar, speed, and the
averages so far. The buttons above act on all runs: Start puts every new run
in the queue, Pause and Stop do what they say, Remove takes out the selected
run. "Add the phase transitions" adds the six processes as runs. "Runs at
once" is the size of the queue's gate. Open and Save read and write
configuration files; "Save results" writes the same files as the batch
program. Each button has a tooltip, and Start with an empty list says how to
fill it.

On the right are the tabs.

**Time series** follows the run selected in the table: temperature,
potential energy, pressure, and for molecular dynamics the total energy on
its own scale, which is the plot to watch for drift. For Monte Carlo the
first and last plot show the accepted fraction and the step size instead.
Warm-up is grey. In the picture above the lattice is melting: the temperature
has dropped to 0.4 and the rescaling is bringing it back.

**g(r)** shows the pair correlation function of every run at once, in the
colours of the table. Molecular dynamics and Monte Carlo of the same state
fall on top of each other, which is the quickest check there is that both are
right.

![g(r) of five runs](images/gui_tab1.png)

**Autocorrelation** shows the autocorrelation function of the potential
energy of the selected run, with the integrated autocorrelation time and the
number of independent samples it leaves.

![autocorrelation](images/gui_tab2.png)

**Process** puts the selected run on the same stage as the live view. A run
that recorded frames has its whole path drawn, and the slider under the stage
plays it back; the other runs are marked on the phase diagram as small dots.

![a recorded process on the stage](images/gui_process.png)

**Results** is the table of averages with errors, in Lennard-Jones units and
in kelvin, kJ/mol and bar, including the energy and pressure from g(r).

![results](images/gui_tab4.png)

How the bench gets its data: a `QTimer` fires ten times a second. Each time
the window lets the manager start queued runs, asks every run for the samples
it does not have yet (`samples(from)`), and updates the table. Twice a second
it redraws the plots of the tab that is visible; long series are thinned to
700 points before drawing.

#### The plots

Every plot of the project is a Qat `PlotView`: the six of the bench, the four
of the stage (the phase diagram among them), the figures of the report, and
the example analysis. No plot is made with another tool or painted by hand.
(The strip of numbers under the stage and the colour scale of the atoms are
painted with `QPainter`; they are not plots.)

Qat was not made for all of this, so three small things sit on top of it.
They use only what Qat offers to its users.

| class | what it adds | how |
|---|---|---|
| `PlotPane` | a `PlotView` in a pane of any size | `PlotView` keeps a margin of a hundred pixels round the plot and sets its type for a window of 700 x 500 and more. The pane lets the view lay itself out for a pane 2.25 times as large and shows it that much smaller (a `QGraphicsView` can be scaled), so that four plots fit beside the atoms |
| `Plotables.h` | `PlotCurve`, `PlotRegion`, `PlotMarker`, `PlotLabel`, `PlotBackdrop` | each derives from Qat's `Plotable` and describes itself to the plotter, like `PlotProfile` does. Unlike Qat's own they can be changed after they are added: new points, then `PlotView::recreate()`. A plot that follows a simulation needs that |
| `SeriesPlot` | a plot of a few named curves with a key and fitted axes, in three lines of code | `PlotProfile` for points, `PlotCurve` for lines, `PlotKey` for the key |

A dark pane, for the stage, numbers its axes through Qat's
`CustomRangeDivider`, which takes a label for every division; that is how the
numbers come out light on dark. `PlotView` draws its frame and grid in black
and light grey, so on the stage they are switched off (`setGrid(false)`) and
a `PlotBackdrop` draws them in the colours of the stage.

The phase diagram (`PhaseDiagramWidget`) is such a pane with about forty
plotables: seven regions, six lines, the names, the states of the handout,
a second pair of scales in kelvin and kg/m³, and on top the paths of the
systems. A frame of the whole stage, all four plots drawn again and painted,
takes about five milliseconds (`test_gui` measures it), so thirty frames a
second leave room to spare.

![the phase diagram, a Qat plot](images/plot_diagram.png)

Two things about `PlotView` are worth knowing. I have them from reading its
source (Qat 6.1.4), not from an accident:

- A click on a plot opens Qat's control panel. A logarithmic axis asked for
  there over numbers that are not positive makes `PlotView` throw from inside
  a Qt slot, and Qt does not survive that. Most of what is plotted here is
  negative (energies), so a `PlotPane` keeps clicks away from the view. A
  click with the right button offers to copy or save the picture.
- `PlotView::save(file)` goes by way of the clipboard and leaves the picture
  there. The programs save with `QWidget::grab()` instead.

To add a plot of your own:

```cpp
SeriesPlot plot("Pressure of the liquid", "t (t0)", "P*");
plot.show({{"molecular dynamics", Qt::blue, points},            // dots
           {"mean", Qt::red, twoPoints, true}});                // a line
layout->addWidget(plot.pane());
```

or, with Qat alone, `PlotPane pane; pane.view()->add(&myPlotProfile);`.

### argonbatch: the same without a window

```
argonbatch runs.cfg results        # the runs of a file
argonbatch --hackathon results     # the six standard runs
argonbatch --processes results     # the six processes
argonbatch --write runs.cfg        # write the standard set to a file
argonbatch runs.cfg out --threads 4
```

It prints a line of progress every five seconds, then the table of results,
and writes

```
results/summary.txt                  the table of results, for reading
results/summary.csv                  the same and more, one row per run, for programs and spreadsheets (argon: K, kJ/mol, MPa)
results/runs.cfg                     the configuration that makes these runs again
results/<run>/series.dat             every sample: T, energies, pressure, acceptance, density, order
results/<run>/rdf.dat                g(r)
results/<run>/autocorrelation.dat    autocorrelation of the potential energy
results/<run>/final.xyz              the atoms of the last moment: positions and velocities
results/<run>/frames.bin             the film, if the run recorded frames
```

The first line of each text file names its columns. The exit code is not
zero if a run failed.

### Getting the data out: argondata, Data.h, analyse

Whoever analyses the runs afterwards should not have to learn the insides of
the framework, so everything a run has measured is in files that say what
they hold, and there are three ways in.

**Look.** `argondata` says what is in a folder:

```
$ ./bin/argondata results/processes/melt
results/processes/melt
  series.dat           6301 samples, 6000 of them in production
                       columns: step time production T K/N Phi/N (K+Phi)/N U/N P_model P acceptance step_size density T_wanted order neighbours
                       in production: T* = 1.2917 (154.8 K), U/N = -4.4806, P* = 6.05887, order = 0.566
  rdf.dat              g(r) in 1598 bins out to r = 3.19; highest peak 3.25 at r = 1.083
  autocorrelation.dat  of the potential energy, 2001 lags
  final.xyz            the last moment: 256 atoms in a box of 6.3925 sigma, positions and velocities
  frames.bin           301 frames of 256 atoms, steps 6000 to 126000, T* from 0.567 to 2.068, rho* from 0.9800 to 0.9800
```

For a folder with several runs it prints the table of their averages. The
one file that is not text, `frames.bin`, it turns into text:
`--xyz film.xyz` (every frame in the extended XYZ format, which OVITO, VMD
and ASE play) or `--frames table.dat` (one line of numbers per frame).

**Read, in C++.** `src/framework/Data.h` reads every file back:

```cpp
Table series = readTable("results/production/liquid-md/series.dat");
std::vector<double> pressure = series.where("production", "P");    // without the warm-up
Estimate mean = Statistics::average(pressure);                      // with its error

for (const Record& run : readSummaryTable("results/production/summary.csv"))
    std::cout << run.name << "  " << run["U"] << " +- " << run["U_err"] << "\n";

std::vector<Frame> film = readFrames("results/processes/melt/frames.bin");
Snapshot last = readConfiguration("results/production/liquid-md/final.xyz");
```

A column is asked for by its name, and a name that is not there throws with
the list of those that are. A file that is not what it should be throws with
the line. `Data.h` needs the core library only, no Qt.

**Start from an example.** `apps/analyse.cpp` is 150 lines that answer four
questions from the files alone, with four Qat plots: how long a block must be
before block averages are independent, at what temperature the heated crystal
gives way, what g(r) looks like before and after, and whether heating and
cooling follow the same path.

```
./bin/analyse results/production results/processes                # a window with the four plots
./bin/analyse results/production results/processes analysis.png   # the picture, no window
```

![the example analysis](images/analysis.png)

`summary.csv` and the `.dat` files open in any spreadsheet or plotting
program as they are; nothing here has to be used to get at the numbers.

### animate: a film from a recording

```
./bin/animate results/processes/melt/frames.bin melt.gif --title "Melting" --colour motion
./bin/animate film.frames pictures/           # PNG pictures in a folder instead
```

`animate` draws every frame of a recording as the whole stage, without a
window and without a screen: the atoms by Open Inventor into an off-screen
buffer, the plots by Qat. The pictures go into an animated GIF, which
`GifWriter` (`src/gui/`) writes: Qt reads that format but does not write it,
so the class chooses 255 colours for every picture by median cut, stores only
the part of a picture that differs from the one before, and does the LZW
compression of the format, some 300 lines in all. Options set the title, what the
colours of the atoms show, the size and the rate. "Save film" in the window
runs this program. Without CGL (on Linux) the atoms are drawn with an
OpenGL context of Qt's instead (`OffscreenRendererQt.cpp`), which gives the
same picture pixel for pixel on the Mac but has not been run on a Linux
machine by me. The six processes are in `docs/films/`:

![melting](films/melt.gif)

### viewsystem, snapshot, makeplots

`viewsystem solid` shows the starting lattice in a viewer; `viewsystem liquid
MD` shows a run while it goes. It is the visualization team's test program
and uses nothing but `Run` and `MoleculeViewer`. `snapshot liquid
picture.png` renders the same scene to a file without a window. `makeplots`
turns result folders into the figures and tables of the report; its figures
are Qat plots in the style of the textbook (`PlotView`, `PlotProfile`,
`PlotFunction1D` over an `InterpolatingFunction`, `PlotKey`). None of the
three programs that only make pictures (`makeplots`, `animate`, `analyse`
with a file name) opens a window or needs a screen.

## 8. How to plug in your class

**A new simulation method.** Write the class, then register it where the
factory is built (`SimulationFactory::standard()` in
`src/framework/SimulationFactory.cpp`), or in your own main program:

```cpp
SimulationFactory factory = SimulationFactory::standard();
factory.add("MYMD", [](System& system, const RunConfig& c) {
    return std::make_unique<MyDynamics>(system, c.timeStep, c.temperature);
});
RunManager manager(factory);
```

From then on `method = MYMD` works in configuration files and "MYMD" appears
in the dialog.

**A new measurement.** Write an `Observer` and attach it before the run
starts. Read it through `read`, which keeps the simulation thread out while
you look:

```cpp
auto mine = std::make_shared<MyObserver>();
run.addObserver(mine, 50);                 // every 50 steps
run.start();
...
run.read([&] { value = mine->result(); });
```

**Trying your class before the framework is on your machine.** You do not
need a Run. This is a complete test program:

```cpp
System system(4, 0.82, 0.751);
MolecularDynamics md(system, 0.004, 0.751);
for (int i = 0; i < 20000; ++i) md.advance(Simulation::Phase::WARMUP);
for (int i = 0; i < 20000; ++i) {
    md.advance(Simulation::Phase::PRODUCTION);
    Sample s = md.sample();
    ...
}
```

**Showing atoms.** `Run::lastFrame()` returns the positions with everything
needed to colour them; give it to `MoleculeViewer::showFrame`, or to a whole
`StagePanel`, from the thread that draws.

**A new process.** No code: a section in a configuration file with
`endtemperature` or `enddensity`, and `frames` if it should be replayed.

## 9. Testing

The handout makes the integration specialist the tester. I took that to mean
two things: tests for my own code, and tests that tell each team whether its
class is right before it is combined with anybody else's. A disagreement
between MD and MC on Thursday is useless if nobody can say which one is
wrong.

So every class is first tested alone against something known, and only then
together.

| program | checks | what it compares with |
|---|---|---|
| `test_system` | 1825 | lattice geometry; a slow sum over 27 copies of the box; numerical derivatives; the exact lattice sum of fcc; a box that changes size; the same job in 8 threads |
| `test_md` | 36 | conservation of energy and momentum; error falling as dt^2; time reversal; the wanted temperature; the thermostat; the heat bath against the canonical ensemble |
| `test_mc` | 31 | acceptance window; full recalculation of the energy; the second virial coefficient; a change of temperature |
| `test_post` | 41 | neighbour counts of fcc; g = 1 without correlations; direct sums of energy and virial; bond order of lattice, solid, liquid and gas; a series with known memory |
| `test_framework` | 373 | a fake simulation that counts its calls; pause, stop, failure; the queue; six runs side by side against one alone; the schedule of a process; frames and their files; an endless run steered by hand; a paced run; the phase diagram; constant pressure, the heat bath and a start from a file; every result file written and read back, and broken files refused |
| `test_agreement` | 18 | MD against MC against g(r) at one state; the virial expansion for the gas |
| `test_gui` | 296 | the Qat plots: pane, plotables, picking with the mouse, the phase diagram; the time the stage takes for a frame; an animated GIF written and read back; the dialog; the live view steered, paused and playing a process; a pressure held, Monte Carlo alongside, more atoms, a start from a file; an atom probed by number and by a double click, its trail, and letting go; the forces on the atoms adding up to nothing and their energies to twice the potential energy; a film saved, opened, played and made into a GIF; the introduction to the bench; the bench with runs added, started, paused, removed, saved; every tab drawn; a recorded process played back |

They are ordinary programs that return non-zero when a check fails, with a
sixty-line header (`tests/Check.h`) instead of a test library. `ctest` runs
all seven, 2620 checks, in about 55 seconds.

Beyond `ctest`:

- **Sanitizers.** `test_framework` and `test_system` run clean under
  `-fsanitize=thread`, and all core tests, the window test, `analyse` and
  `animate` under `-fsanitize=address,undefined`. The thread sanitizer is
  the one that matters for my job: it watches every access from two threads,
  and the test that reads four runs thousands of times while they go gives it
  plenty to watch. The address sanitizer earns its keep on the plots, where
  Qat's view holds plain pointers to plotables that somebody else owns.
- **Reference data.** `config/benchmark.cfg` reproduces the Lennard-Jones
  reference values of NIST to three or four digits (TESTING.md).
- **The window.** `test_gui` runs with `QT_QPA_PLATFORM=offscreen`, so it
  needs no screen. The Open Inventor viewers cannot run that way, so in the
  test the stage draws the atoms off screen into pictures; the scene, the
  colours and everything around them are the same code. The test also writes
  the screenshots of this document, so they cannot go out of date.

### What the tests found

These are things that were wrong or surprising. The first eleven were found
by a test and could not have been seen by looking at a plot; the last seven
turned up when the plots, the analysis and the live view were rebuilt.

1. **The handout's g(r) integrals need (N - 1)/N.** With g normalised by
   N(N - 1), the energy from g(r) was 0.4 % lower than the direct sum for 256
   atoms. Now they agree to 1e-4.
2. **The bins of g(r) must be narrow.** With bins of 0.01 sigma the pressure
   from g(r) was off by 0.016; with 0.002 by 0.001.
3. **MD has 3N - 3 degrees of freedom.** MD and MC disagreed on U/N by
   exactly 3T/2N until the kinetic part was defined the same way for both.
4. **Rescaling by sqrt(T_wanted / T) undershoots.** The liquid settled at
   0.7455 instead of 0.751 however long the warm-up. The fix uses the heat
   capacity (WORKPLAN.md, section 3.2).
5. **Error bars from a short autocorrelation window were a fifth too small**,
   seen by comparing with block averages. The window is now 10 tau.
6. **Velocity Verlet makes the temperature look slightly low.** The kinetic
   temperature is biased by a term of order dt^2; at dt = 0.005 it shifts U/N
   by 0.002. It is the reason MD sat consistently "hotter" than MC by about
   one standard error (report, section 4.4).
7. **A crystal near the freezing line does not melt.** At T* = 0.85,
   rho* = 0.90 a run that starts from the lattice stays solid, with a
   potential energy of -6.63 per atom where the liquid has -6.24. The states
   of the handout are not affected, but nobody should trust a new state point
   without looking at g(r).
8. **The tail correction is poor for a crystal.** It assumes g = 1 beyond the
   cutoff, and a crystal has shells of neighbours there. For a perfect fcc
   lattice with cutoff 3 the corrected energy is off by 0.05. The production
   runs use cutoff 4.
9. **In the gas the 30-70 % rule cannot be met**, and the gas needs ten times
   more MD steps than the liquid to settle its temperature.
10. **A scene made before Open Inventor is initialised crashes.** The viewer
    initialises it; drawing pictures without a viewer did not. The first run
    of the window test without a screen found it at once.
11. **A crystal melts late and a liquid freezes late.** Heated at
    rho* = 0.98 the crystal holds until T* = 1.62, and the melt cooled along
    the same path freezes at 0.72, while equilibrium has both phases between
    0.80 and 1.32. This is physics, not a fault, but it means that the phase
    a run reports depends on where it started. The stage shows both: what
    the equilibrium phase and the observed structure.
12. **Who is destroyed first.** The first run of `analyse` crashed on its
    way out: its window deleted the plots before the objects that owned them
    cleared them. `SeriesPlot` now copes with either order, and the window
    test and `analyse` run under the address sanitizer.
13. **"The first table in the window" is not the table of runs** once Qat's
    label editors, which have tables of their own, are in the window. The
    test asks for it by name now.
14. **A uniform liquid was called "clumps".** What the atoms look like was
    judged by how many atoms have eight neighbours or more, which cannot
    tell "evenly spread but not very dense" from "drops and empty space". A
    scan of 66 states across the diagram showed it; the test is now whether
    the atoms have more neighbours than their density allows if spread
    evenly.
15. **The critical temperature was off by 0.003.** I had 1.294 where NIST
    gives 1.291 for the model of the table. Found when the diagram was
    checked line by line against its sources and against our own runs.
16. **Removing a run ended the program.** Found by using it, not by a test:
    stop a run, press Remove, and the window was gone. While the table takes
    a row out it announces a new selection, and the plots then asked for a
    run whose place in the list was already empty. The earlier test removed
    runs too, but in an order that happened to be safe. The table is now kept
    quiet until it agrees with the list of runs, the selection can never
    point past the list, and the test stops and removes runs on every tab.
17. **The card of the introduction disappeared behind the atoms.** Found on
    a real screen, where I could not test: the 3D view is drawn by OpenGL in
    a surface of its own, on top of any widget laid over it, and without a
    screen the atoms are an ordinary picture that hides nothing. The card is
    now never placed over the 3D view, and a test checks that for every step.
    For the same reason the veil cannot dim the atoms, so the 3D view dims
    itself during the tour: the scene is drawn at a quarter of its brightness
    at every step but the one that is about it.
18. **Numbers that lose their minus sign.** With larger type the longest
    numbers along an axis (-3.9826) no longer fitted into the margin of the
    view and were cut off on the left, sign first. Seen in the screenshot of
    the bench that the test writes; the type along the axes of a paper pane
    is back at the size Qat gives it.

## 10. My week

| when | what I deliver |
|---|---|
| before day 1 | this document and WORKPLAN.md to the team; the repository layout agreed with the project manager |
| Mon Nov 30 | `Simulation.h` frozen; `RunConfig`, `Run`, `RunManager` and `test_framework` working with the fake simulation; `tests/Check.h` for everyone |
| Tue Dec 1 | `argonbatch` runs whatever MD and MC classes exist; the tests of each team in `ctest`; first look at each team's interface use |
| Wed Dec 2 | the window with table, time series and g(r); MD and MC registered in the factory |
| Thu Dec 3 | autocorrelation and results tabs; the stage with the visualization team; `test_agreement` |
| Fri Dec 4 | benchmark against NIST; sanitizer runs; production runs for the analyst; processes and the live view |
| Tue Dec 8 | demonstration; fixes from the analyst's red flags |

Each day ends with `ctest` passing on the main branch.

## 11. Limits

- A run can start from the atoms another one has left (`startfile`), but it
  starts its own count of steps and its own averages; a finished run cannot
  be extended.
- The queue counts runs, not cores: a run never uses more than one thread.
  With ten cores and six runs that is the right grain; forces are not
  computed in parallel.
- The two Open Inventor viewers are the one part I could not test
  automatically, because they need a real screen. Everything they show is
  tested by drawing it off screen.
- The time series of the bench are points, as `PlotProfile` draws them, and
  each redraw rebuilds them. With six runs this costs a few percent of one
  core.
- `PlotCurve` and the other plotables of ours are for linear axes. On a
  logarithmic axis `SeriesPlot` falls back to points.
- Constant pressure is a weak coupling of the box to the pressure (after
  Berendsen): the mean pressure and the mean density come out right, their
  fluctuations do not, so it is not the isothermal-isobaric ensemble. The
  heat bath (Andersen) is exact for averages but slows diffusion.
- The live view does 3800 steps a second with 256 atoms, 1150 with 500 and
  500 with 864 on this machine. A process is led by the number of steps
  done, so with more atoms it simply takes longer.
- The lines of the phase diagram come from the literature and were checked
  with our own runs (TESTING.md), but they are for the Lennard-Jones fluid
  with its long-range attraction. The atoms in the box feel a potential that
  ends at 3 sigma. For a uniform phase the difference is a correction that we
  add; for drops in a gas it is not, and they form at a somewhat lower
  temperature than the dome says.
- A film is an animated GIF of 255 colours a picture. Smooth shadings are
  dithered, which removes the bands and leaves a fine grain; a minute of film
  is several megabytes.
- Pictures off screen on Linux need a display or EGL, and that path was
  only tried on the Mac.
- All pairs are summed directly. Beyond a thousand atoms the System would
  need neighbour lists; nothing in the framework would have to change.

## 12. Decisions, in short

| decision | instead of | because |
|---|---|---|
| two small interfaces | one base class with many virtual functions | teams can start on day 1 and little can go wrong |
| `Sample` as a plain struct | named values in a map | fast, typed, and the place where new observables go |
| copies under one mutex | locks inside System, MD, MC | the other teams write no threading code at all |
| `std::thread` | `QThread` | the core builds and tests without Qt |
| the window polls with a timer | a signal per step | steps are too fast for the event queue |
| a queue in the manager | one thread per run at once | twenty runs on ten cores |
| a run is used once | restartable runs | no half-reset state to get wrong |
| unknown keys are errors | ignoring them | a typing mistake must not silently change a run |
| errors in the status bar | message boxes | the window can be tested without anybody clicking OK |
| a process is a property of a run | a third kind of simulation class | MD and MC only gain one optional function; the schedule lives in the framework |
| the live view steers an endless run | a separate live engine | pause, stop, threads and frames are the same tested code |
| the stage is fed frames | the stage reads the simulation | live view, replay and film are one panel with three sources |
| every plot is a Qat `PlotView`, shown scaled in a pane | charts drawn by hand with QPainter, or with another tool | one plotting tool for bench, stage, report and analysis, the one the course uses; five plotables and a pane were all it needed |
| the analysis and the films are C++ programs | Python scripts | one language and one build; whoever has compiled the project has everything |
| constant pressure by letting the box follow the pressure | Monte Carlo moves of the volume, or an extended-system barostat | twenty lines in `Run`, the same for MD and MC, and enough to put a run at 10 bar |
| the look in one header, applied to the application | colours set widget by widget | one place to change, and dialogs, tables and tabs follow by themselves |
| results as text files with named columns, and a reader for them | one binary file, or a database | they open anywhere, and reading them back takes one call |
| density changes a third of a percent at a time | setting the new box at once | atoms that are pushed into each other fly apart |

Jiaqi Gan, 2026-11-17
