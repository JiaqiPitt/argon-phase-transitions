#include "Chart.h"
#include "Plotables.h"
#include "Theme.h"
#include <algorithm>
#include <cmath>

namespace {

const char* const DASH = "\xe2\x80\x94 ";   // a long dash and a space, in UTF-8

}   // namespace

Chart::Chart(const QString& title, const QString& xLabel, const QString& yLabel, QWidget* parent)
    : PlotPane(Look::DARK, parent), _heading(title) {
    setTitle(title);
    setLabels(xLabel, yLabel);
}

void Chart::setHeading(const QString& title) {
    _heading = title;
    if (!title.isEmpty()) setTitle(title);
}

void Chart::setXRange(double low, double high) {
    _fixedX = true;
    _fx0 = low;
    _fx1 = high;
}

void Chart::setYRange(double low, double high) {
    _fixedY = true;
    _fy0 = low;
    _fy1 = high;
}

void Chart::setSmallestSpan(double x, double y) {
    _spanX = x;
    _spanY = y;
}

// The axes that are not fixed follow the data, with a margin
void Chart::fit(double& x0, double& x1, double& y0, double& y1) const {
    double lowX = 1e300, highX = -1e300, lowY = 1e300, highY = -1e300;
    for (const Series& s : _series)
        for (const QPointF& p : s.points) {
            if (!std::isfinite(p.x()) || !std::isfinite(p.y())) continue;
            lowX = std::min(lowX, p.x());
            highX = std::max(highX, p.x());
            lowY = std::min(lowY, p.y());
            highY = std::max(highY, p.y());
        }
    auto widen = [](double& low, double& high, double smallest) {
        const double middle = 0.5 * (low + high);
        double span = std::max(high - low, smallest);
        if (span <= 0) span = std::max(1e-6, 0.1 * std::fabs(middle));
        low = middle - 0.56 * span;
        high = middle + 0.56 * span;
    };
    x0 = xLow();
    x1 = xHigh();
    y0 = yLow();
    y1 = yHigh();
    if (_fixedX) {
        x0 = _fx0;
        x1 = _fx1;
    } else if (lowX <= highX) {
        widen(lowX, highX, _spanX);
        x0 = lowX;
        x1 = highX;
    }
    if (_fixedY) {
        y0 = _fy0;
        y1 = _fy1;
    } else if (lowY <= highY) {
        widen(lowY, highY, _spanY);
        y0 = lowY;
        y1 = highY;
    }
}

void Chart::plot(const std::vector<Series>& series, const std::vector<Marker>& markers) {
    _series = series;

    // plotables are added when more are needed and never taken away: one that
    // is not needed has no points and draws nothing
    while (_curves.size() < series.size()) _curves.push_back(keep(std::make_unique<PlotCurve>()));
    while (_markers.size() < markers.size()) {
        _markers.push_back(keep(std::make_unique<PlotMarker>()));
        _markers.back()->shape = PlotMarker::Shape::BEACON;
        _markers.back()->size = 9 * UNIT;
    }
    for (size_t i = 0; i < _curves.size(); ++i) {
        if (i >= series.size()) {
            _curves[i]->points.clear();
            continue;
        }
        _curves[i]->points = series[i].points;
        _curves[i]->pen = QPen(series[i].colour, series[i].width * UNIT, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        _curves[i]->fading = series[i].fading;
    }
    for (size_t i = 0; i < _markers.size(); ++i) {
        _markers[i]->shown = i < markers.size();
        if (!_markers[i]->shown) continue;
        _markers[i]->at = markers[i].first;
        _markers[i]->colour = markers[i].second;
    }

    // without a title, the names of the curves in their colours
    if (_heading.isEmpty()) {
        std::vector<std::pair<QString, QColor>> key;
        for (const Series& s : series)
            if (!s.name.isEmpty()) key.push_back({QString::fromUtf8(key.empty() ? DASH : "    ") + (key.empty() ? "" : QString::fromUtf8(DASH)) + s.name, s.colour});
        setTitle(key);
    }

    double x0, x1, y0, y1;
    fit(x0, x1, y0, y1);
    if (!setRange(x0, x1, y0, y1)) redraw();
}
