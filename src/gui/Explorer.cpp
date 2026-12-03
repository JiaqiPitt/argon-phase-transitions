#include "Explorer.h"
#include "Intro.h"
#include "MoleculeViewer.h"
#include "PhaseDiagram.h"
#include "PhaseDiagramWidget.h"
#include "SimulationFactory.h"
#include "Theme.h"
#include "Units.h"
#include "Data.h"
#include "Results.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <exception>

namespace {

const int FILM_LENGTH = 1500;          // frames kept, ten a second
const unsigned long HOLD = 6000;       // steps a process waits at its start before it sets off

QString captionOf(const std::string& process) {
    if (process == "melt") return "Isochoric heating: solid to fluid";
    if (process == "freeze") return "Isochoric cooling: fluid to solid";
    if (process == "condense") return "Isochoric cooling into liquid-vapour coexistence";
    if (process == "evaporate") return "Isochoric heating out of liquid-vapour coexistence";
    if (process == "compress") return "Isothermal compression: vapour to liquid";
    if (process == "isobar") return "Isobaric heating at 1 MPa: melting";
    return QString::fromStdString(process);
}

// the caption of a state picked by hand: its phase and temperature
QString captionAt(double density, double temperature) {
    using PhaseDiagram::Phase;
    QString what;
    switch (PhaseDiagram::phaseAt(density, temperature)) {
    case Phase::GAS: what = "Argon gas"; break;
    case Phase::LIQUID: what = "Liquid argon"; break;
    case Phase::FLUID: what = "Supercritical argon"; break;
    case Phase::SOLID: what = "Solid argon"; break;
    case Phase::GAS_LIQUID: what = "Argon liquid and gas"; break;
    case Phase::LIQUID_SOLID: what = "Argon solid and liquid"; break;
    case Phase::GAS_SOLID: what = "Argon solid and gas"; break;
    }
    return QString("%1 at %2 K").arg(what).arg(Units::kelvin(temperature), 0, 'f', 0);
}

}   // namespace

Explorer::Explorer(QWidget* parent) : QWidget(parent) {

    _stage = new StagePanel;
    _stage->diagram()->setInteractive(true);
    connect(_stage->diagram(), &PhaseDiagramWidget::picked, this, [this](double density, double temperature) { steer(density, temperature); });

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 10);
    layout->setSpacing(7);
    layout->addWidget(_stage, 1);
    buildControls();
    _stage->diagram()->setToolTip("Click or drag to set the target density and temperature.");

    // The introduction: five steps over the page, two of which wait for the
    // visitor to do the thing.  F1 shows it again.
    auto onStage = [this](const QRect& r) { return QRect(_stage->mapTo(this, r.topLeft()), r.size()); };
    auto row = [this](int which) { return _rows[which]->geometry().adjusted(-6, -4, 6, 4); };
    _intro = new Intro(this, {
        {"System", "256 argon atoms in a periodic cell, rendered at true scale and coloured by speed. Drag to rotate. Scroll to zoom.",
         "", Intro::Event::NONE, [=, this] { return onStage(_stage->atomsArea()); }},
        {"State control", "The phase diagram sets the target state. The system is driven to the selected density and temperature, "
                          "and its trajectory is traced on the diagram.",
         "Select a state on the diagram", Intro::Event::STEERED, [=, this] { return onStage(_stage->diagram()->geometry()); }},
        {"Diagnostics", "Equilibrium phase: the phase-diagram prediction for the current state. Observed structure: classification "
                        "from bond order and coordination. A mismatch indicates a metastable state. PLOTS adds g(r), energy and order.",
         "", Intro::Event::NONE, [=, this] { return onStage(_stage->readingsArea()); }},
        {"Scenarios", "A scenario reinitialises the system and drives it across a phase boundary along a defined path. "
                      "Energy, order and g(r) are tracked throughout.",
         "Open PROCESS and run MELT", Intro::Event::PROCESS, [=, this] { return row(0); }},
        {"Advanced", "ADVANCED opens constant pressure, a parallel Monte Carlo run, system size, display options and the atom probe. "
                     "The run is recorded continuously and can be reviewed and exported there. F1 reopens this briefing.",
         "", Intro::Event::NONE, [=, this] { return row(0); }},
    });
    // The veil of the tour cannot dim the 3D view, which OpenGL draws on top
    // of it; so the view dims itself, at every step but the one about it.
    connect(_intro, &Intro::at, this, [this](int step) { _stage->setAtomsDimmed(step > 0); });
    _intro->keepClear([=, this] { return onStage(_stage->atomsArea()); });   // the OpenGL view would draw over the card
    QShortcut* again = new QShortcut(QKeySequence(Qt::Key_F1), this);
    again->setContext(Qt::WidgetWithChildrenShortcut);
    connect(again, &QShortcut::activated, this, [this] { _intro->start(); });

    // the space bar pauses and goes on
    QShortcut* space = new QShortcut(QKeySequence(Qt::Key_Space), this);
    space->setContext(Qt::WidgetWithChildrenShortcut);
    connect(space, &QShortcut::activated, this, [this] { _pause->toggle(); });

    _timer = new QTimer(this);
    connect(_timer, &QTimer::timeout, this, &Explorer::tick);
    _timer->start(33);

    startAt(0.8232, 0.751, "Liquid argon at 90 K");
}

Explorer::~Explorer() {
    _timer->stop();
    _run.reset();   // stops the thread
    if (filmBeingMade()) _filmMaker->waitForFinished(120000);   // a film that was asked for is finished first
}

void Explorer::buildControls() {
    QVBoxLayout* layout = static_cast<QVBoxLayout*>(this->layout());

    // One bar that is always there, with what is used all the time: pause, where
    // to start, the processes, temperature and density.  Everything else is in
    // three rows that ADVANCED brings out; they stay out of sight until wanted.
    _advanced = new QWidget;
    QVBoxLayout* more = new QVBoxLayout(_advanced);
    more->setContentsMargins(0, 2, 0, 0);
    more->setSpacing(6);
    auto row = [&](const char* name, QBoxLayout* into) {
        QHBoxLayout* line = new QHBoxLayout;
        line->setContentsMargins(14, 0, 14, 0);
        line->setSpacing(8);
        if (*name) {
            QLabel* title = new QLabel(name);
            title->setProperty("role", "caption");
            title->setFont(Theme::caps(8));
            title->setFixedWidth(84);
            line->addWidget(title);
        }
        into->addLayout(line);
        _rows.push_back(line);
        return line;
    };
    auto label = [](const QString& text) {
        QLabel* l = new QLabel(text);
        l->setFont(Theme::caps(8));
        return l;
    };
    auto reading = [](int width) {
        QLabel* l = new QLabel;
        l->setProperty("role", "reading");
        l->setFont(Theme::font(11));
        l->setFixedWidth(width);
        return l;
    };
    auto button = [](const QString& text, const QString& tip) {
        QPushButton* b = new QPushButton(text);
        b->setFont(Theme::caps(9));
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    auto rule = [](QHBoxLayout* line) {   // a thin upright line between groups
        QFrame* f = new QFrame;
        f->setFixedSize(1, 18);
        f->setStyleSheet("background: #1c2028;");
        line->addSpacing(6);
        line->addWidget(f);
        line->addSpacing(6);
    };

    // ---- the bar
    QHBoxLayout* top = row("", layout);
    _pause = button("PAUSE", "Suspend the simulation. Shortcut: space bar.");
    _pause->setCheckable(true);
    _pause->setFixedWidth(82);
    connect(_pause, &QPushButton::toggled, this, [this](bool on) { setPaused(on); });
    top->addWidget(_pause);
    rule(top);

    struct State {
        const char* text;
        double density, temperature;
        const char* caption;
    };
    // liquid and solid at the densities where the model has the 1 and 0.5 MPa (10 and 5 bar) of
    // the handout (config/pressure.cfg); at 0.82 and 0.98 the mean pressure is negative
    QPushButton* initial = button("INITIAL STATE", "Reinitialise the system at one of the three states of the handout,\nor from a saved configuration.");
    QMenu* states = new QMenu(initial);
    for (const State& s : {State{"SOLID  70 K", 0.9898, 0.584, "Solid argon at 70 K"}, State{"LIQUID  90 K", 0.8232, 0.751, "Liquid argon at 90 K"},
                           State{"GAS  100 K", 0.0029, 0.835, "Argon gas at 100 K"}}) {
        const double density = s.density, temperature = s.temperature;
        const QString caption = s.caption;
        connect(states->addAction(s.text), &QAction::triggered, this, [this, density, temperature, caption] { startAt(density, temperature, caption); });
    }
    states->addSeparator();
    // a configuration: the final.xyz that every run writes, with atoms, velocities, density and temperature
    connect(states->addAction("LOAD STATE..."), &QAction::triggered, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, "Load configuration", QString(), "Configuration (*.xyz);;All files (*)");
        if (!path.isEmpty()) startFrom(path);
    });
    initial->setMenu(states);
    top->addWidget(initial);
    QPushButton* process = button("PROCESS", "Reinitialise the system and drive it across a phase boundary along a defined path.");
    process->setObjectName("process");
    QMenu* processes = new QMenu(process);
    for (const std::string& name : processNames())
        connect(processes->addAction(QString::fromStdString(name).toUpper() + "    " + captionOf(name)), &QAction::triggered, this, [this, name] { play(name); });
    process->setMenu(processes);
    top->addWidget(process);
    rule(top);
    top->addWidget(label("TEMPERATURE"));
    _temperature = new QSlider(Qt::Horizontal);
    _temperature->setRange(int(100 * PhaseDiagramWidget::TEMPERATURE_MIN), int(100 * PhaseDiagramWidget::TEMPERATURE_MAX));
    _temperature->setToolTip("Heat-bath temperature.");
    _temperatureLabel = reading(48);
    connect(_temperature, &QSlider::sliderMoved, this, [this](int v) { steer(densityOf(_density->value()), v / 100.0); });
    top->addWidget(_temperature, 1);
    top->addWidget(_temperatureLabel);

    top->addWidget(label("DENSITY"));
    _density = new QSlider(Qt::Horizontal);
    _density->setRange(0, 1000);
    _density->setToolTip("Target density. The cell is rescaled gradually.");
    _densityLabel = reading(84);
    connect(_density, &QSlider::sliderMoved, this, [this](int v) { steer(densityOf(v), _temperature->value() / 100.0); });
    top->addWidget(_density, 1);
    top->addWidget(_densityLabel);
    rule(top);

    _status = new QLabel;
    _status->setFont(Theme::font(11));
    _status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // a long message must not widen the window
    _status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    top->addWidget(_status, 1);
    QPushButton* plots = button("PLOTS", "Show or hide the pair correlation g(r), the potential energy and the order parameters\nbeside the phase diagram.");
    plots->setObjectName("plots");
    plots->setCheckable(true);
    connect(plots, &QPushButton::toggled, this, [this](bool on) { _stage->setChartsShown(on); });
    top->addWidget(plots);
    _stage->setChartsShown(false);   // the diagram alone, until more is asked for
    _more = button("ADVANCED", "Show or hide the further controls: constant pressure, Monte Carlo, system size,\ndisplay options, the atom probe and the recording.");
    _more->setObjectName("advanced");
    _more->setCheckable(true);
    connect(_more, &QPushButton::toggled, _advanced, &QWidget::setVisible);
    top->addWidget(_more);
    layout->addWidget(_advanced);
    _advanced->setVisible(false);

    // ---- brought out by ADVANCED: what is simulated
    QHBoxLayout* middle = row("SIMULATION", more);
    _hold = new QCheckBox("HOLD PRESSURE");
    _hold->setFont(Theme::caps(8));
    _hold->setToolTip("Constant-pressure mode: the cell volume is coupled to the measured pressure.\n"
        "Density becomes an output; selection on the diagram sets temperature only.");
    _bar = new QDoubleSpinBox;
    _bar->setRange(-40.0, 2000.0);
    _bar->setDecimals(1);
    _bar->setSingleStep(0.5);
    _bar->setValue(1.0);
    _bar->setSuffix(" MPa");
    _bar->setFixedWidth(84);
    _bar->setFont(Theme::font(11));
    connect(_hold, &QCheckBox::toggled, this, [this](bool on) { setPressureHeld(on, _bar->value()); });
    connect(_bar, &QDoubleSpinBox::valueChanged, this, [this](double megapascal) {
        if (_hold->isChecked()) setPressureHeld(true, megapascal);
    });
    middle->addWidget(_hold);
    middle->addWidget(_bar);
    rule(middle);

    _alongside = new QCheckBox("MONTE CARLO");
    _alongside->setFont(Theme::caps(8));
    _alongside->setToolTip("Run Monte Carlo in parallel at the same state, in a separate thread.\n"
        "Its g(r) is overlaid and its potential energy displayed for cross-validation.");
    connect(_alongside, &QCheckBox::toggled, this, [this](bool on) { setAlongside(on); });
    middle->addWidget(_alongside);
    rule(middle);

    middle->addWidget(label("ATOMS"));
    _atoms = new QComboBox;
    _atoms->addItems({"256", "500", "864"});
    _atoms->setFont(Theme::font(11));
    _atoms->setToolTip("System size. Larger systems reduce fluctuations and run slower:\n"
        "3800, 1150 and 500 steps per second. Reinitialises the system.");
    connect(_atoms, &QComboBox::activated, this, [this](int index) { setAtoms(index == 0 ? 256 : index == 1 ? 500 : 864); });
    middle->addWidget(_atoms);

    rule(middle);
    middle->addWidget(label("SPEED"));
    _speed = new QSlider(Qt::Horizontal);
    _speed->setRange(0, 100);
    _speed->setFixedWidth(120);
    _speed->setToolTip("Simulated time per second of wall time. Display rate only; the physics is unchanged.");
    _speedLabel = reading(70);
    connect(_speed, &QSlider::valueChanged, this, [this](int v) {
        double pace = 100.0 * std::pow(80.0, v / 100.0);
        if (_run) _run->setPace(pace);
        _speedLabel->setText(QString("%1 ps/s").arg(Units::picoseconds(pace * 0.004), 0, 'f', pace * 0.004 < 5 ? 1 : 0));
    });
    middle->addWidget(_speed);
    middle->addWidget(_speedLabel);

    middle->addStretch(1);


    // ---- how it is shown
    QHBoxLayout* shown = row("DISPLAY", more);
    shown->addWidget(label("COLOUR"));
    _colouring = new QComboBox;
    _colouring->addItems({"speed", "neighbours", "motion", "plain"});
    _colouring->setFont(Theme::font(11));
    _colouring->setToolTip("speed: kinetic energy per atom (temperature)\n"
        "neighbours: local coordination (vapour or liquid)\n"
        "motion: recent displacement (solid or liquid)");
    connect(_colouring, &QComboBox::currentIndexChanged, this, [this](int index) {
        const Colouring modes[] = {Colouring::SPEED, Colouring::DENSITY, Colouring::MOTION, Colouring::PLAIN};
        _stage->setColouring(modes[std::clamp(index, 0, 3)]);
    });
    shown->addWidget(_colouring);
    rule(shown);

    shown->addWidget(label("PROBE"));
    _probe = new QSpinBox;
    _probe->setObjectName("probe");
    _probe->setRange(0, 256);
    _probe->setSpecialValueText("off");
    _probe->setFixedWidth(58);
    _probe->setFont(Theme::font(11));
    _probe->setToolTip("Atom probe. Double-click an atom in the 3D view, or enter its number.\n"
                       "The atom is highlighted, its trajectory traced, and its position, speed,\n"
                       "displacement, coordination, the force on it and its interaction energy displayed.\n"
                       "RELEASE, or a double-click on empty space, ends the probe.");
    QPushButton* release = button("RELEASE", "Release the probed atom and restore the normal display.");
    release->setObjectName("release");
    release->setEnabled(false);
    connect(release, &QPushButton::clicked, this, [this] { _probe->setValue(0); });
    connect(_probe, &QSpinBox::valueChanged, this, [this, release](int number) {
        _stage->setProbe(number - 1);
        release->setEnabled(number > 0);
    });
    connect(_stage, &StagePanel::probed, this, [this, release](int atom) {
        QSignalBlocker quiet(_probe);
        _probe->setValue(atom + 1);
        release->setEnabled(atom >= 0);
    });
    shown->addWidget(_probe);
    shown->addWidget(release);
    rule(shown);

    shown->addWidget(label("IMAGES"));
    _images = new QComboBox;
    _images->addItems({"none", "3 x 3 x 3", "5 x 5 x 5"});
    _images->setFont(Theme::font(11));
    _images->setToolTip("Render periodic images of the simulation cell: 27 or 125 cells.\n"
        "The images repeat the same atoms; no additional atoms are simulated.");
    connect(_images, &QComboBox::currentIndexChanged, this, [this](int index) { _stage->setImages(index == 2 ? 5 : index == 1 ? 3 : 1); });
    shown->addWidget(_images);
    QPushButton* fit = button("FIT", "Rescale the view to the current cell. Atoms remain at true scale.\n"
        "The mouse wheel zooms at any time.");
    connect(fit, &QPushButton::clicked, this, [this] { _stage->newScale(); });
    shown->addWidget(fit);
    rule(shown);

    shown->addStretch(1);

    // ---- the film
    QHBoxLayout* bottom = row("RECORD", more);
    bottom->addWidget(label("FILM"));
    _timeline = new QSlider(Qt::Horizontal);
    _timeline->setRange(0, 0);
    _timeline->setToolTip("Review the recorded run.");
    connect(_timeline, &QSlider::sliderMoved, this, [this](int index) {
        if (index < 0 || index >= int(_film.size())) return;
        _following = false;
        _stage->setPath(_film, size_t(index), std::min(_trackFrom, size_t(index)));
        _stage->showFrame(_film[size_t(index)]);
    });
    bottom->addWidget(_timeline, 1);
    _replay = button("PLAY", "Replay the recording from the current position.");
    _replay->setCheckable(true);
    _replay->setFixedWidth(64);
    connect(_replay, &QPushButton::toggled, this, [this](bool on) { setReplaying(on); });
    bottom->addWidget(_replay);
    _live = button("NOW", "Return to the live simulation.");
    connect(_live, &QPushButton::clicked, this, [this] { backToNow(); });
    bottom->addWidget(_live);
    QPushButton* open = button("OPEN...", "Load a saved recording, or the frames.bin of any run.");
    connect(open, &QPushButton::clicked, this, [this] {
        QString path = QFileDialog::getOpenFileName(this, "Load recording", QString(), "Frames (*.frames *.bin);;All files (*)");
        if (!path.isEmpty()) openFilm(path);
    });
    bottom->addWidget(open);
    QPushButton* save = button("SAVE...", "Export the recording as an animated GIF with its frame file,\n"
        "or as the frame file alone.");
    connect(save, &QPushButton::clicked, this, [this] {
        QString path = QFileDialog::getSaveFileName(this, "Export recording", "film.gif", "Animated GIF (*.gif);;Frames (*.frames *.bin)");
        if (!path.isEmpty()) saveFilm(path);
    });
    bottom->addWidget(save);

    _speed->setValue(41);   // 600 steps a second
}

double Explorer::densityOf(int slider) {
    return PhaseDiagramWidget::DENSITY_MIN * std::pow(PhaseDiagramWidget::DENSITY_MAX / PhaseDiagramWidget::DENSITY_MIN, slider / 1000.0);
}

int Explorer::sliderOf(double density) {
    double x = std::log(density / PhaseDiagramWidget::DENSITY_MIN) / std::log(PhaseDiagramWidget::DENSITY_MAX / PhaseDiagramWidget::DENSITY_MIN);
    return int(std::lround(1000 * std::clamp(x, 0.0, 1.0)));
}

void Explorer::syncSliders(double density, double temperature) {
    if (!_temperature->isSliderDown()) _temperature->setValue(int(std::lround(100 * temperature)));
    if (!_density->isSliderDown()) _density->setValue(sliderOf(density));
    _temperatureLabel->setText(QString("%1 K").arg(Units::kelvin(temperature), 0, 'f', 0));
    _densityLabel->setText(QString("%1 kg/m\xc2\xb3").arg(density * 1680.3, 0, 'f', density < 0.06 ? 1 : 0));
}

void Explorer::setViewer(MoleculeViewer* viewer) {
    _stage->setViewer(viewer);
}

void Explorer::drawOffScreen() {
    _stage->drawOffScreen();
}

void Explorer::startAt(double density, double temperature, const QString& caption, const QString& file) {
    RunConfig c;
    c.name = "live";
    c.method = "MD";
    c.thermostat = "andersen";   // at the temperature shown, not only brought there
    _stage->setTrackShown(false);   // until a process says otherwise
    c.cells = _playing ? _script.cells : _cells;
    c.temperature = temperature;
    c.density = density;
    c.start = density < 0.05 ? "random" : "fcc";
    c.startFile = file.toStdString();
    c.endless = true;
    c.pace = 100.0 * std::pow(80.0, _speed->value() / 100.0);
    c.sampleEvery = 50;
    try {
        _run = std::make_unique<Run>(c, SimulationFactory::standard());
    } catch (const std::exception& e) {
        _status->setText(e.what());
        return;
    }
    _shadow.reset();
    _stage->clearCompanion();
    // a process brings its own rule for the box; by hand the choice in the window holds
    if (_playing) {
        QSignalBlocker quiet(_hold), quieter(_bar);
        _hold->setChecked(_script.barostat);
        if (_script.barostat) _bar->setValue(Units::megapascal(_script.pressure));
    }
    _density->setEnabled(!_hold->isChecked());
    if (_hold->isChecked()) _run->steerAtPressure(temperature, _bar->value() / Units::PRESSURE_MPA);
    _run->start();
    if (_alongside->isChecked()) startShadow();
    _film.clear();
    _trackFrom = 0;
    _opened = false;
    setReplaying(false);
    _following = true;
    _timeline->setRange(0, 0);
    _stage->clearPath();
    _stage->newScale();
    if (_probe->value() > int(_run->particles())) _probe->setValue(0);   // there is no such atom in the new system
    _probe->setMaximum(int(_run->particles()));
    _stage->setCaption(caption);
    _stage->diagram()->setTarget(density, temperature);
    syncSliders(density, temperature);
    _pause->setChecked(false);
    if (!_playing) _status->setText("Select a target state.");
}

bool Explorer::startFrom(const QString& file) {
    Snapshot atoms;
    unsigned int cells = 0;
    try {
        atoms = readConfiguration(file.toStdString());
        const size_t n = atoms.positions.size();
        cells = static_cast<unsigned int>(std::lround(std::cbrt(double(n) / 4.0)));
        if (cells < 1 || 4 * size_t(cells) * cells * cells != n)
            throw std::runtime_error(file.toStdString() + " has " + std::to_string(n) + " atoms; a box here holds 4 n^3 (108, 256, 500, 864, ...)");
    } catch (const std::exception& e) {
        _status->setText(e.what());
        return false;
    }
    const double n = double(atoms.positions.size());
    const double density = n / std::pow(atoms.boxLength, 3);
    double kinetic = 0;
    for (const System::Vector& v : atoms.velocities) kinetic += 0.5 * v.squaredNorm();
    // the temperature the atoms have; without velocities, the one the slider shows
    const double temperature = kinetic > 0 ? 2.0 * kinetic / (3.0 * n - 3.0) : _temperature->value() / 100.0;
    _playing = false;
    _cells = cells;
    _atoms->setCurrentIndex(cells == 4 ? 0 : cells == 5 ? 1 : cells == 6 ? 2 : -1);
    startAt(density, temperature, "Restart: " + QFileInfo(file).fileName(), file);
    return _run && _run->particles() == atoms.positions.size();
}

void Explorer::setAtoms(int atoms) {
    const unsigned int cells = atoms >= 864 ? 6 : atoms >= 500 ? 5 : 4;
    _atoms->setCurrentIndex(int(cells) - 4);
    if (cells == _cells && _run && _run->config().cells == cells) return;
    _cells = cells;
    _playing = false;
    const double density = !_run ? 0.8232 : _run->holdsPressure() ? _run->lastFrame().sample.density : _run->wantedDensity();
    const double temperature = _run ? _run->wantedTemperature() : 0.751;
    startAt(density, temperature, QString("%1 atoms").arg(4 * cells * cells * cells));
}

int Explorer::atoms() const {
    return _run ? int(_run->particles()) : 0;
}

void Explorer::setPressureHeld(bool held, double megapascal) {
    {
        QSignalBlocker quiet(_hold), quieter(_bar);
        _hold->setChecked(held);
        _bar->setValue(megapascal);
    }
    _density->setEnabled(!held);
    if (!_run || _opened) return;
    _playing = false;
    const double temperature = _run->wantedTemperature();
    if (held) {
        _run->steerAtPressure(temperature, megapascal / Units::PRESSURE_MPA);
        _status->setText(QString("Pressure held at %1 MPa.").arg(megapascal, 0, 'f', 1));
    } else {
        steerRun(_run->lastFrame().sample.density, temperature);   // stays where the box is now
        _status->setText("Select a target state.");
    }
}

bool Explorer::pressureHeld() const {
    return _hold->isChecked();
}

void Explorer::setAlongside(bool alongside) {
    {
        QSignalBlocker quiet(_alongside);
        _alongside->setChecked(alongside);
    }
    if (alongside && _run && !_shadow) startShadow();
    if (!alongside) {
        _shadow.reset();
        _stage->clearCompanion();
    }
}

// Monte Carlo of the same number of atoms at the state the molecular dynamics is in
void Explorer::startShadow() {
    if (!_run) return;
    RunConfig c = _run->config();
    c.name = "alongside";
    c.method = "MC";
    c.density = _run->lastFrame().sample.density;
    c.temperature = _run->wantedTemperature();
    c.start = c.density < 0.05 ? "random" : "fcc";
    c.displacement = c.density < 0.05 ? 1.0 : 0.1;
    try {
        // from the atoms as the molecular dynamics has them now, so that it
        // does not first have to melt a lattice of its own
        if (!_scratch) _scratch = std::make_unique<QTemporaryDir>();
        c.startFile = _scratch->filePath("alongside.xyz").toStdString();
        writeConfiguration(c.startFile, _run->snapshot());
        _shadow = std::make_unique<Run>(c, SimulationFactory::standard());
        _shadow->start();
    } catch (const std::exception& e) {
        _shadow.reset();
        _status->setText(e.what());
    }
}

void Explorer::play(const std::string& name) {
    try {
        _script = process(name);
    } catch (const std::exception& e) {
        _status->setText(e.what());
        return;
    }
    _playing = true;
    _intro->happened(Intro::Event::PROCESS);
    _holdSteps = HOLD;
    setSpeed(3000.0);
    startAt(_script.density, _script.temperature, captionOf(name));
    _stage->setTrackShown(true);   // a process is a path across the diagram
}

// Where the run is sent: to a density, or at the pressure that is held
void Explorer::steerRun(double density, double temperature) {
    if (_hold->isChecked()) _run->steerAtPressure(temperature, _bar->value() / Units::PRESSURE_MPA);
    else _run->steer(temperature, density);
}

void Explorer::steer(double density, double temperature) {
    if (!_run) return;
    _intro->happened(Intro::Event::STEERED);
    _playing = false;   // the hand takes over from the process
    if (_opened) return;
    _stage->setTrackShown(false);   // a state picked by hand is a point, not a path   // a film from a file is on the stage: nothing to steer
    if (_hold->isChecked()) density = _run->lastFrame().sample.density;   // the density is not ours to set
    steerRun(density, temperature);
    _stage->diagram()->setTarget(density, temperature);
    _stage->setCaption(captionAt(density, temperature));
    syncSliders(density, temperature);
    _status->setText(_hold->isChecked() ? "Pressure held."
                                        : "Select a target state.");
}

void Explorer::setSpeed(double stepsPerSecond) {
    double x = std::log(std::clamp(stepsPerSecond, 100.0, 8000.0) / 100.0) / std::log(80.0);
    _speed->setValue(int(std::lround(100 * x)));
}

void Explorer::setPaused(bool paused) {
    if (!_run) return;
    if (paused) _run->pause();
    else _run->resume();
    _pause->setText(paused ? "RESUME" : "PAUSE");
}

void Explorer::saveFilm(const QString& path) {
    const bool gif = path.endsWith(".gif", Qt::CaseInsensitive);
    const QString frames = gif ? path.left(path.size() - 4) + ".frames" : path;
    try {
        if (_film.empty()) throw std::runtime_error("No frames recorded.");
        writeFrames(frames.toStdString(), _film);
    } catch (const std::exception& e) {
        _status->setText(e.what());
        return;
    }
    _status->setText(QString("%1 frames saved to %2").arg(_film.size()).arg(frames));
    if (!gif) return;

    // the pictures are drawn by the animate program, which leaves this one free
    if (filmBeingMade()) {
        _status->setText("Previous export in progress. Frames saved to " + frames);
        return;
    }
    const QString here = QCoreApplication::applicationDirPath();
    QString program;
    for (const QString& place : {here + "/animate", here + "/../bin/animate"})
        if (program.isEmpty() && QFileInfo(place).isExecutable()) program = place;
    if (program.isEmpty()) {
        _status->setText("Export program not found. Frames saved to " + frames);
        return;
    }
    static const char* const LOOKS[] = {"speed", "neighbours", "motion", "plain"};
    delete _filmMaker;
    _filmMaker = new QProcess(this);
    connect(_filmMaker, &QProcess::finished, this, [this, path](int code, QProcess::ExitStatus how) {
        if (how == QProcess::NormalExit && code == 0) _status->setText("Export complete: " + path);
        else _status->setText("Export failed: " + QString::fromUtf8(_filmMaker->readAllStandardOutput()).trimmed());
    });
    connect(_filmMaker, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) _status->setText("Export program failed to start.");
    });
    // at most three hundred pictures, so that a long film stays a file one can send
    const int every = std::max(2, int((_film.size() + 299) / 300));
    _filmMaker->start(program, {frames, path, "--title", _stage->caption(), "--colour", LOOKS[_colouring->currentIndex()], "--every",
                                QString::number(every)});
    _status->setText(QString("Exporting %1 (%2 frames)").arg(QFileInfo(path).fileName()).arg(_film.size()));
}

bool Explorer::filmBeingMade() const {
    return _filmMaker && _filmMaker->state() != QProcess::NotRunning;
}

bool Explorer::openFilm(const QString& path) {
    std::vector<Frame> frames;
    try {
        frames = readFrames(path.toStdString());
        if (frames.empty()) throw std::runtime_error("there are no frames in " + path.toStdString());
    } catch (const std::exception& e) {
        _status->setText(e.what());
        return false;
    }
    _playing = false;
    _pause->setChecked(true);      // the simulation waits while the film is on
    _film = std::move(frames);
    _trackFrom = 0;
    _opened = true;
    _stage->setTrackShown(true);   // a film is a path
    _following = false;
    _timeline->setRange(0, int(_film.size()) - 1);
    _timeline->setValue(0);
    _stage->setCaption("Playback: " + QFileInfo(path).fileName());
    _stage->diagram()->clearTarget();
    _stage->setPath(_film, 0, 0);
    _stage->showFrame(_film.front());
    _status->setText(QString("%1 frames loaded.").arg(_film.size()));
    return true;
}

void Explorer::backToNow() {
    setReplaying(false);
    if (_opened) {   // a film from a file was on the stage: the simulation starts a film of its own
        _opened = false;
        _film.clear();
    _trackFrom = 0;
        _stage->clearPath();
        _stage->setCaption("Live simulation");
        _timeline->setRange(0, 0);
        _pause->setChecked(false);
    } else if (!_film.empty()) {
        _stage->setPath(_film, _film.size() - 1, _trackFrom);
        _timeline->setValue(int(_film.size()) - 1);
    }
    _following = true;
}

// The path starts again from the present.  The film keeps everything.
void Explorer::clearTrack() {
    _trackFrom = _film.size();
    _stage->clearPath();
}

int Explorer::filmPosition() const {
    return _timeline->value();
}

void Explorer::setReplaying(bool replaying) {
    _replaying = replaying && !_film.empty();
    if (_replaying) {
        _following = false;
        if (_timeline->value() >= int(_film.size()) - 1) _timeline->setValue(0);   // at the end: from the top
    }
    if (_replay->isChecked() != _replaying) _replay->setChecked(_replaying);
    _replay->setText(_replaying ? "STOP" : "PLAY");
}

void Explorer::tick() {
    if (!_run) return;
    ++_ticks;

    // the film running forwards: twenty frames a second
    if (_replaying && _ticks % 2 == 0 && !_film.empty()) {
        int index = std::min(_timeline->value() + 1, int(_film.size()) - 1);
        _timeline->setValue(index);
        _stage->setPath(_film, size_t(index), std::min(_trackFrom, size_t(index)));
        _stage->showFrame(_film[size_t(index)]);
        if (index == int(_film.size()) - 1) setReplaying(false);
    }
    if (_run->state() == Run::State::FAILED) {
        _status->setText(QString::fromStdString(_run->error()));
        return;
    }

    // a process being played: lead the system along its path, by the number
    // of steps it has done, so that the speed slider does not change the physics
    if (_playing) {
        const unsigned long step = _run->step();
        const double fraction = step <= _holdSteps ? 0.0 : std::min(1.0, double(step - _holdSteps) / double(_script.production));
        const double temperature = _script.temperatureAt(fraction);
        const double density = _script.barostat ? _run->lastFrame().sample.density : _script.densityAt(fraction);
        steerRun(density, temperature);
        _stage->diagram()->setTarget(density, temperature);
        syncSliders(density, temperature);
        if (fraction >= 1.0) {
            _playing = false;
            _status->setText("Scenario complete.");
        } else if (fraction > 0) {
            _status->setText(QString("Scenario %1 %").arg(100 * fraction, 0, 'f', 0));
        } else {
            _status->setText("Equilibrating at initial state");
        }
    }

    Frame frame = _run->lastFrame();
    if (frame.positions.empty()) return;

    // with the pressure held the density is what the box has come to
    if (_hold->isChecked() && !_playing && !_opened) {
        _stage->diagram()->setTarget(frame.sample.density, _run->wantedTemperature());
        syncSliders(frame.sample.density, _run->wantedTemperature());
    }
    // Monte Carlo alongside: taken to wherever the molecular dynamics is
    if (_shadow) {
        if (_shadow->state() == Run::State::FAILED) {
            _status->setText(QString::fromStdString(_shadow->error()));
            _shadow.reset();
            _stage->clearCompanion();
        } else {
            _shadow->setPace(_run->pace());
            _shadow->steer(_run->wantedTemperature(), _hold->isChecked() ? frame.sample.density : _run->wantedDensity());
            if (_run->state() == Run::State::PAUSED) _shadow->pause();
            else _shadow->resume();
            if (_following) _stage->setCompanion(_shadow->lastFrame());
        }
    }

    // the film: ten frames a second while the run goes
    const bool moving = _run->state() == Run::State::RUNNING;
    if (_ticks % 3 == 0 && moving && !_opened && (_film.empty() || _film.back().sample.step != frame.sample.step)) {
        _film.push_back(frame);
        if (int(_film.size()) > FILM_LENGTH) {
            _film.erase(_film.begin(), _film.begin() + FILM_LENGTH / 5);
            _trackFrom -= std::min<size_t>(_trackFrom, FILM_LENGTH / 5);
            if (_following) _stage->setPath(_film, _film.size() - 1, _trackFrom);
        } else if (_following) {
            _stage->addToPath(frame);
        }
        _timeline->setRange(0, int(_film.size()) - 1);
        if (_following) _timeline->setValue(int(_film.size()) - 1);
    }
    if (_following) _stage->showFrame(frame);
}
