// The window that brings configuration, simulation, analysis and
// visualization together.  It has two pages.
//
// "Explore" is the live view (Explorer.h): one simulation that is steered by
// hand across the phase diagram.
//
// "Experiments" is the bench:
//   left    the table of runs with their state and progress
//   right   tabs: time series of the selected run, g(r) of all runs,
//           autocorrelation of the selected run, the selected run on the
//           stage (with the film of a process), the results
//
// The window owns a RunManager.  A timer calls tick() ten times a second: it
// lets the manager start queued runs, copies what the runs have measured since
// the last time, and redraws.  The simulations run in their own threads and
// never wait for the window.
#ifndef MAINWINDOW_H
#define MAINWINDOW_H
#include "Frame.h"
#include "Results.h"
#include "RunConfig.h"
#include "RunManager.h"
#include <QColor>
#include <QMainWindow>
#include <future>
#include <memory>
#include <vector>

class Explorer;
class Intro;
class QAction;
class QLabel;
class QSlider;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTimer;
class QToolBar;
class SeriesPlot;
class StagePanel;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // How the atoms are drawn on the two stages.  With addMoleculeView() by
    // Open Inventor viewers that can be turned with the mouse; SoQt::init()
    // must have been called first.  With drawOffScreen() as pictures made
    // without a screen (macOS), which is what the tests use.  With neither,
    // the stages show their charts and no atoms.
    void addMoleculeView();
    void drawOffScreen();

    RunManager& manager() { return _manager; }
    QTabWidget* pages() const { return _pages; }      // Explore, Experiments
    QTabWidget* tabs() const { return _tabs; }        // the tabs of Experiments
    Explorer* explorer() const { return _explorer; }

    // The introduction to the bench: five steps over its bar, list and tabs.
    // With introductions on, it runs the first time the bench is opened; F1
    // on the bench shows it again.
    Intro* benchIntro() const { return _benchIntro; }
    void setIntroductions(bool on) { _introduce = on; }
    void introduceBenchOnce();   // if introductions are on, the bench is shown and it has not been done yet
    StagePanel* processStage() const { return _processStage; }

    // Adds a run to the table.  Returns false, after telling the user why, if
    // the configuration is not accepted.
    bool addRun(const RunConfig& config);
    void addRuns(const std::vector<RunConfig>& configs);
    bool loadConfigFile(const QString& path);

    int selectedRun() const;       // row in the table, -1 if there are no runs
    void selectRun(int row);

    // Everything the timer does, at once and for all tabs
    void refresh();

    // Writes the same files as argonbatch into a folder
    void saveResultsTo(const QString& folder);

public slots:
    void newRun();
    void addHackathonRuns();
    void addProcessRuns();
    void startAll();
    void pauseOrResume();
    void stopAll();
    void removeSelected();
    void openConfig();
    void saveConfig();
    void saveResults();

private slots:
    void tick();

private:
    // What the window keeps for each run, in the same order as the manager
    struct Track {
        std::vector<Sample> samples;   // copied from the run, a little more at each tick
        std::vector<Frame> frames;     // the same for the frames of a process
        QColor colour;
        Summary summary;
        bool summarized = false;
    };

    void buildToolBar();
    void buildTable();
    void buildTabs();
    void fetch();                  // copy the new samples of every run
    void updateTable();
    void updateStatus();
    void updateSeries();
    void updateRdf();
    void updateAutocorrelation();
    void updateProcess();
    void updateResults();
    void summarizeInBackground();
    void waitForSummaries();
    void report(const QString& problem);

    RunManager _manager;
    std::vector<Track> _tracks;
    std::future<std::vector<Summary>> _summaries;   // being worked out in another thread
    int _ticks = 0;
    bool _paused = false;

    QTabWidget* _pages;
    Explorer* _explorer;
    QToolBar* _bar;
    QTableWidget* _table;
    QTabWidget* _tabs;
    QTimer* _timer;
    QAction* _pauseAction;
    QAction* _startAction = nullptr;
    QAction* _removeAction = nullptr;
    QWidget* _addButton = nullptr;
    QWidget* _fileButton = nullptr;
    Intro* _benchIntro = nullptr;
    bool _introduce = false;        // whether the bench introduces itself when first opened
    bool _introduced = false;
    QSpinBox* _threads;
    QLabel* _status;

    std::unique_ptr<SeriesPlot> _temperaturePlot, _energyPlot, _pressurePlot, _extraPlot, _rdfPlot, _correlationPlot;
    QWidget* _seriesTab;
    QWidget* _rdfTab;
    QWidget* _correlationTab;
    QWidget* _processTab;
    QWidget* _resultsTab;
    QLabel* _seriesLabel;
    QLabel* _correlationLabel;
    QTableWidget* _results;
    StagePanel* _processStage;
    QSlider* _processSlider;
    QLabel* _processLabel;
    bool _processFollows = true;      // the stage shows the newest frame, not one picked with the slider
    bool _viewers = false;
};

#endif
