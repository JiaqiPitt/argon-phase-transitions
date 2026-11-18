#include "PhaseDiagramWidget.h"
#include "PhaseDiagram.h"
#include "Plotables.h"
#include "QatPlotting/AbsPlotter.h"
#include "Theme.h"
#include "Units.h"
#include <QGraphicsItemGroup>
#include <QGraphicsLineItem>
#include <QGraphicsScene>
#include <algorithm>
#include <cmath>

namespace {

const double KG_PER_M3 = 1680.3;   // argon: rho* = 1 is 1680 kg/m^3
const QColor LINE(214, 220, 230), BRIGHT(236, 239, 244), DIM(118, 126, 140);

// Short marks outside the frame where the scales in the units of argon have
// their numbers: kelvin up the right side, kg/m^3 along the top
struct ArgonMarks : public Plotable {
    std::vector<double> temperatures, densities;
    QRectF hint{0, 0, 1, 1};

    const QRectF& rectHint() const override { return hint; }
    void describeYourselfTo(AbsPlotter* plotter) const override {
        const QTransform m = plotter->matrix(), inverse = m.inverted();
        const QRectF box = m.mapRect(*plotter->qrect());
        const double length = 4 * PlotPane::UNIT;
        auto mark = [&](const QLineF& line) {
            QGraphicsLineItem* item = new QGraphicsLineItem(line);
            item->setPen(QPen(Theme::FAINT, 0));
            item->setTransform(inverse);
            plotter->scene()->addItem(item);
            plotter->group()->addToGroup(item);
        };
        for (double temperature : temperatures) {
            const double y = m.map(QPointF(0, temperature)).y();
            mark(QLineF(box.right(), y, box.right() + length, y));
        }
        for (double density : densities) {
            const double x = m.map(QPointF(density, 0)).x();
            mark(QLineF(x, box.top(), x, box.top() - length));
        }
    }
};

}   // namespace

PhaseDiagramWidget::PhaseDiagramWidget(QWidget* parent) : PlotPane(Look::DARK, parent) {
    setTitle("Phase diagram");
    setLabels("density  rho*", "temperature  T*");
    setRange(0.0, DENSITY_MAX, TEMPERATURE_MIN, TEMPERATURE_MAX);
    drawPicture();
    fitWords();
    redraw();
    connect(this, &PlotPane::pointed, this, [this](double density, double temperature) {
        emit picked(std::clamp(density, DENSITY_MIN, DENSITY_MAX), std::clamp(temperature, TEMPERATURE_MIN, TEMPERATURE_MAX));
    });
}

// Everything that does not change: regions, lines, names, the states of the
// handout, the scales in the units of argon
void PhaseDiagramWidget::drawPicture() {
    using namespace PhaseDiagram;
    const double T0 = TEMPERATURE_MIN, T1 = TEMPERATURE_MAX, Tt = TRIPLE_TEMPERATURE, Tc = CRITICAL_TEMPERATURE;
    const Line gas = gasLine(), liquid = liquidLine(), freezing = freezingLine(T1), melting = meltingLine(T1),
               sublimation = sublimationLine(T0);
    auto along = [](std::vector<QPointF>& corners, const Line& line, bool backwards = false) {
        if (!backwards)
            for (const auto& point : line) corners.push_back(QPointF(point.first, point.second));
        else
            for (auto point = line.rbegin(); point != line.rend(); ++point) corners.push_back(QPointF(point->first, point->second));
    };
    auto region = [this](const std::vector<QPointF>& corners, const QColor& colour) {
        auto r = std::make_unique<PlotRegion>();
        r->corners = corners;
        r->brush = colour;
        return keep(std::move(r));
    };

    // solid and gas together: under the triple line, left of the crystal
    std::vector<QPointF> c = {QPointF(0, T0)};
    along(c, sublimation, true);
    c.push_back(QPointF(0, Tt));
    region(c, Theme::TWO_PHASES);

    // solid
    c.clear();
    along(c, sublimation, true);
    along(c, melting);
    c.push_back(QPointF(DENSITY_MAX, T1));
    c.push_back(QPointF(DENSITY_MAX, T0));
    region(c, Theme::SOLID);

    // solid and liquid together: between the freezing and the melting line
    c.clear();
    along(c, freezing);
    along(c, melting, true);
    region(c, Theme::TWO_PHASES);

    // liquid and gas together: under the dome
    c.clear();
    along(c, gas);
    along(c, liquid);
    region(c, Theme::TWO_PHASES);

    // gas
    c = {QPointF(0, Tt)};
    along(c, gas);
    c.push_back(QPointF(0, Tc));
    region(c, Theme::GAS);

    // liquid
    c.clear();
    along(c, liquid, true);
    c.push_back(QPointF(freezingDensity(Tc), Tc));
    for (auto point = freezing.rbegin(); point != freezing.rend(); ++point)
        if (point->second <= Tc) c.push_back(QPointF(point->first, point->second));
    region(c, Theme::LIQUID);

    // above the critical point there is one fluid: gas on the left turns into
    // liquid on the right without a line being crossed
    c = {QPointF(0, Tc), QPointF(freezingDensity(Tc), Tc)};
    for (const auto& point : freezing)
        if (point.second > Tc) c.push_back(QPointF(point.first, point.second));
    c.push_back(QPointF(0, T1));
    region(c, Theme::FLUID)->blend = {{0.0, Theme::GAS}, {0.45, Theme::FLUID}, {0.9, Theme::LIQUID}};

    // the lines
    auto stroke = [this](const Line& line, const QPen& pen) {
        auto curve = std::make_unique<PlotCurve>();
        for (const auto& point : line) curve->points.push_back(QPointF(point.first, point.second));
        curve->pen = pen;
        keep(std::move(curve));
    };
    const QPen solid(LINE, 1.0 * UNIT, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    for (const Line& line : {gas, liquid, freezing, melting, sublimation}) stroke(line, solid);
    stroke({{gasDensity(Tt), Tt}, {meltingDensity(Tt), Tt}}, QPen(LINE, 0.8 * UNIT, Qt::DashLine));   // the triple line

    auto marker = [this](double density, double temperature, PlotMarker::Shape shape, double size, const QColor& colour) {
        auto m = std::make_unique<PlotMarker>();
        m->at = QPointF(density, temperature);
        m->shape = shape;
        m->size = size * UNIT;
        m->colour = colour;
        return keep(std::move(m));
    };
    auto word = [this](double density, double temperature, const QString& text, const QColor& colour, std::vector<PlotLabel*>& group) {
        auto label = std::make_unique<PlotLabel>();
        label->at = QPointF(density, temperature);
        label->text = text;
        label->colour = colour;
        group.push_back(keep(std::move(label)));
        return group.back();
    };

    marker(CRITICAL_DENSITY, Tc, PlotMarker::Shape::DOT, 7, LINE);

    // names
    // every name in one size and inside its own region.  Gas and liquid are narrow
    // strips beside the dome, so their names stand where the strips are widest
    // that still leaves the word clear of the lines.
    word(0.785, 1.09, "LIQUID", BRIGHT, _small);
    word(1.185, 0.86, "SOLID", BRIGHT, _small)->anchor = Qt::AlignRight;   // from the edge, so that a narrow diagram does not cut it
    word(0.42, 1.72, "SUPERCRITICAL FLUID", BRIGHT, _small);
    _gas = word(0.012, 1.215, "GAS", BRIGHT, _small);
    _gas->anchor = Qt::AlignLeft;
    word(0.42, 0.90, "LIQUID + GAS", DIM, _small);
    word(0.45, 0.49, "SOLID + GAS", DIM, _small);
    word(CRITICAL_DENSITY, Tc, "CRITICAL POINT", DIM, _details)->offset = QPointF(0, -14 * UNIT);

    // the three states of the handout
    for (const StatePoint& state : STATE_POINTS) {
        const double density = std::max(state.density, 0.012);
        marker(density, state.temperature, PlotMarker::Shape::DIAMOND, 10, Theme::BACKGROUND);
        PlotLabel* label = word(density, state.temperature, QString("%1 K").arg(state.kelvin, 0, 'f', 0), DIM, _details);
        if (state.density < 0.1) {
            label->anchor = Qt::AlignLeft;
            label->offset = QPointF(8 * UNIT, -12 * UNIT);
        } else {
            label->offset = QPointF(0, 14 * UNIT);
        }
    }

    // the same axes in the units of argon
    auto marks = std::make_unique<ArgonMarks>();
    auto outside = [this](double density, double temperature, const QString& text, Qt::Alignment anchor, const QPointF& offset) {
        auto label = std::make_unique<PlotLabel>();
        label->at = QPointF(density, temperature);
        label->text = text;
        label->colour = Theme::FAINT;
        label->font = font(9);
        label->anchor = anchor;
        label->offset = offset * UNIT;
        label->inside = false;
        return keep(std::move(label));
    };
    for (double kelvin = 50; kelvin <= 250; kelvin += 50) {
        const double temperature = kelvin / Units::TEMPERATURE_KELVIN;
        if (temperature < T0 || temperature > T1) continue;
        marks->temperatures.push_back(temperature);
        outside(DENSITY_MAX, temperature, QString("%1 K").arg(kelvin, 0, 'f', 0), Qt::AlignLeft, QPointF(6, 0));
    }
    for (double kilograms = 500; kilograms <= 2000; kilograms += 500) {
        const double density = kilograms / KG_PER_M3;
        if (density > DENSITY_MAX) continue;
        marks->densities.push_back(density);
        // the last number would run into the unit at the end of the scale: its mark stands without one
        if (kilograms < 2000) _top.push_back(outside(density, T1, QString::number(kilograms, 'f', 0), Qt::AlignHCenter | Qt::AlignBottom, QPointF(0, -5)));
    }
    outside(DENSITY_MAX, T1, QString::fromUtf8("kg/m\xc2\xb3"), Qt::AlignRight | Qt::AlignBottom, QPointF(0, -5));
    keep(std::move(marks));

    // where the system is being sent; the paths come after it, on top
    _target = marker(0, 0, PlotMarker::Shape::RING, 16, Theme::WHITE);
    _target->shown = false;
}

// A small diagram gets smaller and fewer words
void PhaseDiagramWidget::fitWords() {
    const QRectF area = plotArea();
    const bool roomy = area.width() > 220;
    // a number of the scale along the top gives way where the title is
    for (PlotLabel* label : _top) label->shown = toPlace(label->at.x(), label->at.y()).x() - 16 > area.left() + titleWidth() + 6;
    auto spaced = [](double points) {
        QFont f = font(points);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 0.12 * points * UNIT);
        return f;
    };
    const bool wide = area.width() > 460;   // the diagram standing alone: its words grow with it
    for (PlotLabel* label : _large) label->font = spaced(wide ? 12.5 : roomy ? 9.5 : 8);
    for (PlotLabel* label : _small) label->font = spaced(wide ? 11.5 : roomy ? 8.5 : 7.5);
    // the gas is a narrow strip beside the dome: where its name does not fit
    // across, it is written downwards, one letter under the other
    {
        const QFontMetricsF metrics(_gas->font);
        const double wide = metrics.horizontalAdvance("GAS") / UNIT, tall = metrics.height() / UNIT;
        const double perPixel = (yHigh() - yLow()) / std::max(1.0, area.height());   // temperature per pixel
        const double lowest = 1.215 - 0.5 * tall * perPixel;
        const double room = toPlace(PhaseDiagram::gasDensity(lowest), lowest).x() - toPlace(0.012, lowest).x() - 4;
        const bool across = wide <= room;
        _gas->text = across ? "GAS" : "G\nA\nS";
        _gas->at = QPointF(across ? 0.012 : 0.008, across ? 1.215 : 1.17);
    }
    for (PlotLabel* label : _details) {
        label->font = spaced(wide ? 9.5 : 7.5);
        label->shown = roomy;
    }
    for (size_t i = 0; i < _names.size(); ++i) _names[i]->shown = roomy && i < _tracks.size() && !_tracks[i].name.isEmpty();
}

void PhaseDiagramWidget::resizeEvent(QResizeEvent* event) {
    PlotPane::resizeEvent(event);
    fitWords();
    redraw();
}

void PhaseDiagramWidget::setTracks(const std::vector<Track>& tracks) {
    _tracks = tracks;
    while (_paths.size() < tracks.size()) {
        _paths.push_back(keep(std::make_unique<PlotCurve>()));
        _heads.push_back(keep(std::make_unique<PlotMarker>()));
        _names.push_back(keep(std::make_unique<PlotLabel>()));
        _paths.back()->fading = true;
        _names.back()->anchor = Qt::AlignLeft;
        _names.back()->offset = QPointF(9 * UNIT, -12 * UNIT);
    }
    for (size_t i = 0; i < _paths.size(); ++i) {
        const bool used = i < tracks.size() && !tracks[i].path.empty();
        _heads[i]->shown = used;
        _names[i]->text.clear();
        _paths[i]->points.clear();
        if (!used) continue;
        const Track& track = tracks[i];
        QColor colour = track.colour;
        if (!track.bright) colour.setAlphaF(0.6);
        _paths[i]->points = track.path;
        _paths[i]->pen = QPen(colour, (track.bright ? 2.6 : 1.6) * UNIT, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        _heads[i]->at = track.path.back();
        _heads[i]->colour = track.colour;
        _heads[i]->shape = track.bright ? PlotMarker::Shape::BEACON : PlotMarker::Shape::DOT;
        _heads[i]->size = (track.bright ? 12 : 8) * UNIT;
        _names[i]->at = track.path.back();
        _names[i]->text = track.name;
        _names[i]->colour = track.bright ? Theme::WHITE : track.colour;
        _names[i]->font = font(9);
    }
    fitWords();
    redraw();
}

void PhaseDiagramWidget::setTarget(double density, double temperature) {
    const QPointF target(density, temperature);
    if (_target->shown && _target->at == target) return;
    _target->at = target;
    _target->shown = true;
    redraw();
}

void PhaseDiagramWidget::clearTarget() {
    if (!_target->shown) return;
    _target->shown = false;
    redraw();
}

bool PhaseDiagramWidget::hasTarget() const {
    return _target->shown;
}

void PhaseDiagramWidget::setInteractive(bool interactive) {
    setPicking(interactive);
}
