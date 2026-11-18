# Argon across its phases

Hackathon 2026: the thermodynamics of argon as a gas, a liquid and a solid,
from a Lennard-Jones model, computed two ways: molecular dynamics (MD) and
Markov chain Monte Carlo (MC). Both use the same model of the atoms, both are
measured by the same post-processing, and a framework runs any number of them
in threads behind a window or from the command line.

All of it is C++: the simulation, the window, the analysis, the films. Every
plot is made with Qat, the plotting library of the course, and the atoms are
drawn with Coin and SoQt (Open Inventor).

This is my work for the hackathon of the Computational Physics course at the
University of Pittsburgh (textbook: Boudreau and Swanson, *Applied
Computational Physics*). My part in the team is integration: the framework,
the window and the tests. The other parts are here too, so that the whole
thing runs from one end to the other.

The crystal heated until it melts (`docs/films/` has four more processes):

![melting](docs/films/melt.gif)

<img src="report/figures/snapshot_gas.png" width="240" alt="gas"> <img src="report/figures/snapshot_liquid.png" width="240" alt="liquid"> <img src="report/figures/snapshot_solid.png" width="240" alt="solid">

## The window

`./bin/argon` opens on a simulation that never stops. A click on the phase
diagram takes the atoms to that density and temperature, and the readings
below follow in SI units.

![the live view while the solid melts](docs/images/explore_melting.png)

- **Processes.** Melt, freeze, condense, evaporate, compress, and heating at
  a fixed pressure. Each is kept as a film that can be played back and saved
  as an animated GIF.
- **Probe.** A double click on an atom follows it: position, speed,
  displacement, coordination, the force on it and its potential energy.
- **Scale bar.** The length it stands for is printed beside the atoms and
  stays right when the view is turned or zoomed.
- **Plots.** Energy, pressure and order against temperature, and g(r), come
  up with PLOTS; the less common controls are under ADVANCED (hold a
  pressure, Monte Carlo alongside, number of atoms, colouring, recording).
- **A short tour** on first opening says what is where; F1 brings it back.

The second page, "Experiments", is the bench: runs are configured, queued,
run in parallel threads and measured, with their time series, g(r),
autocorrelation and results shown as they come.

![the bench with runs in progress](docs/images/gui_running.png)

## Layout

| folder | job | what is in it |
|---|---|---|
| `src/model/` | the Model | `System`: atoms in a periodic box, energy, forces, virial |
| `src/md/` | molecular dynamics | `MolecularDynamics`: velocity Verlet, temperature selection |
| `src/mc/` | Monte Carlo | `MonteCarlo`: Metropolis, one atom at a time |
| `src/post/` | post-processing | `RadialDistribution` (g(r) and what follows from it), `Statistics`, `Structure` (order, neighbours) |
| `src/vis/` | visualization | `MoleculeScene`, `AtomColours`, `MoleculeViewer` (Open Inventor), `OffscreenRenderer` |
| `src/framework/` | integration | `Simulation`, `Observer`, `Run`, `RunManager`, `RunConfig`, `Results`, `Data` (reads the results back), `Frame`, `PhaseDiagram` |
| `src/gui/` | integration | the main window: the live view (`Explorer`, `StagePanel`) and the bench; the configuration dialog; the plots (`PlotPane`, `Plotables`, `SeriesPlot`, all on Qat); `GifWriter` |
| `apps/` | integration, visualization, analyst | `argon`, `argonbatch`, `argondata`, `analyse`, `makeplots`, `animate`, `viewsystem`, `snapshot` |
| `tests/` | integration | seven test programs |
| `config/` | analyst | configuration files for the runs |
| `results/` | analyst | what the runs produced |
| `report/` | analyst | the report in LaTeX, its figures and tables |
| `docs/` | | [GUIDE.md](docs/GUIDE.md): how to use the programs. [WORKPLAN.md](docs/WORKPLAN.md): who does what. [INTEGRATION.md](docs/INTEGRATION.md): the framework and the window. [TESTING.md](docs/TESTING.md): the tests and their numbers |

## Build

Needs a C++20 compiler, CMake 3.28 or later and Eigen. The programs with a
window or a plot also need Qt 6, Qat, Coin with SoQt, and GSL: the setup of
the course. I built it on macOS (Apple silicon) with Homebrew, with Qt 6.11,
Qat 6.1.4, Coin 4.0.10, SoQt 1.6.4, Eigen 5.0 and GSL 2.8. It has not been
built on Linux yet.

```
cmake -S . -B build
cmake --build build -j
```

The programs are put in `bin/`. `cmake -S . -B build -DARGON_GUI=OFF` builds
only the simulation code, the batch program, `argondata` and their tests,
with no Qt at all.

## Run

```
./bin/argon                                      # the window: atoms moving, steered on the phase diagram
./bin/argon --hackathon                          # the window, with the six runs of the handout
./bin/argonbatch config/hackathon.cfg results/mine   # no window; results into a folder
./bin/argondata results/mine                     # what is in that folder
./bin/analyse results/production results/processes   # an example of analysis, four plots
./bin/viewsystem liquid MD                       # the atoms of one run in a 3D viewer
```

In the window, the page "Explore" is a simulation that never stops. Click on
the phase diagram and the atoms are taken to that density and temperature;
"Watch a process" melts the solid, freezes the melt, condenses or evaporates
a fluid, or compresses a gas into a liquid. What happens is kept as a film
that can be played back, saved as an animated GIF and opened again. The page
"Experiments" is where runs are configured, queued and measured.

The live view can hold a pressure instead of a density (the box then follows,
and the solid melts near where argon does), run Monte Carlo beside the
molecular dynamics and show the two agreeing, and start from the atoms an
earlier run has left.

[docs/GUIDE.md](docs/GUIDE.md) goes through all of it step by step.

## The data

A set of runs leaves a folder of text files: `summary.csv` with one row per
run, and for every run `series.dat` (every sample), `rdf.dat`,
`autocorrelation.dat`, `final.xyz` (the last atoms) and, for a process,
`frames.bin`. The first line of each names its columns. They open in any
spreadsheet; `argondata` describes them and turns the frames into text; and
in C++ `src/framework/Data.h` reads them back:

```cpp
Table series = readTable("results/production/liquid-md/series.dat");
std::vector<double> pressure = series.where("production", "P");
```

The repository keeps the short files of every run (`summary.csv`,
`summary.txt`, `runs.cfg`, `rdf.dat`, `autocorrelation.dat`, `final.xyz`) and
leaves out `series.dat` and `frames.bin`, which come to 250 MB. The commands
below make them again; the production set takes the longest.

To make the figures and tables of the report, and a film, again:

```
./bin/argonbatch config/production.cfg results/production
./bin/argonbatch config/timestep.cfg results/timestep
./bin/argonbatch config/processes.cfg results/processes
./bin/makeplots results/production results/timestep report results/processes
./bin/animate results/processes/melt/frames.bin docs/films/melt.gif --title "Melting" --colour motion --every 4
```

## Test

```
ctest --test-dir build --output-on-failure
```

Seven programs, 2620 checks, about a minute. Nothing should be merged
while one fails.

## Results

864 atoms, cutoff 4 sigma, Lennard-Jones units (T* = T / 119.8 K, energies
in epsilon per atom, pressure in epsilon / sigma^3 = 419 bar).

| state | method | T* | U/N | P* | C_V / N k |
|---|---|---|---|---|---|
| gas, 100 K | MD | 0.8353(2) | 1.2223 | 0.002371 | 1.525(1) |
| | MC | 0.8350 | 1.22204(3) | 0.002371 | 1.5279(2) |
| liquid, 90 K | MD | 0.7512(1) | -4.7691 | -0.0069(15) | 2.54(2) |
| | MC | 0.7510 | -4.7699(7) | -0.0115(42) | 2.54(2) |
| solid, 70 K | MD | 0.5840(1) | -6.6161 | -0.2945(6) | 2.72(2) |
| | MC | 0.5840 | -6.6168(4) | -0.2979(24) | 2.75(1) |

The two methods agree within their errors in all three states, and so do the
energy and pressure worked out from g(r). In ordinary units the gas is at
0.993 bar and the heat capacity of the liquid is 21.1 J/mol K, where the
measured values for argon are 1 bar and 21.1 J/mol K. The report says where
the model does less well and why.

Taken across the phase boundaries, the crystal at rho* = 0.98 melts at
T* = 1.62 with a jump of 0.58 epsilon per atom, the melt cooled along the
same path freezes at 0.72, and a gas compressed at T* = 1.0 follows a van der
Waals loop that comes back to the coexistence pressure at the liquid density
of the NIST tables.

![the phase diagram with the processes](report/figures/phase_diagram.png)

## Units

| quantity | unit | value for argon |
|---|---|---|
| length | sigma | 3.405 A |
| energy | epsilon | 119.8 K x k_B = 0.996 kJ/mol |
| temperature | epsilon / k_B | 119.8 K |
| pressure | epsilon / sigma^3 | 41.9 MPa |
| density | 1 / sigma^3 | rho* = 1 is 1680 kg/m³ |
| time | sigma sqrt(m / epsilon) | 2.15 ps |

## Fonts and licences

The window uses Geist Pixel and Instrument Sans, both under the SIL Open Font
License; the files and their licences are in `fonts/`. Without them it falls
back to the monospaced font of the system.

Jiaqi Gan, 2026-11-18
