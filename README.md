# Argon across its phases

The thermodynamics of argon as a gas, a liquid and a solid, from a
Lennard-Jones model, computed two ways: molecular dynamics (MD) and Markov
chain Monte Carlo (MC). Both use the same model of the atoms, both are
measured by the same post-processing, and a framework runs any number of them
in threads behind a window or from the command line.

All of it is C++: the simulation, the window, the analysis, the films. Every
plot is made with Qat, the plotting library of the course, and the atoms are
drawn with Coin and SoQt (Open Inventor).

It was written for the Computational Physics course at the University of
Pittsburgh (textbook: Boudreau and Swanson, *Applied Computational Physics*)
and uses the tools of that course and nothing else.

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

| folder | part | what is in it |
|---|---|---|
| `src/model/` | model | `System`: atoms in a periodic box, energy, forces, virial |
| `src/md/` | molecular dynamics | `MolecularDynamics`: velocity Verlet, temperature selection |
| `src/mc/` | Monte Carlo | `MonteCarlo`: Metropolis, one atom at a time |
| `src/post/` | post-processing | `RadialDistribution` (g(r) and what follows from it), `Statistics`, `Structure` (order, neighbours) |
| `src/vis/` | visualization | `MoleculeScene`, `AtomColours`, `MoleculeViewer` (Open Inventor), `OffscreenRenderer` |
| `src/framework/` | framework | `Simulation`, `Observer`, `Run`, `RunManager`, `RunConfig`, `Results`, `Data` (reads the results back), `Frame`, `PhaseDiagram` |
| `src/gui/` | window | the main window: the live view (`Explorer`, `StagePanel`) and the bench; the configuration dialog; the plots (`PlotPane`, `Plotables`, `SeriesPlot`, all on Qat); `GifWriter` |
| `apps/` | programs | `argon`, `argonbatch`, `argondata`, `analyse`, `makeplots`, `animate`, `viewsystem`, `snapshot` |
| `tests/` | tests | seven test programs |
| `config/` | runs | configuration files for the runs |
| `results/` | results | what the runs produced |
| `report/` | report | the report in LaTeX, its figures and tables |
| `docs/` | documents | [GUIDE.md](docs/GUIDE.md): how to use the programs. [DESIGN.md](docs/DESIGN.md): how the parts fit together. [INTEGRATION.md](docs/INTEGRATION.md): the framework and the window. [TESTING.md](docs/TESTING.md): the tests and their numbers |

## How each part works

The parts below are the folders of the table above, in the order in which they
build on one another. The pseudocode follows the real functions closely and
carries their names, so that the source is easy to find.

### The model: `src/model`

N atoms in a cubic box. Two atoms attract at a distance and repel when they
touch: the Lennard-Jones potential, cut at `cutoff` and shifted to zero there.
The box has no walls. It is surrounded by copies of itself, and a distance is
always taken to the nearest copy, which is the line with `round`. `System`
holds positions and velocities and works out forces, energy and virial.

```text
System(cells, density, T, seed):
    N = 4 * cells^3
    L = (N / density)^(1/3)
    cutoff = min(cutoff, L / 2)     # so a pair is met once only
    u_cut  = u(cutoff)

    a = L / cells                   # a face-centred cubic lattice
    for every cell (ix, iy, iz) and each of its 4 sites s:
        r = a * ((ix, iy, iz) + s + 1/4)
        # s = (0,0,0), (1/2,1/2,0), (1/2,0,1/2), (0,1/2,1/2)

    v = Gaussian random numbers of width sqrt(T)
    v -= mean(v)                    # the box as a whole at rest
    v *= sqrt(T / temperature())    # exactly the wanted T
    computeForces()
```

```text
computeForces():
    set every force to zero
    energy = 0;  rF = 0;  pairs = 0
    for i in atoms:
        for j in atoms after i:           # every pair once
            d  = r[i] - r[j]
            d  = d - L * round(d / L)     # the nearest copy of j
            r2 = d . d
            if r2 < cutoff^2:
                u = 4 (r2^-6 - r2^-3)     # the curve above
                w = 24 (2 r2^-6 - r2^-3)  # r . F of this pair
                energy += u - u_cut       # zero at the cutoff
                rF     += w
                pairs  += 1
                f[i]   += (w / r2) * d    # equal and opposite
                f[j]   -= (w / r2) * d
    virial = -rF / 2
    # energy and forces now belong to the present positions
```

Molecular dynamics uses `computeForces`. Monte Carlo moves one atom at a time
and only needs what that move would change:

```text
# every distance is to the nearest copy, as on the left
tryMove(i, target):                # changes nothing
    target = target folded into the box
    dE = 0
    for every other atom j:
        if |r[i] - r[j]| < cutoff:    dE -= u(distance) - u_cut
        if |target - r[j]| < cutoff:  dE += u(distance) - u_cut
    return Move { i, target, dE }  # the virial likewise

accept(move):
    r[move.i] = move.target
    energy   += move.dE            # N terms, not N^2 / 2
    # the forces are out of date from here on

# added when a number is quoted
energyCorrection():
    return pairs * u_cut           # the shift undone
         + (8/3) pi N rho (rc^-9 / 3 - rc^-3)  # beyond the cutoff
```

### Molecular dynamics: `src/md`

Newton's equations for all atoms, carried forward by velocity Verlet: half a
kick, a drift, new forces, the other half of the kick. The rule can be run
backwards, which is why the total energy does not drift.

```text
step():
    for every atom:
        v += (dt / 2) * f   # half a kick with the old force
        r += dt * v         # drift; r is folded into the box
    system.computeForces()  # the one expensive line
    for every atom:
        v += (dt / 2) * f   # half a kick with the new force
    time += dt
```

While warming up, the velocities are rescaled towards the wanted temperature
after 200, 400, 800, ... steps. A plain rescaling falls short, because part of
the energy it adds ends up as potential energy, so the factor is enlarged by
that share. In production nothing is rescaled, and a constant total energy is
the check.

```text
advance(phase):
    step()
    if phase is PRODUCTION: return     # hands off the atoms now

    count += 1                         # warming up
    if count > wait / 4:               # skip the settling first
        sumK += K;  sumK2 += K^2;  used += 1
    if count < wait: return

    f      = 3N - 3                    # ways the atoms can move
    T_mean = 2 <K> / f
    x      = (f / 2) * var(K) / <K>^2  # equals 1 - (3N/2) / C_V
    keep x between 0 and 1/2
    factor = 1 + (T_wanted / T_mean - 1) / (1 - x)
    system.rescale(T_now * factor)
    wait = 2 * wait;  count = 0        # 200, 400, 800, ... steps
```

### Monte Carlo: `src/mc`

Metropolis sampling. One atom is moved by a random amount. The move is kept
if the energy falls, and with probability exp(-dE / T) if it rises. A sweep is
one try per atom. The step size is tuned to an acceptance of one half while
warming up and is fixed afterwards, because a step that keeps changing breaks
detailed balance.

```text
move():
    i     = an atom picked at random
    shift = three random numbers between -1 and 1
    trial = system.tryMove(i, r[i] + delta * shift)
    if trial.dE > 0 and random() >= exp(-trial.dE / T):
        return false  # uphill, and the dice said no
    system.accept(trial)
    return true
```

```text
advance(phase):                 # a sweep: one try per atom
    accepted = 0
    repeat N times:
        if move(): accepted += 1
    acceptance = accepted / N
    sweeps += 1

    if sweeps is a multiple of 100:
        system.computeForces()  # fresh sums against rounding

    if phase is WARMUP:         # tuned here, frozen in production
        delta *= 1.02 if acceptance > 1/2 else 0.98
        keep delta between 0.001 and L / 2
```

### Post-processing: `src/post`

A measurement is an observer: an object that is shown the atoms every so many
steps, whichever method moved them. g(r) is a histogram of pair distances
divided by what an even spread would give.

```text
add(system):  # called every so many steps
    for every pair (i, j), each once:
        d = distance to the nearest copy
        if d < rMax:
            counts[floor(d / width)] += 1
    configurations += 1

g(bin):
    inner = bin * width;  outer = inner + width
    shell = (4/3) pi (outer^3 - inner^3)
    pairs = counts[bin] / configurations
    return 2 V / (N (N - 1)) * pairs / shell  # 1: an even spread
```

Neighbouring samples of a run are not independent, so the error of an average
uses the correlation time of the series:

```text
correlationTime(x):
    tau = 1/2
    for lag k = 1, 2, 3, ...:
        tau += correlation of x with itself k samples later
        if k >= 10 * tau: stop  # a window ten memories long
    return tau

average(x):
    value = mean(x)
    error = sqrt(2 * tau * variance(x) / count)
    # as if only count / (2 tau) of the samples were independent
```

### Visualization: `src/vis`

The picture is an Open Inventor scene: for every atom a material, a
translation and one shared sphere. Showing a frame changes those numbers and
nothing else; the viewer draws again by itself. A frame is a copy, because
Open Inventor may only be touched from the thread that draws.

```text
rebuild(n):                # an Open Inventor scene graph
    for each of the n atoms:
        atom = a group that holds
            a material     # its colour
            a translation  # its place
            the sphere     # one shape, shared by all atoms
        add atom to the scene
    keep the materials and the translations at hand
```

```text
# thread of the run, between two steps
frame = a copy of positions, velocities and box length

# thread of the window, on a timer, every 33 ms
showFrame(frame, colouring):
    for every atom i:
        translation[i] = frame.position[i] - L / 2
        material[i]    = colour(frame, i, colouring)
    on the first frame: point the camera at the box

colour by speed:
    value = (v . v / 3) / 2.7  # 0 slow ... 1 fast
    return the ramp from deep blue to white, read at value
```

### The framework: `src/framework`, `src/gui`, `apps`

Every simulation implements `Simulation` and every measurement implements
`Observer` (`src/framework/Simulation.h`). The rest is written against these
two and never knows which method it runs:

```cpp
class Simulation {
public:
    enum class Phase { WARMUP, PRODUCTION };
    virtual std::string method() const = 0;      // "MD", "MC"
    virtual void advance(Phase phase) = 0;       // one time step or one sweep
    virtual Sample sample() const = 0;           // the numbers of this moment
    virtual const System& system() const = 0;
};

class Observer {
public:
    virtual void observe(const System& system, const Sample& sample) = 0;
};
```

A `Run` is one configured simulation in a thread of its own. It owns its
atoms, its simulation and its observers. Other threads get atomic numbers, or
copies made under the one mutex of the run.

```text
work():
    measure(0)
    for step = 1 ... warmup + production:
        if pause is asked: sleep until resume or stop
        if stop is asked:  state = STOPPED;  return

        phase = WARMUP if step <= warmup else PRODUCTION
        simulation.advance(phase)  # MD or MC: the run cannot tell
        if step is due: measure(step)
    state = FINISHED
on any exception: keep its message;  state = FAILED

measure(step):
    sample = simulation.sample()   # worked out before the lock
    lock the mutex of this run     # held for microseconds
        store the sample
        copy positions and velocities into the snapshot
        show the system to g(r) and the other observers
    unlock
```

`RunManager` is the queue. The window asks it ten times a second; the runs
never call the window. `argonbatch` is the same loop without a window.

```text
# starts runs while cores are free
update():
    going = number of runs with a live thread
    for every run in the list:
        if going >= maxThreads: stop
        if the run is queued:
            run.start()
            going += 1

# the window, ten times a second
tick():
    manager.update()
    for every run:
        read its state and step        # atomic numbers, no lock
        take the samples that are new  # a copy, under the lock
    redraw the table and the plots
```

A run is described by a section of a configuration file. A key the program
does not know is an error.

```text
[liquid-md]
method       = MD
temperature  = 0.751  # 90 K
density      = 0.82
cells        = 6      # 4 * 6^3 = 864 atoms
cutoff       = 4
timestep     = 0.004
warmup       = 20000
production   = 200000
sample       = 10     # a sample every 10 steps
rdf          = 100    # a configuration for g(r) every 100
```

### Tests: `tests`

A test is an ordinary program full of checks that returns non-zero when one
fails. Every part is first tested alone against something known, and only
then against the others.

```text
section("forces")
h = 0.00001
for atoms 0, 31 and 77, and for x, y and z:
    move the atom by +h;  up   = potential energy
    move the atom by -h;  down = potential energy
    put the atom back
    CHECK_CLOSE(force, -(up - down) / (2 h), 1e-5 * largest force)

return report("test_system")  # non-zero when a check failed
```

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

Seven programs, 2620 checks, about a minute. No change is finished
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
