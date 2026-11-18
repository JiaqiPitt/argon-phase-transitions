// A small chart for the stage: a few curves and a dot for "now", on a dark
// Qat PlotView.  The picture changes many times a second, so the curves are
// plotables that are kept and given new points, not made afresh.
#ifndef CHART_H
#define CHART_H
#include "PlotPane.h"
#include <QColor>
#include <QPointF>
#include <QString>
#include <utility>
#include <vector>

struct PlotCurve;
struct PlotMarker;

class Chart : public PlotPane {
    Q_OBJECT

public:
    struct Series {
        QString name;                  // shown in the key; none if empty
        QColor colour;
        std::vector<QPointF> points;
        double width = 2.2;            // of the line
        bool fading = false;           // the start of the curve drawn fainter than its end
    };
    using Marker = std::pair<QPointF, QColor>;   // a dot for the present moment

    // Without a title the names of the curves take its place
    Chart(const QString& title, const QString& xLabel, const QString& yLabel, QWidget* parent = nullptr);

    void setHeading(const QString& title);

    // Fixed axes.  Without these calls an axis follows the data.
    void setXRange(double low, double high);
    void setYRange(double low, double high);
    // An axis that follows the data never shows less than this
    void setSmallestSpan(double x, double y);

    // Replaces what is drawn
    void plot(const std::vector<Series>& series, const std::vector<Marker>& markers = {});

    // What is drawn now, for whoever wants to check it
    const std::vector<Series>& series() const { return _series; }

private:
    void fit(double& x0, double& x1, double& y0, double& y1) const;

    QString _heading;
    std::vector<Series> _series;
    std::vector<PlotCurve*> _curves;
    std::vector<PlotMarker*> _markers;
    bool _fixedX = false, _fixedY = false;
    double _fx0 = 0, _fx1 = 1, _fy0 = 0, _fy1 = 1;
    double _spanX = 0, _spanY = 0;
};

#endif
