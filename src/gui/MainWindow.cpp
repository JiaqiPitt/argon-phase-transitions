#include "MainWindow.h"
#include "Intro.h"
#include "Explorer.h"
#include "MoleculeViewer.h"
#include "PhaseDiagramWidget.h"
#include "RunDialog.h"
#include "PlotPane.h"
#include "SeriesPlot.h"
#include "Theme.h"
#include "StagePanel.h"
#include "Statistics.h"
#include "Units.h"
#include "QatPlotWidgets/PlotView.h"
#include <QAction>
#include <QFileDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QComboBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QShortcut>
#include <QStatusBar>
#include <QTabWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QMenu>
#include <QVBoxLayout>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <thread>

namespace {

const QColor COLOURS[] = {QColor(246, 248, 252), QColor(0, 196, 255), QColor(150, 158, 172), QColor(64, 132, 214),
                          QColor(170, 228, 250), QColor(92, 100, 116)};
const QColor GREY(92, 100, 114);

enum Column { NAME, METHOD, ATOMS, TEMPERATURE, DENSITY, STATE, PROGRESS, SPEED, MEAN_T, ENERGY, PRESSURE, COLUMNS };

QString plusMinus(const Estimate& e, int decimals) {
    if (e.error > 0) return QString("%1 ± %2").arg(e.value, 0, 'f', decimals).arg(e.error, 0, 'f', decimals);
    return QString::number(e.value, 'f', decimals);
}

QTableWidgetItem* cell(const QString& text) {
    QTableWidgetItem* item = new QTableWidgetItem(text);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
    return item;
}

// Samples without an acceptance rate come from molecular dynamics
bool isDynamics(const RunConfig& config, const std::vector<Sample>& samples) {
    return samples.empty() ? config.method != "MC" : samples.back().acceptance < 0;
}

}   // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), _manager(SimulationFactory::standard()) {
    setWindowTitle("Argon: molecular dynamics and Monte Carlo");
    resize(1440, 880);
    buildToolBar();
    buildTable();
    buildTabs();

    QSplitter* splitter = new QSplitter;
    splitter->addWidget(_table);
    splitter->addWidget(_tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({520, 920});
    _table->setMinimumWidth(520);   // room for every column: there is no bar to scroll with

    // two pages: the live view first, the bench second
    _explorer = new Explorer;
    _pages = new QTabWidget;
    _pages->setDocumentMode(true);
    _pages->addTab(_explorer, "EXPLORE");
    _pages->addTab(splitter, "EXPERIMENTS");
    _pages->tabBar()->setFont(Theme::caps(9));
    setCentralWidget(_pages);
    _bar->setVisible(false);   // the buttons belong to the bench
    connect(_pages, &QTabWidget::currentChanged, this, [this](int page) {
        _bar->setVisible(page == 1);
        if (page != 1) {
            _benchIntro->skip();
            return;
        }
        _explorer->intro()->skip();   // its page is out of sight
        introduceBenchOnce();
    });

    // The introduction to the bench, drawn over the whole window since the bar is part of it
    auto of = [this](QWidget* widget) { return QRect(widget->mapTo(this, QPoint(0, 0)), widget->size()).adjusted(-4, -4, 4, 4); };
    auto ofAction = [this, of](QAction* action) { return of(_bar->widgetForAction(action)); };
    _benchIntro = new Intro(this, {
        {"Run list", "ADD places runs on the list: the three handout state points with both methods, six phase-transition "
                     "scenarios, a single configured run, or a configuration file.",
         "", Intro::Event::NONE, [=, this] { return of(_addButton); }},
        {"Execution", "START queues every run. Each run computes in a thread of its own; PARALLEL RUNS limits how many at once. "
                      "PAUSE, STOP and REMOVE act while the others continue.",
         "", Intro::Event::NONE, [=, this] { return ofAction(_startAction).united(ofAction(_removeAction)); }},
        {"Status", "One row per run: its state point, state, progress and rate. "
                   "Select a row to inspect that run.",
         "", Intro::Event::NONE, [=, this] { return of(_table); }},
        {"Analysis", "TIME SERIES and AUTOCORRELATION show the selected run, G(R) all runs together. PROCESS replays a recorded "
                     "scenario. RESULTS lists the averages with their errors.",
         "", Intro::Event::NONE, [=, this] { return of(_tabs); }},
        {"Export", "FILE exports all measurements to a folder (summary.csv and the data of every run) and saves the run list "
                   "as a configuration file. F1 reopens this briefing.",
         "", Intro::Event::NONE, [=, this] { return of(_fileButton); }},
    });
    QShortcut* again = new QShortcut(QKeySequence(Qt::Key_F1), splitter);
    again->setContext(Qt::WidgetWithChildrenShortcut);
    connect(again, &QShortcut::activated, this, [this] { _benchIntro->start(); });

    _status = new QLabel;
    _status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    _status->setFont(Theme::font(11));
    statusBar()->addPermanentWidget(_status);
    updateStatus();

    _timer = new QTimer(this);
    connect(_timer, &QTimer::timeout, this, &MainWindow::tick);
    _timer->start(100);
}

void MainWindow::introduceBenchOnce() {
    if (!_introduce || _introduced || _pages->currentIndex() != 1) return;
    _introduced = true;
    QTimer::singleShot(400, this, [this] {
        if (_pages->currentIndex() == 1) _benchIntro->start();
    });
}

MainWindow::~MainWindow() {
    _timer->stop();
    waitForSummaries();
    _manager.clear();   // stops the threads before the widgets go
}

void MainWindow::buildToolBar() {
    QToolBar* bar = _bar = addToolBar("Runs");
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    bar->setFont(Theme::caps(9));
    // Few buttons: what is done with the runs stands in the bar, what puts runs
    // on the list is under ADD, and what goes to and from files under FILE.
    auto button = [&](const QString& text, void (MainWindow::*what)(), const QString& tip) {
        QAction* action = bar->addAction(text, this, what);
        action->setToolTip(tip);
        return action;
    };
    auto menu = [&](const QString& text, const QString& tip) {
        QToolButton* opener = new QToolButton;
        opener->setText(text);
        opener->setFont(Theme::caps(9));
        opener->setToolTip(tip);
        opener->setPopupMode(QToolButton::InstantPopup);
        QMenu* items = new QMenu(opener);
        items->setFont(Theme::font(11));
        opener->setMenu(items);
        bar->addWidget(opener);
        (_addButton ? _fileButton : _addButton) = opener;   // ADD is made first, FILE second
        return items;
    };
    QMenu* add = menu("ADD", "Put runs on the list.");
    add->addAction("NEW RUN...", this, &MainWindow::newRun)->setToolTip("Configure a single run: state point, method, duration.");
    add->addAction("HANDOUT STATE POINTS", this, &MainWindow::addHackathonRuns)->setToolTip("The three handout state points, each with MD and MC.");
    add->addAction("PHASE TRANSITIONS", this, &MainWindow::addProcessRuns)
        ->setToolTip("Six scenario runs that cross a phase boundary.\nFrames are recorded; the PROCESS tab replays them.");
    add->addSeparator();
    add->addAction("FROM FILE...", this, &MainWindow::openConfig)->setToolTip("Load runs from a configuration file.");
    add->setToolTipsVisible(true);
    bar->addSeparator();
    _startAction = button("START", &MainWindow::startAll,
           "Queue all runs that are ready. Concurrency is limited by PARALLEL RUNS.");
    _pauseAction = button("PAUSE", &MainWindow::pauseOrResume,
           "Suspend or resume all runs.");
    button("STOP", &MainWindow::stopAll,
           "Terminate all runs. Accumulated measurements are retained.");
    _removeAction = button("REMOVE", &MainWindow::removeSelected,
           "Remove the selected run from the list.");
    bar->addSeparator();
    QMenu* file = menu("FILE", "Save the run list or export the measurements.");
    file->addAction("SAVE RUN LIST...", this, &MainWindow::saveConfig)->setToolTip("Write the run list to a configuration file.");
    file->addAction("EXPORT RESULTS...", this, &MainWindow::saveResults)
        ->setToolTip("Write all measurements to a folder:\nsummary.csv and, per run, series.dat, rdf.dat, final.xyz, frames.bin.");
    file->setToolTipsVisible(true);
    QWidget* gap = new QWidget;
    gap->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(gap);
    QLabel* parallel = new QLabel("PARALLEL RUNS  ");
    parallel->setFont(Theme::caps(8));
    bar->addWidget(parallel);
    _threads = new QSpinBox;
    _threads->setFont(Theme::font(11));
    _threads->setToolTip("How many runs are computed at the same time, each in a thread of its own.");
    _threads->setRange(1, int(std::max(1u, std::thread::hardware_concurrency())));
    _threads->setValue(int(_manager.maxThreads()));
    connect(_threads, &QSpinBox::valueChanged, this, [this](int n) { _manager.setMaxThreads(static_cast<unsigned int>(n)); });
    bar->addWidget(_threads);
    // every button of the bar in the same type: the ones that open a menu and the ones that act
    for (QToolButton* each : bar->findChildren<QToolButton*>()) each->setFont(Theme::caps(9));
}

void MainWindow::buildTable() {
    _table = new QTableWidget(0, COLUMNS);
    _table->setObjectName("runs");
    _table->setFont(Theme::font(11));
    _table->horizontalHeader()->setFont(Theme::caps(8));
    _table->setHorizontalHeaderLabels({"RUN", "METHOD", "N", "T*", "RHO*", "STATE", "PROGRESS", "RATE", "<T*>", "U/N", "P*"});
    _table->setSelectionBehavior(QAbstractItemView::SelectRows);
    _table->setSelectionMode(QAbstractItemView::SingleSelection);
    _table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    _table->verticalHeader()->setVisible(false);
    // every column as wide as what is in it, the bar of progress taking what is left; no bar to scroll with
    _table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    _table->horizontalHeader()->setSectionResizeMode(PROGRESS, QHeaderView::Stretch);
    _table->horizontalHeader()->setMinimumSectionSize(34);
    _table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // the list says what a run is and how far it has got; its averages, with their errors, are
    // under RESULTS, and would make the list too wide to be seen whole
    for (int column : {int(MEAN_T), int(ENERGY), int(PRESSURE)}) _table->setColumnHidden(column, true);
    connect(_table, &QTableWidget::itemSelectionChanged, this, [this] {
        updateSeries();
        updateAutocorrelation();
        updateProcess();
    });
}

void MainWindow::buildTabs() {
    _tabs = new QTabWidget;
    _tabs->tabBar()->setFont(Theme::caps(9));

    // time series of the selected run, four plots in a square
    _temperaturePlot = std::make_unique<SeriesPlot>("Temperature T*", "t (t0)", "", PlotPane::Look::DARK);
    _energyPlot = std::make_unique<SeriesPlot>("Potential energy per atom", "t (t0)", "", PlotPane::Look::DARK);
    _pressurePlot = std::make_unique<SeriesPlot>("Pressure P*", "t (t0)", "", PlotPane::Look::DARK);
    _extraPlot = std::make_unique<SeriesPlot>("Total energy per atom", "t (t0)", "", PlotPane::Look::DARK);
    _seriesTab = new QWidget;
    QGridLayout* seriesLayout = new QGridLayout(_seriesTab);
    _seriesLabel = new QLabel("Add a run to begin.");
    _seriesLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    _seriesLabel->setFont(Theme::font(11));
    seriesLayout->addWidget(_seriesLabel, 0, 0, 1, 2);
    seriesLayout->addWidget(_temperaturePlot->pane(), 1, 0);
    seriesLayout->addWidget(_energyPlot->pane(), 1, 1);
    seriesLayout->addWidget(_pressurePlot->pane(), 2, 0);
    seriesLayout->addWidget(_extraPlot->pane(), 2, 1);
    seriesLayout->setRowStretch(1, 1);
    seriesLayout->setRowStretch(2, 1);
    _tabs->addTab(_seriesTab, "TIME SERIES");

    // g(r) of every run
    _rdfPlot = std::make_unique<SeriesPlot>("Pair correlation function of every run", "r (sigma)", "g(r)", PlotPane::Look::DARK);
    _rdfPlot->limitY(0.0, 10.0);
    _rdfTab = new QWidget;
    QVBoxLayout* rdfLayout = new QVBoxLayout(_rdfTab);
    rdfLayout->addWidget(_rdfPlot->pane(), 1);
    _tabs->addTab(_rdfTab, "G(R)");

    // mixing of the selected run
    _correlationPlot = std::make_unique<SeriesPlot>("Autocorrelation of the potential energy", "lag (steps)", "C", PlotPane::Look::DARK);
    _correlationPlot->limitY(-0.5, 1.0);
    _correlationTab = new QWidget;
    QVBoxLayout* correlationLayout = new QVBoxLayout(_correlationTab);
    _correlationLabel = new QLabel("Add a run to begin.");
    _correlationLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    _correlationLabel->setFont(Theme::font(11));
    correlationLayout->addWidget(_correlationLabel);
    correlationLayout->addWidget(_correlationPlot->pane(), 1);
    _tabs->addTab(_correlationTab, "AUTOCORRELATION");

    // the selected run on the stage; a process can be played back
    _processStage = new StagePanel;
    _processTab = new QWidget;
    QVBoxLayout* processLayout = new QVBoxLayout(_processTab);
    processLayout->setContentsMargins(0, 0, 0, 4);
    processLayout->addWidget(_processStage, 1);
    QHBoxLayout* film = new QHBoxLayout;
    film->setContentsMargins(8, 0, 8, 0);
    _processLabel = new QLabel("Select a run in the table.");
    _processLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    _processLabel->setFont(Theme::font(11));
    film->addWidget(_processLabel);
    _processSlider = new QSlider(Qt::Horizontal);
    _processSlider->setEnabled(false);
    connect(_processSlider, &QSlider::sliderMoved, this, [this] {
        _processFollows = false;
        updateProcess();
    });
    film->addWidget(_processSlider, 1);
    QPushButton* now = new QPushButton("Newest");
    connect(now, &QPushButton::clicked, this, [this] {
        _processFollows = true;
        updateProcess();
    });
    film->addWidget(now);
    film->addWidget(new QLabel("  Colour"));
    QComboBox* colouring = new QComboBox;
    colouring->addItems({"speed", "neighbours", "motion", "plain"});
    connect(colouring, &QComboBox::currentIndexChanged, this, [this](int index) {
        const Colouring modes[] = {Colouring::SPEED, Colouring::DENSITY, Colouring::MOTION, Colouring::PLAIN};
        _processStage->setColouring(modes[std::clamp(index, 0, 3)]);
        updateProcess();
    });
    film->addWidget(colouring);
    processLayout->addLayout(film);
    _tabs->addTab(_processTab, "PROCESS");

    // the numbers
    _results = new QTableWidget(0, 13);
    _results->setObjectName("results");
    _results->setFont(Theme::font(11));
    _results->horizontalHeader()->setFont(Theme::caps(8));
    _results->setHorizontalHeaderLabels({"Run", "<T*>", "U/N", "P*", "P* (model)", "C_V/Nk", "U/N from g(r)", "P* from g(r)",
                                         "accepted", "tau", "T (K)", "U (kJ/mol)", "P (MPa)"});
    _results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    _results->verticalHeader()->setVisible(false);
    _results->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    _resultsTab = new QWidget;
    QVBoxLayout* resultsLayout = new QVBoxLayout(_resultsTab);
    QLabel* resultsNote = new QLabel("Averages over the production samples so far. U/N = 3/2 T + <Phi>/N and P include the "
                                        "long-range corrections; \"model\" is the cut and shifted potential itself.");
    resultsNote->setWordWrap(true);   // a long line must not widen the window
    resultsNote->setFont(Theme::font(11));
    resultsLayout->addWidget(resultsNote);
    resultsLayout->addWidget(_results, 1);
    _tabs->addTab(_resultsTab, "RESULTS");

    connect(_tabs, &QTabWidget::currentChanged, this, [this] {
        updateSeries();
        updateRdf();
        updateAutocorrelation();
        updateProcess();
        updateResults();
    });
}

void MainWindow::addMoleculeView() {
    if (_viewers) return;
    _viewers = true;
    _explorer->setViewer(new MoleculeViewer);
    _processStage->setViewer(new MoleculeViewer);
}

void MainWindow::drawOffScreen() {
    _explorer->drawOffScreen();
    _processStage->drawOffScreen();
}

void MainWindow::report(const QString& problem) {
    statusBar()->showMessage(problem, 15000);
}

bool MainWindow::addRun(const RunConfig& config) {
    size_t index;
    try {
        index = _manager.add(config);
    } catch (const std::exception& e) {
        report(e.what());
        return false;
    }
    const Run& run = _manager.run(index);
    const RunConfig& c = run.config();
    Track track;
    track.colour = COLOURS[index % (sizeof COLOURS / sizeof COLOURS[0])];
    _tracks.push_back(track);

    int row = _table->rowCount();
    _table->insertRow(row);
    _table->setItem(row, NAME, cell(QString::fromStdString(c.name)));
    _table->setItem(row, METHOD, cell(QString::fromStdString(c.method)));
    _table->setItem(row, ATOMS, cell(QString::number(run.particles())));
    _table->setItem(row, TEMPERATURE, cell(QString::number(c.temperature, 'g', 4)));
    _table->setItem(row, DENSITY, cell(QString::number(c.density, 'g', 4)));
    for (int column : {STATE, SPEED, MEAN_T, ENERGY, PRESSURE}) _table->setItem(row, column, cell(""));
    QProgressBar* bar = new QProgressBar;
    bar->setRange(0, 1000);
    bar->setTextVisible(false);
    _table->setCellWidget(row, PROGRESS, bar);
    if (_table->selectedItems().isEmpty()) _table->selectRow(row);
    updateTable();
    updateStatus();
    return true;
}

void MainWindow::addRuns(const std::vector<RunConfig>& configs) {
    for (const RunConfig& c : configs) addRun(c);
}

bool MainWindow::loadConfigFile(const QString& path) {
    try {
        addRuns(readConfigFile(path.toStdString()));
    } catch (const std::exception& e) {
        report(e.what());
        return false;
    }
    return true;
}

int MainWindow::selectedRun() const {
    QList<QTableWidgetItem*> selected = _table->selectedItems();
    // never a row for which there is no run (the table and the list of runs
    // are changed one after the other when a run is removed)
    const int runs = std::min(_table->rowCount(), int(_manager.size()));
    if (selected.isEmpty()) return runs > 0 ? 0 : -1;
    return selected.first()->row() < runs ? selected.first()->row() : runs - 1;
}

void MainWindow::selectRun(int row) {
    if (row >= 0 && row < _table->rowCount()) _table->selectRow(row);
}

// ---------------------------------------------------------------- the timer

void MainWindow::tick() {
    _manager.update();
    fetch();
    updateTable();
    updateStatus();
    summarizeInBackground();

    ++_ticks;
    QWidget* shown = _tabs->currentWidget();
    if (shown == _processTab && _pages->currentIndex() == 1) updateProcess();
    if (_ticks % 5 == 0) {
        if (shown == _seriesTab) updateSeries();
        if (shown == _rdfTab) updateRdf();
        if (shown == _correlationTab) updateAutocorrelation();
    }
    if (_ticks % 10 == 0 && shown == _resultsTab) updateResults();
}

void MainWindow::refresh() {
    _manager.update();
    fetch();
    waitForSummaries();
    for (size_t i = 0; i < _tracks.size(); ++i) {
        _tracks[i].summary = summarize(_manager.run(i));
        _tracks[i].summarized = true;
    }
    updateTable();
    updateStatus();
    updateSeries();
    updateRdf();
    updateAutocorrelation();
    updateProcess();
    updateResults();
}

void MainWindow::fetch() {
    for (size_t i = 0; i < _tracks.size(); ++i) {
        std::vector<Sample> fresh = _manager.run(i).samples(_tracks[i].samples.size());
        _tracks[i].samples.insert(_tracks[i].samples.end(), fresh.begin(), fresh.end());
    }
}

// The averages take a moment for long runs, so they are worked out in another
// thread, once a second, and picked up here when they are ready.
void MainWindow::summarizeInBackground() {
    using namespace std::chrono_literals;
    if (_summaries.valid()) {
        if (_summaries.wait_for(0s) != std::future_status::ready) return;
        std::vector<Summary> ready = _summaries.get();
        if (ready.size() == _tracks.size()) {
            for (size_t i = 0; i < ready.size(); ++i) {
                _tracks[i].summary = ready[i];
                _tracks[i].summarized = true;
            }
        }
    }
    if (_ticks % 10 != 0 || _tracks.empty()) return;
    std::vector<const Run*> runs;
    for (size_t i = 0; i < _manager.size(); ++i) runs.push_back(&_manager.run(i));
    _summaries = std::async(std::launch::async, [runs] {
        std::vector<Summary> all;
        for (const Run* run : runs) all.push_back(summarize(*run));
        return all;
    });
}

// Before a run is removed nothing may still be reading it
void MainWindow::waitForSummaries() {
    if (_summaries.valid()) (void)_summaries.get();
}

// ---------------------------------------------------------------- redrawing

void MainWindow::updateTable() {
    for (size_t i = 0; i < _tracks.size(); ++i) {
        const Run& run = _manager.run(i);
        const int row = int(i);
        QString state = _manager.queued(i) ? "queued" : toString(run.state());
        if (run.state() == Run::State::RUNNING) state = run.production() ? "production" : "warm-up";
        _table->item(row, STATE)->setText(state);
        if (run.state() == Run::State::FAILED) {
            QString why = QString::fromStdString(run.error());
            if (_table->item(row, STATE)->toolTip() != why) {
                _table->item(row, STATE)->setToolTip(why);
                report(QString::fromStdString(run.config().name) + " failed: " + why);
            }
        }
        static_cast<QProgressBar*>(_table->cellWidget(row, PROGRESS))->setValue(int(1000 * run.progress()));
        _table->item(row, SPEED)->setText(run.step() > 0 ? QString::number(run.stepsPerSecond(), 'f', 0) : "");
        const Track& track = _tracks[i];
        if (track.summarized && track.summary.samples > 0) {
            _table->item(row, MEAN_T)->setText(plusMinus(track.summary.temperature, 4));
            _table->item(row, ENERGY)->setText(plusMinus(track.summary.energy, 4));
            _table->item(row, PRESSURE)->setText(plusMinus(track.summary.pressure, 4));
        }
    }
}

void MainWindow::updateStatus() {
    int running = 0, paused = 0, queued = 0, done = 0, failed = 0;
    for (size_t i = 0; i < _manager.size(); ++i) {
        Run::State s = _manager.run(i).state();
        if (_manager.queued(i)) ++queued;
        else if (s == Run::State::RUNNING) ++running;
        else if (s == Run::State::PAUSED) ++paused;
        else if (s == Run::State::FAILED) ++failed;
        else if (s != Run::State::READY) ++done;
    }
    QString text = QString("%1 runs: %2 running, %3 queued, %4 done").arg(_manager.size()).arg(running).arg(queued).arg(done);
    if (paused > 0) text += QString(", %1 paused").arg(paused);
    if (failed > 0) text += QString(", %1 failed").arg(failed);
    _status->setText(text);
}

// The four plots of the selected run.  Molecular dynamics: temperature,
// potential energy, pressure and the total energy, which should not move.
// Monte Carlo: accepted fraction, potential energy, pressure and step size.
void MainWindow::updateSeries() {
    int row = selectedRun();
    if (row < 0) {
        _seriesLabel->setText("Add a run to begin.");
        for (SeriesPlot* plot : {_temperaturePlot.get(), _energyPlot.get(), _pressurePlot.get(), _extraPlot.get()}) plot->show({});
        return;
    }
    const Run& run = _manager.run(row);
    const RunConfig& c = run.config();
    const std::vector<Sample>& samples = _tracks[row].samples;
    const bool dynamics = isDynamics(c, samples);
    const double n = run.particles();
    const QColor colour = _tracks[row].colour;

    _seriesLabel->setText(QString("%1:  %2,  %3 atoms,  T* = %4,  rho* = %5,  step %L6 of %L7.  Grey points are the warm-up.")
                              .arg(QString::fromStdString(c.name), QString::fromStdString(c.method))
                              .arg(run.particles())
                              .arg(c.temperature)
                              .arg(c.density)
                              .arg(qulonglong(run.step()))
                              .arg(qulonglong(c.steps())));

    Curve warmFirst{"", GREY, {}}, first{"", colour, {}};
    Curve warmPhi{"", GREY, {}}, phi{"", colour, {}};
    Curve warmP{"", GREY, {}}, P{"", colour, {}};
    Curve warmExtra{"", GREY, {}}, extra{"", colour, {}};
    const size_t step = SeriesPlot::stride(samples.size());
    for (size_t i = 0; i < samples.size(); i += step) {
        const Sample& s = samples[i];
        const double x = s.time;
        (s.production ? first : warmFirst).points.push_back(QPointF(x, dynamics ? s.temperature : s.acceptance));
        (s.production ? phi : warmPhi).points.push_back(QPointF(x, s.potential / n));
        (s.production ? P : warmP).points.push_back(QPointF(x, s.pressure + s.pressureCorrection));
        if (!dynamics) (s.production ? extra : warmExtra).points.push_back(QPointF(x, s.stepSize));
        else if (s.production) extra.points.push_back(QPointF(x, (s.kinetic + s.potential) / n));
    }
    const std::string axis = dynamics ? "t (t0)" : "sweeps";
    _temperaturePlot->setTitle(dynamics ? "Temperature T*" : "Accepted fraction of the moves");
    _extraPlot->setTitle(dynamics ? "Total energy per atom in production (should not move)" : "Largest displacement (sigma)");
    for (SeriesPlot* plot : {_temperaturePlot.get(), _energyPlot.get(), _pressurePlot.get(), _extraPlot.get()}) plot->setLabels(axis, "");
    _temperaturePlot->show({warmFirst, first});
    _energyPlot->show({warmPhi, phi});
    _pressurePlot->show({warmP, P});
    _extraPlot->show({warmExtra, extra});
}

void MainWindow::updateRdf() {
    std::vector<Curve> curves;
    for (size_t i = 0; i < _tracks.size(); ++i) {
        const Run& run = _manager.run(i);
        RadialDistribution fine = run.radialDistribution();
        if (fine.configurations() == 0) continue;
        // wider bins for the plot; a gas has few pairs and needs them wider still
        double width = run.config().density < 0.1 ? 0.04 : 0.01;
        RadialDistribution rdf = fine.merged(std::max(1u, static_cast<unsigned int>(std::lround(width / fine.binWidth()))));
        // one colour, and the runs told apart by the kind of line: where two runs agree (the two
        // methods at one state) the gaps of one line show the other underneath.  After five runs
        // the kinds begin again in grey.
        static const Qt::PenStyle KINDS[] = {Qt::SolidLine, Qt::DashLine, Qt::DotLine, Qt::DashDotLine, Qt::DashDotDotLine};
        const size_t drawn = curves.size();
        Curve curve{run.config().name, (drawn / 5) % 2 == 0 ? QColor(240, 243, 248) : QColor(140, 148, 162), {}, true, KINDS[drawn % 5]};
        for (unsigned int bin = 0; bin < rdf.bins(); ++bin) curve.points.push_back(QPointF(rdf.r(bin), rdf.g(bin)));
        curves.push_back(curve);
    }
    _rdfPlot->show(curves);
}

void MainWindow::updateAutocorrelation() {
    int row = selectedRun();
    if (row < 0) {
        _correlationPlot->show({});
        return;
    }
    const Run& run = _manager.run(row);
    const RunConfig& c = run.config();
    const std::vector<Sample>& samples = _tracks[row].samples;
    const bool dynamics = isDynamics(c, samples);

    // the last 20000 production samples are plenty
    std::vector<double> potential;
    for (const Sample& s : samples)
        if (s.production) potential.push_back(s.potential);
    if (potential.size() > 20000) potential.erase(potential.begin(), potential.end() - 20000);

    Curve curve{"", _tracks[row].colour, {}};
    QString text = QString::fromStdString(c.name) + ":  ";
    if (potential.size() < 20) {
        text += "no production samples yet";
    } else {
        double tau = Statistics::correlationTime(potential);
        unsigned int longest = static_cast<unsigned int>(std::min<double>(potential.size() / 4.0, std::max(40.0, 12 * tau)));
        std::vector<double> correlation = Statistics::autocorrelation(potential, longest);
        for (size_t k = 0; k < correlation.size(); k += SeriesPlot::stride(correlation.size(), 400))
            curve.points.push_back(QPointF(double(k * c.sampleEvery), correlation[k]));
        text += QString("integrated autocorrelation time %1 %2, so about %L3 independent samples out of %L4")
                    .arg(tau * c.sampleEvery, 0, 'f', 1)
                    .arg(dynamics ? "steps" : "sweeps")
                    .arg(qulonglong(potential.size() / (2 * tau)))
                    .arg(qulonglong(potential.size()));
    }
    _correlationLabel->setText(text);
    _correlationPlot->setLabels(dynamics ? "lag (steps)" : "lag (sweeps)", "C");
    _correlationPlot->show({curve});

}

// The selected run on the stage.  A run that records frames (a process) has
// its whole path drawn and can be played back with the slider; any other run
// is shown as it is now.
void MainWindow::updateProcess() {
    if (_tabs->currentWidget() != _processTab) return;   // only while it is on screen
    int row = selectedRun();
    if (row < 0) return;
    const Run& run = _manager.run(row);
    const RunConfig& c = run.config();
    Track& track = _tracks[row];
    for (size_t i = track.frames.size(), n = run.frameCount(); i < n; ++i) track.frames.push_back(run.frame(i));

    // the other runs, small, where they are now
    std::vector<PhaseDiagramWidget::Track> others;
    for (size_t j = 0; j < _tracks.size(); ++j) {
        if (int(j) == row || _tracks[j].samples.empty()) continue;
        const Sample& s = _tracks[j].samples.back();
        others.push_back({QString::fromStdString(_manager.run(j).config().name), _tracks[j].colour, {QPointF(s.density, s.temperature)}, false});
    }
    _processStage->setOthers(others);

    const QString name = QString::fromStdString(c.name);
    if (!track.frames.empty()) {
        const int last = int(track.frames.size()) - 1;
        _processSlider->setEnabled(true);
        _processSlider->setRange(0, last);
        if (_processFollows) _processSlider->setValue(last);
        const size_t index = size_t(std::clamp(_processSlider->value(), 0, last));
        _processStage->setPath(track.frames, index);
        _processStage->showFrame(_processFollows && !run.ended() ? run.lastFrame() : track.frames[index]);
        _processLabel->setText(QString("frame %1 of %2").arg(index + 1).arg(last + 1));
        _processStage->setCaption(QString("%1:  from T* = %2, rho* = %3  to  T* = %4, rho* = %5")
                                      .arg(name)
                                      .arg(c.temperature)
                                      .arg(c.density)
                                      .arg(c.temperatureAt(1.0))
                                      .arg(c.densityAt(1.0)));
    } else {
        _processSlider->setEnabled(false);
        Frame frame = run.lastFrame();
        _processStage->clearPath();
        _processStage->addToPath(frame);
        _processStage->showFrame(frame);
        _processLabel->setText("this run records no frames");
        _processStage->setCaption(QString("%1:  %2 at T* = %3, rho* = %4").arg(name, QString::fromStdString(c.method)).arg(c.temperature).arg(c.density));
    }
}

void MainWindow::updateResults() {
    _results->setRowCount(int(_tracks.size()));
    for (size_t i = 0; i < _tracks.size(); ++i) {
        const Summary& s = _tracks[i].summary;
        const bool any = _tracks[i].summarized && s.samples > 0;
        QStringList texts;
        texts << QString::fromStdString(_manager.run(i).config().name);
        if (any) {
            texts << plusMinus(s.temperature, 4) << plusMinus(s.energy, 4) << plusMinus(s.pressure, 4)
                  << plusMinus(s.pressureModel, 4) << plusMinus(s.heatCapacity, 2);
            texts << (s.rdfConfigurations > 0 ? QString::number(s.rdfEnergy, 'f', 4) : "")
                  << (s.rdfConfigurations > 0 ? QString::number(s.rdfPressure, 'f', 4) : "");
            texts << (s.acceptance >= 0 ? QString::number(s.acceptance, 'f', 3) : "") << QString::number(s.correlationTime, 'f', 1);
            texts << QString::number(Units::kelvin(s.temperature.value), 'f', 2)
                  << plusMinus({Units::kJPerMol(s.energy.value), Units::kJPerMol(s.energy.error)}, 4)
                  << plusMinus({Units::megapascal(s.pressure.value), Units::megapascal(s.pressure.error)}, 2);
        }
        for (int column = 0; column < _results->columnCount(); ++column) {
            QString text = column < texts.size() ? texts[column] : "";
            if (!_results->item(int(i), column)) _results->setItem(int(i), column, cell(text));
            else _results->item(int(i), column)->setText(text);
        }
    }
}

// ---------------------------------------------------------------- the buttons

void MainWindow::newRun() {
    RunDialog dialog(_manager.factory().methods(), this);
    if (dialog.exec() == QDialog::Accepted) addRun(dialog.config());
}

void MainWindow::addHackathonRuns() {
    addRuns(hackathonSet());
}

void MainWindow::addProcessRuns() {
    addRuns(processSet());
}

void MainWindow::startAll() {
    if (_manager.size() == 0) {
        statusBar()->showMessage("There is nothing to start yet: add runs under ADD.", 8000);
        return;
    }
    _manager.startAll();
    updateTable();
    updateStatus();
}

void MainWindow::pauseOrResume() {
    _paused = !_paused;
    if (_paused) _manager.pauseAll();
    else _manager.resumeAll();
    _pauseAction->setText(_paused ? "RESUME" : "PAUSE");
}

void MainWindow::stopAll() {
    _manager.stopAll();
    updateTable();
    updateStatus();
}

void MainWindow::removeSelected() {
    int row = selectedRun();
    if (row < 0) return;
    waitForSummaries();
    {
        // The table says that the selection has changed while it is taking the
        // row out, and whoever listens would then ask for a run that is no
        // longer there.  So it is kept quiet until table, list of runs and
        // their tracks agree again.
        QSignalBlocker quiet(_table);
        _manager.remove(size_t(row));
        _tracks.erase(_tracks.begin() + row);
        _table->removeRow(row);
        if (_table->rowCount() > 0) _table->selectRow(std::min(row, _table->rowCount() - 1));
    }
    updateStatus();
    updateSeries();
    updateRdf();
    updateAutocorrelation();
    updateProcess();
    updateResults();
}

void MainWindow::openConfig() {
    QString path = QFileDialog::getOpenFileName(this, "Open a configuration", QString(), "Configurations (*.cfg);;All files (*)");
    if (!path.isEmpty()) loadConfigFile(path);
}

void MainWindow::saveConfig() {
    QString path = QFileDialog::getSaveFileName(this, "Save the configuration", "runs.cfg", "Configurations (*.cfg)");
    if (path.isEmpty()) return;
    std::vector<RunConfig> configs;
    for (size_t i = 0; i < _manager.size(); ++i) configs.push_back(_manager.run(i).config());
    try {
        writeConfigFile(path.toStdString(), configs);
    } catch (const std::exception& e) {
        report(e.what());
    }
}

void MainWindow::saveResults() {
    QString folder = QFileDialog::getExistingDirectory(this, "Folder for the results");
    if (!folder.isEmpty()) saveResultsTo(folder);
}

void MainWindow::saveResultsTo(const QString& folder) {
    std::vector<const Run*> runs;
    for (size_t i = 0; i < _manager.size(); ++i) runs.push_back(&_manager.run(i));
    try {
        const size_t written = writeResults(folder.toStdString(), runs).size();
        if (written == 0) {
            statusBar()->showMessage("No run has measured anything yet, so there is nothing to write.", 8000);
            return;
        }
        statusBar()->showMessage(QString("Results of %1 runs written to %2").arg(written).arg(folder), 8000);
    } catch (const std::exception& e) {
        report(e.what());
    }
}
