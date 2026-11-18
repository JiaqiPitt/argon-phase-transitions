// The live view: one simulation that never ends, shown on the stage, and
// steered by hand.
//
// Click or drag on the phase diagram, or move the two sliders, and the system
// is taken there: the thermostat follows at once, the box changes size
// gradually.  The buttons on the left start afresh from one of the three
// states of the handout.  The buttons on the right play a process: the
// system starts from its lattice and is led along a path across a phase
// boundary, while everything on the stage follows.
//
// The row under the buttons has the choices that change what is simulated:
// how many atoms, a pressure to hold instead of a density (the box then
// follows, as in a laboratory), and a Monte Carlo run at the same state whose
// g(r) and energy are shown beside those of the molecular dynamics.  The
// molecular dynamics of this page is coupled to a heat bath (Andersen), so it
// is at the temperature shown and not only brought there.
//
// Whatever happens is kept as a film of the last few minutes.  The slider at
// the bottom goes back through it, "Play" runs it again, "Save film" writes
// it out as an animated GIF and as a file of frames, and "Open film" shows a
// file of frames again.
#ifndef EXPLORER_H
#define EXPLORER_H
#include "Frame.h"
#include "Run.h"
#include "RunConfig.h"
#include "StagePanel.h"
#include <QWidget>
#include <memory>
#include <string>
#include <vector>

class MoleculeViewer;
class Intro;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QHBoxLayout;
class QLabel;
class QProcess;
class QPushButton;
class QSlider;
class QSpinBox;
class QTemporaryDir;
class QTimer;

class Explorer : public QWidget {
    Q_OBJECT

public:
    explicit Explorer(QWidget* parent = nullptr);
    ~Explorer() override;

    // The atoms are drawn by this viewer (made after SoQt::init()) ...
    void setViewer(MoleculeViewer* viewer);
    // ... or, where there is no screen, as pictures made off screen
    void drawOffScreen();

    StagePanel* stage() { return _stage; }
    const Run* run() const { return _run.get(); }
    const std::vector<Frame>& film() const { return _film; }
    bool playing() const { return _playing; }       // a process is being played

    // Start afresh at this state; from the atoms of a final.xyz if a file is named
    void startAt(double density, double temperature, const QString& caption, const QString& file = QString());
    // Start afresh from the atoms an earlier run has left in a final.xyz, at
    // their density and temperature.  False, with the reason in the status
    // line, if the file cannot be used.
    bool startFrom(const QString& file);
    // 256, 500 or 864 atoms from the next start on; starts afresh at once
    void setAtoms(int atoms);
    int atoms() const;
    // Hold a pressure (in MPa) instead of a density: the box follows
    void setPressureHeld(bool held, double megapascal);
    bool pressureHeld() const;
    // A Monte Carlo run at the same state, shown beside the molecular dynamics
    void setAlongside(bool alongside);
    const Run* shadow() const { return _shadow.get(); }
    // Start afresh and play a process (see processNames())
    void play(const std::string& process);
    // Take the system that is running to another state
    void steer(double density, double temperature);
    void setSpeed(double stepsPerSecond);
    void setPaused(bool paused);
    // The film as a file of frames; if the name ends in .gif, as an animated
    // GIF with the frames in a file beside it.  The GIF is made by the animate
    // program, while this one goes on: filmBeingMade() is true until it is done.
    void saveFilm(const QString& path);
    bool filmBeingMade() const;
    // Show a film that was saved before.  The simulation waits meanwhile;
    // "Now" goes back to it.
    bool openFilm(const QString& path);
    // Run the film forwards from where the slider stands
    void setReplaying(bool replaying);
    bool replaying() const { return _replaying; }
    // The frame of the film that the stage shows
    int filmPosition() const;
    // Leave the film and show the simulation as it is at this moment
    void backToNow();
    // Wipe the path off the phase diagram and the charts; it starts again from now
    void clearTrack();
    // The introduction that runs over the page when the window opens
    Intro* intro() { return _intro; }

    // What the timer does thirty times a second
    void tick();

private:
    void buildControls();
    void syncSliders(double density, double temperature);
    static double densityOf(int slider);
    static int sliderOf(double density);

    void steerRun(double density, double temperature);
    void startShadow();

    StagePanel* _stage;
    Intro* _intro = nullptr;
    std::vector<QHBoxLayout*> _rows;   // the bar, then SIMULATION, DISPLAY, RECORD
    QWidget* _advanced;                // the three that are brought out on demand
    QPushButton* _more;
    std::unique_ptr<Run> _run;
    std::unique_ptr<Run> _shadow;      // Monte Carlo at the same state, if asked for
    std::unique_ptr<QTemporaryDir> _scratch;   // where the atoms are handed from one run to the other
    unsigned int _cells = 4;
    std::vector<Frame> _film;
    int _ticks = 0;
    bool _following = true;        // the stage shows the present, not a moment of the film
    bool _replaying = false;       // the film is running forwards
    bool _opened = false;          // the film on the stage comes from a file
    size_t _trackFrom = 0;         // the frame of the film at which the path on the stage begins

    // a process being played: where it starts, where it ends, how long it takes
    bool _playing = false;
    RunConfig _script;
    unsigned long _holdSteps = 0;

    QProcess* _filmMaker = nullptr;   // the animate program at work

    QTimer* _timer;
    QLabel* _status;
    QPushButton* _pause;
    QSlider* _speed;
    QLabel* _speedLabel;
    QComboBox* _colouring;
    QComboBox* _atoms;
    QCheckBox* _hold;
    QDoubleSpinBox* _bar;
    QCheckBox* _alongside;
    QComboBox* _images;
    QSpinBox* _probe;
    QSlider* _temperature;
    QLabel* _temperatureLabel;
    QSlider* _density;
    QLabel* _densityLabel;
    QSlider* _timeline;
    QPushButton* _replay;
    QPushButton* _live;
};

#endif
