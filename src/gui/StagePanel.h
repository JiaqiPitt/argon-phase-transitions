// The stage: one moment of a simulation shown from every side at once.
//
//   +----------------------+-----------------+-----------------+
//   |                      |  phase diagram  |      g(r)       |
//   |        atoms         |  with the path  |    right now    |
//   |                      +-----------------+-----------------+
//   |                      | energy along    | order and       |
//   |  colour scale        | the path        | neighbours      |
//   +----------------------+-----------------+-----------------+
//   | temperature | density | pressure | equilibrium phase | observed structure |
//   +----------------------------------------------------------+
//
// The panel does not run anything.  It is handed frames: the live view gives
// it the newest frame of a run thirty times a second, a replay gives it frame
// after frame of a recording.  The same panel is drawn into pictures to make a
// film.  The four plots are Qat PlotViews (Chart, PhaseDiagramWidget).
#ifndef STAGEPANEL_H
#define STAGEPANEL_H
#include "AtomColours.h"
#include "Frame.h"
#include "PhaseDiagramWidget.h"
#include <QImage>
#include <QWidget>
#include <memory>
#include <vector>

class Chart;
class MoleculeScene;
class MoleculeViewer;
class OffscreenRenderer;
class QLabel;
class QStackedLayout;

class StagePanel : public QWidget {
    Q_OBJECT

public:
    explicit StagePanel(QWidget* parent = nullptr);
    ~StagePanel() override;

    // The atoms are shown either by a live Open Inventor viewer, which can be
    // turned with the mouse, or as pictures that the panel draws itself
    // without a screen (macOS only), seen from a camera set with setCamera().
    void setViewer(MoleculeViewer* viewer);
    void drawOffScreen();
    void setCamera(double azimuth, double elevation);
    bool hasViewer() const { return _viewer != nullptr; }

    void setColouring(Colouring colouring);
    Colouring colouring() const { return _colouring; }

    // The line of text above the atoms
    void setCaption(const QString& caption);
    QString caption() const;

    // Begin a new picture of the atoms: the scale is that of the box shown
    // next (see MoleculeScene::setReferenceLength).  For a new simulation.
    void newScale();
    // Draw the periodic images of the box round it: so many boxes a side,
    // 1 for the box alone (MoleculeScene::setImages)
    void setImages(int boxesASide);
    // The probe: one atom singled out (its number, from 0; -1 for none).  It
    // is highlighted, the way it has come is traced, and a line under the
    // atoms gives its position, speed, coordination and displacement.  A
    // double click on an atom in the picture probes it and is announced by
    // probed(); a double click on nothing lets go.
    void setProbe(int atom);
    // Whether the pressure is being held back: too soon after a start or a jump of the temperature
    bool settling() const { return _settling; }
    int probe() const { return _probe; }
    // Whether the way the system has come is drawn on the phase diagram, or only
    // where it is now.  (A process is a path; a state picked by hand is a point.)
    void setTrackShown(bool shown);
    bool trackShown() const { return _trackShown; }
    // The charts beside the phase diagram (g(r), energy, order): shown, or put away
    // so that the diagram stands alone.  They are kept up to date either way.
    void setChartsShown(bool shown);
    bool chartsShown() const { return _chartsShown; }
    // The length of the white scale bar in the picture, in nanometres (0 before there are atoms)
    double scaleBar() const;
    // Whether the column invites a double click (not in a film)
    void setProbeOffered(bool offered);
    const std::vector<Eigen::Vector3d>& trail() const { return _trail; }
    QWidget* pictureWidget() const;
    QWidget* probeColumn() const;     // the column of the probed atom, with RELEASE under its values
    QRectF releaseArea() const;       // where RELEASE is in that column, once it has been drawn   // the picture drawn off screen, where there is no 3D view
    // The same double click, at a place in the picture drawn off screen
    // (fractions of its width and height from the top left); for the tests
    int pickInPicture(double across, double down);

    // Let the atoms stand back, drawn at a quarter of their brightness
    void setAtomsDimmed(bool dimmed);
    bool atomsDimmed() const { return _dimmed; }

    // The path through the phase diagram and along the two lower charts
    void clearPath();
    void addToPath(const Frame& frame);
    // from frame `from` up to and including frame `upTo`
    void setPath(const std::vector<Frame>& frames, size_t upTo, size_t from = 0);

    // A second system at the same state, Monte Carlo next to molecular
    // dynamics: its g(r) is drawn over the first, and its potential energy is
    // shown beside it.  Hand it over before showFrame().
    void setCompanion(const Frame& frame);
    void clearCompanion();
    bool hasCompanion() const { return _hasCompanion; }

    // The moment to show
    void showFrame(const Frame& frame);

    // Other systems to mark on the phase diagram, small, behind the path
    void setOthers(const std::vector<PhaseDiagramWidget::Track>& others);

    PhaseDiagramWidget* diagram() { return _diagram; }
    // Where the atoms and the strip of readings are, in the panel's coordinates
    QRect atomsArea() const;
    QRect readingsArea() const;

    // The structure seen in the atoms of a frame: crystalline, dense and disordered, ...
    static QString describe(const Frame& frame);

    // What the other atoms do to one atom of a frame: the force on it (epsilon
    // / sigma) and its energy of interaction with all of them (epsilon), the
    // sum of the Lennard-Jones pair energies to the nearest images within the
    // cutoff plus the part beyond for an even spread of atoms.  Every pair is
    // counted here for both of its atoms, so the mean of this energy over the
    // atoms is twice the potential energy per atom.
    struct Felt {
        Eigen::Vector3d force = Eigen::Vector3d::Zero();
        double energy = 0;
    };
    static Felt felt(const Frame& frame, size_t atom, double cutoff = 3.0);

signals:
    void probed(int atom);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Point {
        double temperature, density, potential, pressure, order, neighbours, wanted;
        unsigned long step = 0;
    };
    class Readouts;
    class ColourScale;
    class ProbeLine;
    void followProbe(const Frame& frame);

    void redrawPath();
    void drawAtoms(const Frame& frame);

    MoleculeViewer* _viewer = nullptr;
    std::unique_ptr<MoleculeScene> _scene;          // for pictures without a screen
    std::unique_ptr<OffscreenRenderer> _renderer;
    double _azimuth = 32.0, _elevation = 22.0;
    QLabel* _picture;
    QStackedLayout* _atoms;
    QLabel* _caption;
    int _images = 1;
    bool _dimmed = false;
    int _probe = -1;
    ProbeLine* _probeLine;
    std::vector<Eigen::Vector3d> _trail;      // where the probed atom has been, oldest first
    unsigned long _trailStep = 0;             // the step of the last place in it
    bool _trailBegun = false;
    QString _title;             // the caption as it was given; it is shown in capitals
    ColourScale* _scale;
    PhaseDiagramWidget* _diagram;
    Chart* _structure;
    Chart* _energy;
    Chart* _order;
    Readouts* _readouts;
    Colouring _colouring = Colouring::SPEED;
    std::vector<Point> _path;
    std::vector<PhaseDiagramWidget::Track> _others;
    double _pressure = 0;       // smoothed for the readout
    bool _chartsShown = true;
    bool _trackShown = true;
    bool _settling = false;     // too soon after a start or a jump for a mean to be worth showing
    double _scatter = 0;        // how far single moments lie from that mean
    struct Beside {
        unsigned long step;
        double wanted, density, potential;
    };
    bool _hasCompanion = false;
    Frame _companion;
    std::vector<Beside> _beside;   // the last moments of the companion
};

#endif
