// A Qat plot of a few curves, with a key and the axes fitted to them each time
// they are shown: for data that keeps growing, and for a quick look at data
// read back from files.  Points are a PlotProfile, lines a PlotCurve, the key
// a PlotKey, all in a PlotView.
//
//   SeriesPlot plot("Pressure", "t (t0)", "P*");
//   plot.show({{"liquid", Qt::blue, points}, {"fit", Qt::red, more, true}});
//   layout->addWidget(plot.pane());
#ifndef SERIESPLOT_H
#define SERIESPLOT_H
#include <QColor>
#include <QPointF>
#include "PlotPane.h"
#include <QPointer>
#include <string>
#include <vector>

class PlotKey;
class PlotProfile;
class PlotView;
struct PlotCurve;

struct Curve {
    std::string name;             // for the key; no entry if empty
    QColor colour;
    std::vector<QPointF> points;
    bool line = false;            // joined by a line; otherwise dots
    Qt::PenStyle style = Qt::SolidLine;   // of that line: curves of one colour are told apart by it
};

class SeriesPlot {
public:
    // On paper the curves get a key inside the plot (Qat's PlotKey).  In the
    // dark look of the window their names follow the title, in their colours.
    SeriesPlot(const std::string& title, const std::string& xLabel, const std::string& yLabel, PlotPane::Look look = PlotPane::Look::PAPER);
    ~SeriesPlot();
    SeriesPlot(const SeriesPlot&) = delete;
    SeriesPlot& operator=(const SeriesPlot&) = delete;

    // The widget to put into a window, and the Qat view inside it.  A window
    // that the pane has been put into deletes it; the plot may live longer
    // than that, or shorter.
    PlotPane* pane() { return _pane; }
    PlotView* view();

    void setTitle(const std::string& title);
    void setLabels(const std::string& xLabel, const std::string& yLabel);

    // Keep the y axis inside these limits even if some points lie outside
    void limitY(double lowest, double highest);
    // A logarithmic x axis: every x has to be positive, and lines are not drawn
    void setLogX(bool logarithmic);
    // Where the key starts, as fractions of the plot from the left and from the bottom
    void setKeyPosition(double across, double up);

    // Replaces everything that is drawn
    void show(const std::vector<Curve>& curves);

    // A few strokes that look like a line of this style, to stand before a name in the key
    static QString sample(Qt::PenStyle style);

    // Every stride-th point of a long series, so that at most `most` are drawn
    static size_t stride(size_t points, size_t most = 700);

private:
    void clear();

    QPointer<PlotPane> _pane;
    std::vector<PlotProfile*> _profiles;
    std::vector<PlotCurve*> _lines;
    PlotKey* _key = nullptr;
    PlotPane::Look _look;
    std::string _title;
    bool _limited = false, _logX = false;
    double _lowest = 0, _highest = 0;
    double _keyAcross = 0.62, _keyUp = 0.96;
};

#endif
