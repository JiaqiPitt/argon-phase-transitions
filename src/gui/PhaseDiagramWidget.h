// The phase diagram of the Lennard-Jones system, density across and
// temperature up, with the regions coloured and named, and on it the paths of
// the systems being simulated.  Clicking or dragging picks a state.
//
// A second pair of scales gives the same in the units of argon: kelvin on the
// right, kilograms per cubic metre on top.
//
// It is a Qat PlotView: the regions, lines, names and paths are plotables.
#ifndef PHASEDIAGRAMWIDGET_H
#define PHASEDIAGRAMWIDGET_H
#include "PlotPane.h"
#include <vector>

struct PlotCurve;
struct PlotLabel;
struct PlotMarker;

class PhaseDiagramWidget : public PlotPane {
    Q_OBJECT

public:
    // One system: where it has been, and (the end of the path) where it is
    struct Track {
        QString name;
        QColor colour;
        std::vector<QPointF> path;   // (density, temperature)
        bool bright = true;          // drawn in full; otherwise small, in the background
    };

    explicit PhaseDiagramWidget(QWidget* parent = nullptr);

    void setTracks(const std::vector<Track>& tracks);
    const std::vector<Track>& tracks() const { return _tracks; }
    // Where the system is being sent, drawn as a ring
    void setTarget(double density, double temperature);
    void clearTarget();
    bool hasTarget() const;
    // Whether a click picks a state
    void setInteractive(bool interactive);

    static constexpr double DENSITY_MAX = 1.2;
    static constexpr double TEMPERATURE_MIN = 0.3;
    static constexpr double TEMPERATURE_MAX = 2.1;
    static constexpr double DENSITY_MIN = 0.003;      // the thinnest gas that can be picked

signals:
    void picked(double density, double temperature);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void drawPicture();
    void fitWords();

    std::vector<Track> _tracks;
    PlotMarker* _target = nullptr;
    std::vector<PlotCurve*> _paths;
    std::vector<PlotMarker*> _heads;
    std::vector<PlotLabel*> _names;
    PlotLabel* _gas = nullptr;
    std::vector<PlotLabel*> _large, _small, _details;   // the words of the picture, by size
    std::vector<PlotLabel*> _top;                       // the numbers of the scale along the top
};

#endif
