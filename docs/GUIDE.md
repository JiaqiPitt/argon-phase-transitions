# How to use it

This is the guide for whoever sits down with the programs: what to type, what
to click, and where the numbers end up. How the thing is built inside is in
[INTEGRATION.md](INTEGRATION.md).

## 1. Build

A C++20 compiler, CMake 3.28 or later, Eigen, and for everything with a
window or a plot Qt 6, Qat, Coin with SoQt, and GSL. On the Mac these all come
from Homebrew, as for the course.

```
cmake -S . -B build
cmake --build build -j
```

The programs are then in `bin/`, and everything below is typed in the folder
of the project. `cmake -S . -B build -DARGON_GUI=OFF` builds only what needs no
Qt: `argonbatch`, `argondata` and their tests.

## 2. The programs

| program | what it is for | screen |
|---|---|---|
| `argon` | the window: watch the atoms and steer them; run experiments and watch the results | yes |
| `argonbatch` | run a set of simulations and write the results into a folder | no |
| `argondata` | see what is in a folder of results; turn recorded frames into text | no |
| `analyse` | an example of analysis after the runs, with four plots | only for its window |
| `makeplots` | the figures and tables of the report | no |
| `animate` | a film of a recorded process, as an animated GIF | no |
| `viewsystem` | the atoms of one run in a 3D viewer | yes |
| `snapshot` | a picture of the atoms of one state | no |

Each says how it is called when it is started with `--help`.

## 3. Watch the atoms

```
./bin/argon
```

The window opens on the page **Explore**, and a liquid of 256 argon atoms is
already running. Nothing has to be set up.

![the live view](images/explore.png)

On the left are the atoms; drag in the picture to turn the box, scroll to
zoom. They are drawn at their true size, spheres of diameter sigma (3.4 A),
in a gas as in a crystal, and the picture keeps its scale while a simulation
goes: a box that is squeezed is seen to shrink round atoms that stay as they
are, and a gas is seen to be mostly empty. FIT, under ADVANCED, fits the
picture to the box as it is now, for when a compression has made it small.
The white bar under the front edge of the box is the scale: a round number of
nanometres, given at the foot of the column on the left together with the
edge of the cell. It is part of the scene, so it turns and zooms with the
atoms and holds at any magnification. While a box is compressed the bar
keeps its length, as the picture keeps its scale.
IMAGES draws copies of the box round it, dimmer, 3 or 5 boxes a side (27 or
125 boxes): the box stands for an endless repetition of itself, and this
shows a piece of that larger system. The copies are the same atoms shown
again, not more atoms simulated.

One atom can be followed. Double-click it in the picture, or type its number
into PROBE: it is drawn white and glowing, the others stand back, the way it has come is
drawn as a line, and a column at the upper left of the picture gives its position (nm),
speed (m/s), displacement since the start (nm), coordination (neighbours
within 1.35 sigma), the force the other atoms put on it (pN) and its
potential energy (J). That energy is the sum of its pair energies with all
the others, so its mean over the atoms is twice the potential energy per
atom of the plot: each pair is counted for both of its atoms. Force and
energy are worked out from the positions of the frame, so they are there for
a film that is played back too. RELEASE, under the values, or a double click on empty space,
lets go of it. In a liquid most of the line is hidden behind the other atoms;
in a gas it is seen whole. The line breaks where the atom leaves the box on
one side and comes in on the other.

![an atom probed in the liquid](images/explore_probe.png)

On the right is the phase diagram with the place of the system on it; a click
on it sends the system there. PLOTS, in the bar, adds three charts beside it:
how the atoms are arranged (g(r)), their potential energy, and two numbers
that tell the phases apart. They are kept up to date while out of sight.
The strip below has temperature, density and
pressure in the units of argon, then two readings to take together:
EQUILIBRIUM PHASE, what the phase diagram has at this density and
temperature, and OBSERVED STRUCTURE, what the atoms in the box are doing. They differ when the system has not
caught up, a crystal that has not melted yet, for example.

**Send the atoms somewhere.** Click or drag on the phase diagram, or move the
Temperature and Density sliders. The dot is where the system is, the ring is
where it is going. The temperature follows at once, the box changes size
gradually.

The controls are one bar: PAUSE, INITIAL STATE, PROCESS, and the sliders for
temperature and density. That is all that is needed most of the time.
ADVANCED, at its right end, brings out three more rows: SIMULATION (constant
pressure, Monte Carlo alongside, the number of atoms, the speed), DISPLAY
(colours, the probe, periodic images) and RECORD (the film). Press it again
and they are gone.

**Watch a phase change.** The six entries under PROCESS start from
the lattice and lead the atoms across a phase boundary: MELT, FREEZE,
CONDENSE, EVAPORATE, COMPRESS, and ISOBAR, which melts the solid at a
constant 1 MPa (the 10 bar of the handout). Each takes one to two minutes; the SPEED slider makes it
slower or faster.

**Start again.** Under INITIAL STATE, SOLID 70 K, LIQUID 90 K and GAS 100 K begin afresh at the
three states of the handout (liquid and solid at the densities where the
model really has the 10 and 5 bar of the handout, 1 and 0.5 MPa). LOAD STATE... starts from the atoms an earlier run
has left in its `final.xyz`, at their density and temperature.

**Hold the pressure.** With HOLD PRESSURE ticked the box grows and shrinks
until the mean pressure is the number beside it, as on a laboratory bench.
The density is then a result: the density slider is off, and a click on the
diagram sets the temperature only. This is the way to see the liquid at 1
MPa, or to heat the solid until it melts where real argon does and not
several hundred MPa above.

**Two methods at once.** With MONTE CARLO ticked a Monte Carlo run of the
same atoms follows the molecular dynamics wherever it is sent. Its g(r) is
drawn over the other in amber, and a reading shows the potential energy of
both. They share nothing but the model, so where they agree, both are right.
Give them a few seconds after a change of state.

**More atoms.** ATOMS is 256, 500 or 864. More atoms give steadier numbers
(the pressure of 864 jumps half as much as that of 256) and are slower: on
my machine 3800, 1150 and 500 steps a second.

**The path.** A state picked by hand is shown as a point: where the system is
now (blue) and where it is being sent (the white ring). A process, and a film
that is opened, draw the whole way they have come as a path. The charts under
PLOTS keep everything since the last start, so stepping the temperature by
hand builds an energy curve there; INITIAL STATE or a process begins afresh.

**Pressure.** The reading is a mean over the last seconds. For 1500 steps
after a start or a jump of the temperature it shows "--": the atoms begin on
a lattice, far from equilibrium, and the pressure of those moments (tens of
MPa off) says nothing about the state.

**Colours.** Each scale is one hue from dark to light, and more is brighter.
*speed*: deep blue is slow, white is fast, so temperature becomes visible.
*neighbours*: grey is alone, white is surrounded, which separates gas from
liquid. *motion*: dark stays in place, bright wanders, which separates solid
from liquid.

**Speed.** How much time of the atoms passes in a second of yours. It changes
what you see, not the physics.

**The film.** (Under ADVANCED, in the row RECORD.) Everything is recorded, ten frames a second for the last two
and a half minutes. Move the FILM slider to go back, press PLAY to run it
again, NOW to return to the present. SAVE... writes an animated GIF and,
beside it, a file of frames; the GIF takes a few seconds and the line at the
right of the bar says when it is done. OPEN... shows a file of frames
again, or the `frames.bin` of any run.

**The introduction.** When the window opens, a tour of five steps runs over
the page: the page goes dim except for the part a step is about, and a card
beside it says what that part is. Two steps wait until you have done the
thing yourself (selected a state on the diagram, started a scenario). SKIP or
the Escape key ends it, F1 shows it again, and `./bin/argon --no-intro`
starts without it.

**Keys.** The space bar pauses. A right click on a plot copies or saves its
picture. F1 runs the introduction.

**The pressure reading** is a mean over the last seconds, with the scatter of
single moments beside it. In a box of 256 atoms one moment is 10 MPa off
either way, so a reading of -4 MPa and one of +1 MPa say the same. A
mean that stays negative is something else: a liquid or a crystal that is
being stretched, which a small box can hold for as long as one likes.

If the 3D picture gives trouble on your machine, `./bin/argon --no-3d` draws
the atoms as pictures instead; everything else is the same, only the box
cannot be turned.

## 4. Run experiments in the window

The page **Experiments** is the bench: a list of runs on the left, what they
measure on the right.

![five runs: three started and held for the picture, two waiting their turn](images/gui_running.png)

The first time the page is opened a short tour of five steps points at its
parts; SKIP or Escape ends it, F1 shows it again.

1. Put runs on the list with ADD. HANDOUT STATE POINTS is gas, liquid and
   solid, each with molecular dynamics and with Monte Carlo. PHASE
   TRANSITIONS is six runs that cross a phase boundary. NEW RUN... opens a
   dialog for one run of your own, and FROM FILE... reads a configuration
   file. `./bin/argon --hackathon` and `./bin/argon runs.cfg` start with the
   list filled.
2. Press **START**. As many runs go at once as PARALLEL RUNS says; the rest
   wait their turn.
3. Watch. Click a run in the table, then a tab: *Time series* of the selected
   run, *g(r)* of all runs together (one colour, each run its own kind of
   line, shown before its name above the plot), *Autocorrelation* of the potential
   energy, *Process* (the stage of the live view, with a slider to play a
   recorded run back), *Results* (the averages with their errors).
4. Under FILE, **EXPORT RESULTS...** writes everything into a folder, the
   same files as `argonbatch` (section 6), and **SAVE RUN LIST...** writes
   the list of runs to a configuration file.

Runs can be paused, stopped and removed while others go on. A run that fails
says why in its row and does not disturb the others.

## 5. Run experiments without a window

```
./bin/argonbatch config/hackathon.cfg results/mine     # the runs of a file, into a folder
./bin/argonbatch --hackathon results/mine              # the same six runs, without a file
./bin/argonbatch --processes results/mine              # the six processes
./bin/argonbatch runs.cfg out --threads 4              # at most four runs at once
```

It prints a line of progress every five seconds and the table of results at
the end. The ready-made files:

| file | what | time on ten cores |
|---|---|---|
| `config/quick.cfg` | three small runs to see that everything works | 1 s |
| `config/hackathon.cfg` | the six runs, 256 atoms | 40 s |
| `config/production.cfg` | the six runs, 864 atoms, cutoff 4: the numbers of the report | 13 min |
| `config/timestep.cfg` | the liquid at four time steps, and Monte Carlo | 3 min |
| `config/benchmark.cfg` | states for which NIST publishes reference values | 2 min |
| `config/density.cfg` | liquid and solid one percent denser | 30 s |
| `config/pressure.cfg` | liquid and solid at the densities where the model has the 10 and 5 bar of the handout | 30 s |
| `config/processes.cfg` | melting, freezing, condensing, evaporating, compressing, melting at 10 bar | 50 s |

A file of your own is a section per run:

```
[warm-liquid]
method      = MD
temperature = 0.9        # T* = T / 119.8 K
density     = 0.80       # rho* = N sigma^3 / V
cells       = 5          # 4 x 5^3 = 500 atoms
warmup      = 20000
production  = 100000

[heated]                 # a process: the temperature rises during production
method         = MD
temperature    = 0.6
density        = 0.98
endtemperature = 1.9
frames         = 300     # recorded, for a film

[at-10-bar]              # constant temperature and constant pressure
method      = MD
thermostat  = andersen   # a heat bath, in production too
temperature = 0.751
density     = 0.80       # where the box starts; it then follows the pressure
pressure    = 0.0239     # P* = P / 419 bar: 10 bar

[from-the-melt]          # starts from the atoms another run has left
method      = MC
temperature = 0.9
density     = 0.85
startfile   = results/mine/heated/final.xyz
```

Keys that are left out keep their default; INTEGRATION.md, section 6, lists
all of them. A key that does not exist is an error with the line number, so a
typing mistake cannot silently change a run. `./bin/argonbatch --write
runs.cfg` writes the standard set as a file to start from.

## 6. Where the numbers are

```
results/mine/summary.txt                 the table of results, for reading
results/mine/summary.csv                 the same and more, one row per run
results/mine/runs.cfg                    the configuration that makes these runs again
results/mine/<run>/series.dat            every sample of the run
results/mine/<run>/rdf.dat               g(r)
results/mine/<run>/autocorrelation.dat   autocorrelation of the potential energy
results/mine/<run>/final.xyz             the atoms of the last moment
results/mine/<run>/frames.bin            recorded frames, if the run has any
```

`./bin/argondata results/mine` prints the table of the runs, and
`./bin/argondata results/mine/<run>` says what a run has left: how many
samples, the columns, the means, how many frames.

All files but `frames.bin` are text and open in a spreadsheet or any plotting
program. The first line names the columns.

**series.dat**, one line per sample:

| column | what |
|---|---|
| `step`, `time` | MD: time in t0 = 2.15 ps. MC: sweeps |
| `production` | 0 during the warm-up, 1 while measuring |
| `T` | temperature T* |
| `K/N`, `Phi/N`, `(K+Phi)/N` | kinetic, potential and total energy per atom, of the cut and shifted model |
| `U/N` | internal energy per atom, 3/2 T + Phi/N with the long-range correction |
| `P_model`, `P` | pressure of the model, and with the long-range correction |
| `acceptance`, `step_size` | MC: accepted fraction and largest displacement. MD: -1 and the time step |
| `density`, `T_wanted` | what the run was at and was asked for at that moment (they change in a process) |
| `order`, `neighbours` | bond order Q6 (1 for fcc, near 0.1 for a fluid), and atoms within the cutoff |

**summary.csv**, one row per run: `name, method, atoms, T_set, rho, process`,
then each average with its error (`T, T_err, U, U_err, P, P_err, P_model,
P_model_err, Cv, Cv_err, Phi, Phi_err`), the values from g(r) (`U_rdf,
P_rdf`), `tau, acceptance, step_size, E_drift, E_scatter, samples, seconds,
dPdT, dPdT_err`, and the main results in the units of argon (`T_kelvin,
U_kJ_per_mol, P_MPa, Cv_J_per_mol_K`).

**final.xyz** is the extended XYZ format: the box in the second line, then
`Ar x y z vx vy vz` per atom, in Lennard-Jones units.

**frames.bin** is binary. As text:

```
./bin/argondata results/processes/melt --xyz melt.xyz        # a film for OVITO or VMD
./bin/argondata results/processes/melt --frames melt.dat     # one line of numbers per frame
```

## 7. Analyse

```
./bin/analyse results/production results/processes                # a window with four plots
./bin/analyse results/production results/processes analysis.png   # the picture, no window
```

![the example analysis](images/analysis.png)

`apps/analyse.cpp` is meant to be copied. It reads the files with `Data.h`,
works on them with `Statistics.h` and plots with Qat:

```cpp
#include "Data.h"
#include "Statistics.h"
#include "SeriesPlot.h"

Table series = readTable("results/production/liquid-md/series.dat");
std::vector<double> pressure = series.where("production", "P");   // without the warm-up
Estimate mean = Statistics::average(pressure);                     // value and error

Curve points{"pressure", Qt::blue, {}};
for (size_t i = 0; i < pressure.size(); ++i) points.points.push_back(QPointF(double(i), pressure[i]));
SeriesPlot plot("Pressure of the liquid", "sample", "P*");
plot.show({points});            // plot.pane() is the widget to put in a window
```

`readSummaryTable` reads `summary.csv`, `readFrames` the frames (positions of
every atom, how far each has moved, its neighbours, g(r) of the moment),
`readConfiguration` a `final.xyz`. A program of your own needs two lines in
`src/gui/CMakeLists.txt`:

```
add_executable(mine ${ROOT}/apps/mine.cpp)
target_link_libraries(mine PRIVATE argongui)      # argoncore is enough without plots
```

## 8. Pictures and films

```
./bin/makeplots results/production results/timestep report results/processes
```

makes the figures and tables of the report again from the result folders.

```
./bin/animate results/processes/melt/frames.bin melt.gif --title "Melting" --colour motion
```

makes a film of any run that recorded frames, or of a film saved from the
window. `--colour` is speed, neighbours, motion or plain; `--every 4` takes
every fourth frame, `--scale 1` keeps the full size, `--rate 20` plays faster.
With a folder in place of `melt.gif` it writes PNG pictures.

```
./bin/snapshot liquid picture.png                  # the atoms of a state
./bin/viewsystem liquid MD                         # the same in a viewer, moving
```

## 9. Units

Everything in the files is in Lennard-Jones units unless a column says
otherwise. What the window shows is in SI units: K, kg/m³, MPa.

| quantity | unit | value for argon |
|---|---|---|
| length | sigma | 3.405 A |
| energy | epsilon | 119.8 K x k_B = 0.996 kJ/mol |
| temperature | epsilon / k_B | 119.8 K |
| pressure | epsilon / sigma^3 | 41.9 MPa (419 bar) |
| density | 1 / sigma^3 | rho* = 1 is 1680 kg/m³ |
| time | sigma sqrt(m / epsilon) | 2.15 ps |

## 10. When something goes wrong

| what you see | what it means |
|---|---|
| `runs.cfg, line 7: unknown key 'temprature'` | a typing mistake in a configuration file; nothing was run |
| `run 'x': density must be positive` | a value that makes no sense; nothing was run |
| a run in the table says *failed* | hover over it or look at the status line: the reason is there. The other runs are not affected |
| the 3D picture stays empty or the window does not come up | `./bin/argon --no-3d` |
| "The atoms cannot be drawn here" in place of the atoms | no OpenGL could be had for pictures off screen. On Linux `animate`, `snapshot` and `--no-3d` need a display (or EGL); Qt's `offscreen` platform has no OpenGL |
| `final.xyz has 256 atoms, the run has 500` | a `startfile` must have as many atoms as the run: set `cells` to match (4: 256, 5: 500, 6: 864) |
| "The animate program is not beside this one" | the GIF could not be made; the frames were saved, and `./bin/animate` makes the GIF from them once it is built |
| `there is no column X; the columns are ...` | the name of a column was mistyped in an analysis; the message lists the right ones |
| the liquid and the solid of the handout have a negative pressure | not a fault: the handout gives the densities to two digits, and a thousandth of density is 50 bar in the liquid and 135 bar in the solid. `config/pressure.cfg` runs them at 0.8232 and 0.9898, where the model has 9 +- 3 and 4 +- 2 bar |
| a crystal where a liquid was expected | near the freezing line a run that starts from the lattice can stay solid. Look at g(r) and at the order; start from `random` or from a hotter state |
| CMake does not find Qat or SoQt | they are installed with Homebrew from the tap of the course; `-DARGON_GUI=OFF` builds the part that does not need them |

Jiaqi Gan, 2026-11-17
