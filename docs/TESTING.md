# Test report

What is tested, how to run it, and the numbers of the last run on my machine
(Apple M5, ten cores, 2026-11-17). The reasoning behind the tests is in
[INTEGRATION.md](INTEGRATION.md), section 9.

## How to run

```
ctest --test-dir build --output-on-failure      # all seven, 52 seconds
./build/test_md                                 # one of them, with its printout
QT_QPA_PLATFORM=offscreen ./build/test_gui docs/images   # the window, and its screenshots
```

A test program prints one line per group of checks and a last line such as
`test_md: 36 checks, 0 failed`. It returns 1 if anything failed.

```
1/7 system ......  Passed   0.1 sec      1825 checks
2/7 md ..........  Passed   3.2 sec        36 checks
3/7 mc ..........  Passed   1.2 sec        31 checks
4/7 post ........  Passed   1.5 sec        41 checks
5/7 framework ...  Passed   2.3 sec       373 checks
6/7 agreement ...  Passed  14.7 sec        18 checks
7/7 gui .........  Passed  18.4 sec       296 checks
```

## What each test checks

### test_system (the Model)

| group | check | result |
|---|---|---|
| size, box, velocities | N = 4 n^3, L = (N / rho)^(1/3), temperature exactly as asked, no net momentum, all atoms inside the box | exact |
| fcc start | nearest distance a/sqrt(2); 12 first and 6 second neighbours for every atom | exact |
| random start | no two atoms closer than 0.9 sigma; refused at high density | |
| periodic box | `wrap`, `minimumImage`, `separation(i,j) = -separation(j,i)`; moving an atom by whole boxes changes nothing | 1e-12 |
| cutoff | 3 sigma, or half the box if that is smaller; bad arguments throw | |
| energy and virial | against a sum over all pairs and all 27 copies of the box, at rho = 0.3, 0.8, 1.0 | 1e-9 relative |
| forces | sum of all forces zero; F = -dPhi/dr by central differences for three atoms | 1e-5 |
| virial | 2 x virial = dPhi / d ln L, from the same atoms in boxes 1e-5 larger and smaller | 1e-4 relative |
| single-atom moves | `tryMove` changes nothing; the predicted change is the real one; 5000 moves keep energy, virial and pair count right | 1e-9 relative |
| out-of-date values | energy, virial, forces refuse to answer after `setPosition` until `computeForces()` | |
| long-range corrections | tail formulas against numerical integration; a perfect fcc crystal at rho = 1 | lattice sum -8.3880, model -7.7624, corrected -8.4396 |
| changing the density | every atom keeps its place in the box; the energy is that of the new box; back again gives the old energy; the cutoff follows the box | 1e-9 relative |
| same seed | identical systems; another seed differs | exact |
| threads | the same job in 8 threads and one after the other | bit for bit |

### test_md (molecular dynamics)

| check | result |
|---|---|
| energy conserved, liquid, dt = 0.004, 5000 steps | largest change of E/N 3.1e-4, no drift |
| error falls as dt^2 | scatter 2.83e-4 at dt = 0.008, 7.64e-5 at 0.004: ratio 3.7 |
| momentum conserved | 1e-10 |
| time reversal, 100 steps there and back | atoms move 0.74 sigma and return to 3e-15 |
| temperature after warm-up, wanted 0.900 | 0.9019 at rho = 0.8, 0.9038 at rho = 1.0 |
| thermostat: one call moves T a quarter of the way; called every 5 steps it holds T = 1.600 | 1.6004 |
| the sample holds what the System says | exact |
| a heat bath (Andersen): mean and variance of the kinetic energy against 3/2 N T and 3/2 N T^2 | 0.995 and 1.07 |
| a new temperature is the bath's: nothing rescaled at the call, the atoms follow; same seed, same run | 1.8 held to 0.08 |

### test_mc (Monte Carlo)

| check | result |
|---|---|
| acceptance between 30 and 70 %, step fixed in production | 49.8 % with delta = 0.099 (rho = 0.8), 53.6 % with 0.066 (rho = 1.0) |
| running energy equals a full recalculation | 1e-9 relative |
| the step size stops at half the box in a gas | yes, and more than 70 % accepted |
| dilute gas, T* = 1.5, rho* = 0.004: energy from the second virial coefficient | -0.02758 found, -0.02770 expected |
| same seed, same chain | exact |
| the temperature raised from 0.9 to 3.0 in mid-run | step size adapts from 0.098 to 0.135, 50.5 % accepted |

### test_post (post-processing)

| check | result |
|---|---|
| fcc crystal: neighbours inside the first three shells | 12, 18, 42 |
| 300 random dilute configurations: g = 1 beyond 1.5 sigma | mean 1.0045; worst bin 2.5 standard deviations away |
| liquid: energy from g(r) against the direct sum, same configurations | -5.61992 against -5.61998 |
| liquid: pressure from g(r) against the virial | 0.50728 against 0.50702 |
| bond order Q6 / Q6(fcc): perfect lattice, warm solid, liquid, gas | 1.0000, 0.89, 0.08, 0.01 |
| neighbours within the cutoff: solid, liquid, gas | 112, 92, 0.3 |
| mean, variance, block error on eight numbers | exact |
| series with memory 0.9: C(1), C(10), tau | tau = 9.37, expected 9.50 |

### test_framework (integration)

| group | check |
|---|---|
| configuration files | values, defaults, comments; a set written and read back is unchanged |
| mistakes in files | ten kinds of mistake, each with the exact message and line number |
| state points | the three presets against Table 2 of the handout; T* = T / 119.8 K |
| factory | knows MD and MC; an unknown method throws; a new method is one `add` |
| a run | 30 warm-up and 70 production calls in that order; samples at steps 0, 10, ..., 100; an extra observer at 0, 7, ..., 98; g(r) only in production; snapshot of the last step |
| pause, resume, stop | the step counter and the clock stand still while paused; data can be read; stop works running, paused and before the start; a run destroyed while going does not hang |
| failure | a simulation or an observer that throws: state FAILED, message kept, earlier samples kept, the run next to it unharmed |
| the queue | five runs through two threads: never more than two at once, first come first started; `stopAll` empties the queue; a going run can be removed |
| determinism | six runs side by side give bit for bit the samples of one run alone, for MD and for MC; another seed differs |
| reading while running | 5152 reads of samples, snapshot, g(r) and summary from the main thread while four runs go |
| a process | the keys in a file, written and read back; the five presets; the simulation is asked for the temperature of the moment every five steps, in production only, in a straight line; a method that cannot change its temperature fails with a clear message; real MD heated and squeezed at once arrives at T = 1.38 (asked 1.40) and rho = 0.8000 |
| frames | 11 frames for 10 asked, at the right steps, each with positions, speeds, travel, neighbours and g(r); written to a file and read back unchanged; a file that is not a film is refused; the same film as text in the XYZ format, 110 lines a frame; a run that records nothing still gives a frame of the present |
| an endless run | does not stop; keeps no history; steered hotter and thinner it arrives; the box changes a little at a time; only an endless run can be steered |
| a paced run | 500 steps a second asked: 205 steps in 0.4 s |
| the phase diagram | the two fluids meet at the critical point; the table of NIST; no jump where the scaling law takes over; liquid and freezing line meet at the triple point; the lines are in order; eight points in the right region; the liquid and the solid of the handout lie on their lines |
| constant temperature and pressure, start from a file | the four keys in a file, written and read back; a liquid at rho* = 0.80, T* = 1.0 told to hold P* = 2.0 settles at P* = 2.00, rho* = 0.856, T* = 1.01, and adds nothing to g(r); an endless run switched to constant pressure and back; a run started from the `final.xyz` of another has its positions and velocities to 1e-6 and its energy, and is a liquid from the first step; into a denser box the arrangement is kept; the wrong number of atoms and a missing file are refused |
| summaries and files | sane averages for MD and MC; the files have the right number of lines |
| what is left behind, read back | a set of two runs written with `writeResults`: all nine files are there; `series.dat` read by the names of its columns gives the samples of the run, and its production part the mean of the summary; `rdf.dat` and `autocorrelation.dat` likewise; every number of `summary.csv` is that of the summary, also in kelvin and kJ/mol; `final.xyz` gives back positions and velocities to 1e-7; a column or a run that is not there is named in the message; ten kinds of broken file are refused with the line |

### test_agreement (the whole chain)

Liquid at T* = 1.0, rho* = 0.8, 108 atoms, MC at the temperature that MD
really had:

```
          T          U/N               P                 C_V/N       U/N g(r)   P g(r)
  MD  0.9994   -4.0468 +- 0.0001   0.9505 +- 0.0041   2.38 +- 0.01   -4.0432   0.9579
  MC  0.9994   -4.0493 +- 0.0015   0.9346 +- 0.0082   2.39 +- 0.01   -4.0455   0.9392
  difference MD - MC:  U/N +0.0025 (error 0.0019)   P +0.0159 (error 0.0094)
  largest difference between the two g(r): 0.012 (peak height 2.72)
```

The errors of the differences include the uncertainty of the MD temperature,
which moves U by C_V dT and P by (dP/dT) dT.

Gas at T* = 0.835, rho* = 0.0029, against the virial expansion with
B2 = -6.477:

```
  P = 0.002376 expected, 0.002376 +- 0.000001 found (ideal gas 0.002421)
  <Phi>/N = -0.02826 expected, -0.02816 +- 0.00010 found
```

### test_gui (the window, without a screen)

The plots: a Qat `PlotView` sits in its pane, laid out larger and shown
smaller; the axes can be set, and a place in the pane goes to a value on the
axes and back to 1e-9; round numbers along the axes; each of our plotables
puts the items into the view that it should (a line, a fading line in pieces,
a beacon of three discs, a region, a word) and none when it has nothing to
show; a click inside the plot is reported with its value, a click in the
margin is not, a drag is; a chart follows its data unless its axes are fixed;
the phase diagram has its seven regions and three states, reports a pick,
keeps a drag inside its limits, and draws tracks and target.

The stage: a made-up film of 120 frames, each put on the stage with all four
plots drawn again and painted.

```
a frame on the stage, four Qat plots drawn again: 5.3 ms
```

Thirty frames a second leave 33 ms.

The GIF writer: five pictures of few colours written, read back by Qt's own
reader and compared pixel by pixel (identical), with the pause between them
and the rest at the end; a smoothly shaded picture of 16384 colours comes
back within 5 of 255 on average; another size, an empty picture, a picture
after the end and a folder that does not exist are refused.

The dialog: presets for each state point and method; a configuration put in
comes out unchanged, also a process; OK refused while a value is wrong.

The live view: it starts by itself as a liquid of 256 atoms and its film
grows; steered to another density and temperature it arrives; paused, the
film stands still; a process starts afresh on the lattice, sets off along its
path and shows a crystal; a click takes over from the process. The film is
saved; a file that does not exist is not opened and changes nothing; the
saved film is opened, the simulation waits and is not steered meanwhile; Play
runs it forwards; "Now" goes back to the simulation, which makes a film of
its own again. Saved as a GIF, the frames are put beside it, the `animate`
program is started, and what it leaves is a GIF of 768 x 456 with several
pictures.

The bench: Start with an empty list says what to do; five runs added; a run
with an unknown method and a missing file refused with a message in the
status bar; three at once with two queued; pause; all finished; every tab
drawn with every run selected; the table shows states and averages; results
saved; a process run with 61 frames played back on the stage; runs removed; a
run stopped; the window closed with everything in it.

The introduction: five steps; a step that waits for nothing does not move
when the page is used, the step about the diagram moves on when a state is
selected, the step about scenarios when one is started; the last NEXT ends
it, SKIP ends it at once, and afterwards nothing listens any more. At none of
the five steps does the card lie over the 3D view or outside the page.

The choices of the live view: a pressure of 120 MPa held, the box shrinks
past 0.84 and a click then sets the temperature only; released, the run stays
where the box had come to. Monte Carlo alongside: a second run, of the same
size, appears on the stage and goes where the first is sent. 500 atoms; a
start from the `final.xyz` of that run gives 500 atoms at its density, a
fluid from the first moment; a file that is not there changes nothing. The
process at constant pressure sets the box free by itself, the others fix it
again. The path on the diagram is wiped and grows again while the film is
kept. What the atoms are said to look like, for neighbour counts as they
come out of runs: dilute gas, dense gas, dense and disordered, clusters and voids, crystalline.

Stop, then remove: on each of the five tabs, three runs (one of them a
process) are started, stopped while they go, and taken off the list one by
one, the middle one first.

Not covered: the two Open Inventor viewers, which need a screen. In the test
the stage draws the atoms off screen instead, with the same scene and the
same colours; the pictures in `docs/images/` are that test.

## The phase diagram, checked

The lines of the diagram are from the literature (INTEGRATION.md,
`PhaseDiagram.h`). Two phases that coexist have the same pressure, so each
line can be tested with two ordinary runs: one phase at each of the two
densities the diagram gives, 500 atoms, Monte Carlo. The liquids on the
freezing line were started from a melt (`startfile`), because from the
lattice they would have stayed crystals.

| T* | the two phases at | P* of the first | P* of the second | literature |
|---|---|---|---|---|
| 0.80 | gas 0.00610, liquid 0.79981 | 0.004647(1) | -0.002(6) | |
| 1.00 | gas 0.02956, liquid 0.70094 | 0.02500(1) | 0.022(4) | |
| 0.75 | liquid 0.8680, crystal 0.9724 | 0.778(10) | 0.755(6) | 0.77 |
| 1.00 | liquid 0.9239, crystal 1.0107 | 4.059(13) | 4.070(9) | 4.15 |
| 2.00 | liquid 1.0691, crystal 1.1379 | 21.22(3) | 21.15(2) | 21.30 |

The last column is the coexistence pressure of Agrawal and Kofke. Every pair
agrees within two or three of its errors, and the solid-liquid pairs with the
literature to two percent. In all six dense runs the order parameter says
what the phase should be (0.07 in the liquids, 0.73 to 0.82 in the crystals).

Further, a liquid at T* = 0.751 left at 10 bar settles at rho* = 0.8214; the
table has 0.8216 on the liquid line. The critical point is the estimate of
NIST for the same model, T* = 1.291, rho* = 0.317.

What this does not show: equal pressure is necessary for coexistence, not
sufficient (the chemical potentials were not compared), the top of the dome
above T* = 1.20 is a scaling law and not data, and the solid-gas line is an
interpolation through three points. And what the atoms look like was compared
with the diagram at 66 states (six temperatures, eleven densities): they
agree wherever a run from the lattice can reach equilibrium, and differ where
it cannot, a crystal that has not melted at rho* = 0.9, T* = 1.0, for example.

## Sanitizers

```
cmake -S . -B build-tsan -DARGON_GUI=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-fsanitize=thread -g" -DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$PWD/build-tsan/bin
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -g" -DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$PWD/build-asan/bin
```

The last option keeps these builds from putting their slow programs into
`bin/`.

| build | programs | result |
|---|---|---|
| thread sanitizer | `test_framework`, `test_system` | no reports |
| address and undefined behaviour | `test_system`, `test_md`, `test_mc`, `test_post`, `test_framework`, `argondata` on two result folders | no reports |
| address and undefined behaviour, with the window | `test_gui` (the Qat plots, the GIF writer, the live view, the bench), `analyse`, `animate` | no reports |

## Against the reference data of NIST

NIST publishes Monte Carlo results for the Lennard-Jones fluid with 500
atoms, cutoff 3 sigma and the standard long-range corrections
(https://www.nist.gov/mml/csd/chemical-informatics-research-group/lennard-jones-fluid-properties).
`config/benchmark.cfg` runs the same states with the same size and cutoff.
U* is the potential energy per atom. Numbers in brackets are the error in the
last digits.

| T* | rho* | U* here | U* NIST | P* here | P* NIST |
|---|---|---|---|---|---|
| 0.85 | 0.003 | -0.03084(4) | -0.03102(6) | 0.002497 | 0.002497 |
| 0.85 | 0.776 | -5.5122(7) | -5.5121(5) | 0.000(4) | 0.007(2) |
| 0.85 | 0.82 | -5.7949(9) | -5.7947(6) | 0.549(5) | 0.554(4) |
| 0.85 | 0.86 | -6.030(1) | -6.031(2) | 1.265(7) | 1.266(14) |
| 0.90 | 0.82 | -5.746(1) | -5.7456(8) | 0.815(6) | 0.824(3) |
| 0.85 | 0.82, MD at T* = 0.8488 | -5.7944(3) | | 0.546(2) | |

Two remarks.

The gas differs by 0.6 %, more than its error. That is the shift of the
potential: NIST simulates the cut potential, this code the cut and shifted
one, in which a pair inside the cutoff is less likely by exp(u_c / T) = 0.9936.
In a gas the energy is proportional to the number of such pairs. In the dense
fluid the structure is set by packing and the effect disappears.

The sixth state of NIST, T* = 0.85 and rho* = 0.90, is not reproduced, and it
is in the configuration file to show why:

| T* | rho* | U* here | U* NIST | P* here | P* NIST |
|---|---|---|---|---|---|
| 0.85 | 0.90 | -6.633(2) | -6.239(5) | 0.04(1) | 2.23(3) |

At this density the liquid is on the point of freezing. The run starts from
the fcc lattice and never melts: it stays a stretched crystal, with a lower
energy and almost no pressure. Its g(r) keeps peaks of the crystal that the
liquid does not have, at 2.6 and 3.55 sigma. The NIST value is for the
liquid. The three states of the handout are far enough from
this situation (the liquid melts within the first thousand steps, as the time
series show), but it is the reason to look at g(r) before believing a new
state point.

## Runs behind the report

| configuration | atoms | cutoff | wall time | results |
|---|---|---|---|---|
| `config/production.cfg` | 864 | 4 | 13.4 min | `results/production/` |
| `config/hackathon.cfg` | 256 | 3 | 39 s | `results/hackathon/` |
| `config/timestep.cfg` | 256 | 3 | 2.8 min | `results/timestep/` |
| `config/benchmark.cfg` | 500 | 3 | 1.7 min | `results/benchmark/` |
| `config/density.cfg` | 256 | 3 | 22 s | `results/density/` |
| `config/pressure.cfg` | 256 | 3 | 25 s | `results/pressure/` |
| `config/processes.cfg` | 256 and 500 | 3 | 50 s | `results/processes/` |

Each folder has the `runs.cfg` that was used, so every number can be
reproduced with `./bin/argonbatch results/<set>/runs.cfg`, and
`./bin/argondata results/<set>` prints its table. The films in `docs/films/`
are `./bin/animate results/processes/<name>/frames.bin <name>.gif --every 4`
with a title and a colouring.

Jiaqi Gan, 2026-11-17
