#include "SeriesPlot.h"
#include "PlotPane.h"
#include "Plotables.h"
#include "QatPlotWidgets/PlotView.h"
#include "QatPlotting/PlotKey.h"
#include "QatPlotting/PlotProfile.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

SeriesPlot::SeriesPlot(const std::string& title, const std::string& xLabel, const std::string& yLabel, PlotPane::Look look) : _look(look) {
    _pane = new PlotPane(look);
    _pane->setMinimumSize(300, 220);
    setTitle(title);
    setLabels(xLabel, yLabel);
}

SeriesPlot::~SeriesPlot() {
    clear();
    if (_pane && !_pane->parent()) delete _pane;   // otherwise its parent widget deletes it, or has done so
}

PlotView* SeriesPlot::view() {
    return _pane ? _pane->view() : nullptr;
}

void SeriesPlot::setTitle(const std::string& title) {
    _title = title;
    if (_pane) _pane->setTitle(QString::fromStdString(title));
}

void SeriesPlot::setLabels(const std::string& xLabel, const std::string& yLabel) {
    if (_pane) _pane->setLabels(QString::fromStdString(xLabel), QString::fromStdString(yLabel));
}

void SeriesPlot::limitY(double lowest, double highest) {
    _limited = true;
    _lowest = lowest;
    _highest = highest;
}

void SeriesPlot::setLogX(bool logarithmic) {
    _logX = logarithmic;
}

void SeriesPlot::setKeyPosition(double across, double up) {
    _keyAcross = across;
    _keyUp = up;
}

void SeriesPlot::clear() {
    if (_pane) view()->clear();
    for (PlotProfile* profile : _profiles) delete profile;
    _profiles.clear();
    for (PlotCurve* line : _lines) delete line;
    _lines.clear();
    delete _key;
    _key = nullptr;
}

QString SeriesPlot::sample(Qt::PenStyle style) {
    switch (style) {
    case Qt::DashLine: return QString::fromUtf8("\xe2\x80\x93 \xe2\x80\x93 \xe2\x80\x93");                      // dashes
    case Qt::DotLine: return QString::fromUtf8("\xc2\xb7 \xc2\xb7 \xc2\xb7 \xc2\xb7");                           // dots
    case Qt::DashDotLine: return QString::fromUtf8("\xe2\x80\x93 \xc2\xb7 \xe2\x80\x93");                        // dash, dot
    case Qt::DashDotDotLine: return QString::fromUtf8("\xe2\x80\x93 \xc2\xb7 \xc2\xb7 \xe2\x80\x93");          // dash, dot, dot
    default: break;
    }
    return QString::fromUtf8("\xe2\x80\x94\xe2\x80\x94\xe2\x80\x94");                                           // one stroke
}

size_t SeriesPlot::stride(size_t points, size_t most) {
    return points <= most ? 1 : (points + most - 1) / most;
}

void SeriesPlot::show(const std::vector<Curve>& curves) {
    if (!_pane) return;   // the window it was in is gone
    clear();

    // fit the axes
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for (const Curve& curve : curves)
        for (const QPointF& p : curve.points) {
            if (!std::isfinite(p.x()) || !std::isfinite(p.y())) continue;
            x0 = std::min(x0, p.x());
            x1 = std::max(x1, p.x());
            y0 = std::min(y0, p.y());
            y1 = std::max(y1, p.y());
        }
    if (x0 > x1) {
        x0 = y0 = 0;
        x1 = y1 = 1;
    }
    if (_limited) {
        y0 = std::max(y0, _lowest);
        y1 = std::min(y1, _highest);
        if (y0 > y1) {
            y0 = _lowest;
            y1 = _highest;
        }
    }
    if (x1 - x0 < 1e-12) x1 = x0 + 1;
    double margin = 0.08 * (y1 - y0);
    if (margin < 1e-9 * std::max(1.0, std::fabs(y0))) margin = 0.01 * std::max(1.0, std::fabs(y0));
    y0 -= margin;
    y1 += margin;
    PlotView* plot = view();
    if (_logX) {
        if (x0 <= 0) throw std::invalid_argument("a logarithmic axis needs positive numbers");
        x0 /= 1.25;   // room at both ends, as wide on a logarithmic axis
        x1 *= 1.25;
    } else if (plot->isLogX()) {
        plot->setLogX(false);
    }
    if (_look == PlotPane::Look::DARK) _pane->setRange(x0, x1, y0, y1);   // the pane numbers the axes of a dark plot itself
    else plot->setRect(PRectF(x0, x1, y0, y1));
    if (_logX && !plot->isLogX()) plot->setLogX(true);   // after the axis has become positive

    bool named = false;
    for (const Curve& curve : curves) {
        // every curve has a profile, which gives the key its colour; the
        // profile of a line has no points
        PlotProfile* profile = new PlotProfile;
        PlotProfile::Properties prop;
        prop.pen.setStyle(Qt::NoPen);
        prop.brush.setStyle(Qt::SolidPattern);
        prop.brush.setColor(curve.colour);
        prop.symbolSize = int((curve.line ? 5 : 3.5) * PlotPane::UNIT);
        profile->setProperties(prop);
        if (curve.line && !_logX) {
            PlotCurve* line = new PlotCurve;
            line->points = curve.points;
            // a line with gaps has flat ends, or the round caps would fill the gaps
            line->pen = QPen(curve.colour, 1.6 * PlotPane::UNIT, curve.style, curve.style == Qt::SolidLine ? Qt::RoundCap : Qt::FlatCap, Qt::RoundJoin);
            // Qt's own dashes are short for a curve this fine; longer ones are told apart at a glance
            // (lengths in widths of the pen: stroke, gap, stroke, gap, ...)
            switch (curve.style) {
            case Qt::DashLine: line->pen.setDashPattern({7, 4}); break;
            case Qt::DotLine: line->pen.setDashPattern({1.3, 3}); break;
            case Qt::DashDotLine: line->pen.setDashPattern({9, 3, 1.3, 3}); break;
            case Qt::DashDotDotLine: line->pen.setDashPattern({9, 3, 1.3, 3, 1.3, 3}); break;
            default: break;
            }
            plot->add(line);
            _lines.push_back(line);
        } else {
            for (const QPointF& p : curve.points)
                if (std::isfinite(p.x()) && std::isfinite(p.y()) && p.y() >= y0 && p.y() <= y1) profile->addPoint(p.x(), p.y());
        }
        plot->add(profile);
        _profiles.push_back(profile);
        if (!curve.name.empty()) named = true;
    }
    if (named && _look == PlotPane::Look::DARK) {
        // the names after the title, each in the colour of its curve
        std::vector<std::pair<QString, QColor>> words = {{QString::fromStdString(_title), QColor(118, 126, 140)}};
        for (const Curve& curve : curves)
            if (!curve.name.empty())
                words.push_back({"     " + (curve.line ? sample(curve.style) + "  " : QString()) + QString::fromStdString(curve.name), curve.colour});
        _pane->setTitle(words);
    } else if (named) {
        const double keyX = _logX ? x0 * std::pow(x1 / x0, _keyAcross) : x0 + _keyAcross * (x1 - x0);
        _key = new PlotKey(keyX, y0 + _keyUp * (y1 - y0));
        for (size_t i = 0; i < curves.size(); ++i)
            if (!curves[i].name.empty()) _key->add(_profiles[i], curves[i].name);
        _key->setFont(PlotPane::font(10));
        plot->add(_key);
    }
    plot->recreate();
}
