#include "Plotables.h"
#include "QatPlotting/AbsPlotter.h"
#include <QGraphicsEllipseItem>
#include <QGraphicsItemGroup>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QLinearGradient>
#include <QPainterPath>
#include <QPolygonF>
#include <algorithm>
#include <cmath>

// How Qat places things: the plotter has a group whose transformation takes
// the units of the axes to pixels.  An item is built in pixels, at
// matrix().map(point), and given the inverse transformation, so that inside
// the group it ends up where it belongs with its size in pixels untouched.

namespace {

void place(AbsPlotter* plotter, QGraphicsItem* item) {
    item->setTransform(plotter->matrix().inverted());
    plotter->scene()->addItem(item);
    plotter->group()->addToGroup(item);
}

// The rectangle of the plot, in pixels
QRectF area(AbsPlotter* plotter) {
    return plotter->matrix().mapRect(*plotter->qrect());
}

// An invisible rectangle over the plot.  What is drawn as its child is cut
// off at the edge of the plot.
QGraphicsItem* window(AbsPlotter* plotter) {
    QGraphicsRectItem* item = new QGraphicsRectItem(area(plotter));
    item->setPen(Qt::NoPen);
    item->setFlag(QGraphicsItem::ItemClipsChildrenToShape);
    place(plotter, item);
    return item;
}

bool finite(const QPointF& p) {
    return std::isfinite(p.x()) && std::isfinite(p.y());
}

QRectF around(const std::vector<QPointF>& points) {
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for (const QPointF& p : points) {
        if (!finite(p)) continue;
        x0 = std::min(x0, p.x());
        x1 = std::max(x1, p.x());
        y0 = std::min(y0, p.y());
        y1 = std::max(y1, p.y());
    }
    return x0 > x1 ? QRectF(0, 0, 1, 1) : QRectF(x0, y0, x1 - x0, y1 - y0);
}

}   // namespace

// ------------------------------------------------- PlotCurve

const QRectF& PlotCurve::rectHint() const {
    _hint = around(points);
    return _hint;
}

void PlotCurve::describeYourselfTo(AbsPlotter* plotter) const {
    std::vector<QPointF> pixels;
    const QTransform m = plotter->matrix();
    for (const QPointF& p : points)
        if (finite(p)) pixels.push_back(m.map(p));
    if (pixels.size() < 2) return;

    QGraphicsItem* parent = window(plotter);
    // a fading line is drawn in pieces, each a little brighter than the one before
    const size_t n = pixels.size(), pieces = fading ? std::min<size_t>(24, n - 1) : 1;
    for (size_t k = 0; k < pieces; ++k) {
        const size_t from = k * (n - 1) / pieces, to = (k + 1) * (n - 1) / pieces;
        QPainterPath path;
        path.moveTo(pixels[from]);
        for (size_t i = from + 1; i <= to; ++i) path.lineTo(pixels[i]);
        QPen piece = pen;
        if (fading) {
            QColor c = pen.color();
            c.setAlphaF(c.alphaF() * (0.2 + 0.8 * double(k + 1) / double(pieces)));
            piece.setColor(c);
        }
        (new QGraphicsPathItem(path, parent))->setPen(piece);
    }
}

// ------------------------------------------------- PlotRegion

const QRectF& PlotRegion::rectHint() const {
    _hint = around(corners);
    return _hint;
}

void PlotRegion::describeYourselfTo(AbsPlotter* plotter) const {
    if (corners.size() < 3) return;
    const QTransform m = plotter->matrix();
    QPolygonF polygon;
    for (const QPointF& p : corners) polygon << m.map(p);
    QGraphicsPolygonItem* item = new QGraphicsPolygonItem(polygon, window(plotter));
    item->setPen(Qt::NoPen);
    if (blend.size() > 1) {
        const double x0 = blend.front().first, x1 = blend.back().first;
        QLinearGradient gradient(m.map(QPointF(x0, 0)), m.map(QPointF(x1, 0)));
        for (const auto& stop : blend) gradient.setColorAt(std::clamp((stop.first - x0) / (x1 - x0), 0.0, 1.0), stop.second);
        item->setBrush(gradient);
    } else {
        item->setBrush(brush);
    }
}

// ------------------------------------------------- PlotMarker

const QRectF& PlotMarker::rectHint() const {
    _hint = QRectF(at.x() - 1e-10, at.y() - 1e-10, 2e-10, 2e-10);
    return _hint;
}

void PlotMarker::describeYourselfTo(AbsPlotter* plotter) const {
    if (!shown || !finite(at)) return;
    const QPointF p = plotter->matrix().map(at);
    QGraphicsItem* parent = window(plotter);
    auto disc = [&](double diameter, const QColor& fill) {
        QGraphicsEllipseItem* item = new QGraphicsEllipseItem(p.x() - 0.5 * diameter, p.y() - 0.5 * diameter, diameter, diameter, parent);
        item->setPen(Qt::NoPen);
        item->setBrush(fill);
    };
    const QColor white(246, 246, 246);
    switch (shape) {
        case Shape::DOT:
            disc(size, colour);
            break;
        case Shape::BEACON: {
            QColor halo = colour;
            halo.setAlphaF(0.28);
            disc(2.2 * size, halo);
            disc(size, colour);
            disc(0.4 * size, white);
            break;
        }
        case Shape::DIAMOND: {
            const double h = 0.5 * size;
            QPolygonF diamond;
            diamond << p + QPointF(0, -h) << p + QPointF(h, 0) << p + QPointF(0, h) << p + QPointF(-h, 0);
            QGraphicsPolygonItem* item = new QGraphicsPolygonItem(diamond, parent);
            item->setPen(QPen(white, 0.28 * h));
            item->setBrush(colour);
            break;
        }
        case Shape::RING: {
            const double r = 0.5 * size;
            const QPen line(colour, 0.18 * r);
            QGraphicsEllipseItem* ring = new QGraphicsEllipseItem(p.x() - r, p.y() - r, 2 * r, 2 * r, parent);
            ring->setPen(line);
            for (const QPointF& way : {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)})
                (new QGraphicsLineItem(QLineF(p + 0.6 * r * way, p + 1.6 * r * way), parent))->setPen(line);
            break;
        }
    }
}

// ------------------------------------------------- PlotLabel

const QRectF& PlotLabel::rectHint() const {
    _hint = QRectF(at.x() - 1e-10, at.y() - 1e-10, 2e-10, 2e-10);
    return _hint;
}

void PlotLabel::describeYourselfTo(AbsPlotter* plotter) const {
    if (!shown || text.isEmpty() || !finite(at)) return;
    QGraphicsSimpleTextItem* item = new QGraphicsSimpleTextItem(text);
    item->setFont(font);
    item->setBrush(colour);
    const QRectF box = item->boundingRect();
    QPointF corner = plotter->matrix().map(at) + offset;
    if (anchor & Qt::AlignRight) corner.rx() -= box.width();
    else if (!(anchor & Qt::AlignLeft)) corner.rx() -= 0.5 * box.width();
    if (anchor & Qt::AlignBottom) corner.ry() -= box.height();
    else if (!(anchor & Qt::AlignTop)) corner.ry() -= 0.5 * box.height();
    if (inside) {
        item->setParentItem(window(plotter));
        item->setPos(corner);
    } else {
        // text is drawn at the origin of its item, so the place goes into the transformation
        item->setTransform(QTransform::fromTranslate(corner.x(), corner.y()) * plotter->matrix().inverted());
        plotter->scene()->addItem(item);
        plotter->group()->addToGroup(item);
    }
}

// ------------------------------------------------- PlotBackdrop

const QRectF& PlotBackdrop::rectHint() const {
    _hint = QRectF(0, 0, 1, 1);
    return _hint;
}

void PlotBackdrop::describeYourselfTo(AbsPlotter* plotter) const {
    const QTransform m = plotter->matrix();
    const QRectF box = area(plotter);
    QGraphicsRectItem* back = new QGraphicsRectItem(box);
    back->setPen(Qt::NoPen);
    back->setBrush(panel);
    place(plotter, back);
    const QRectF* range = plotter->qrect();
    for (double x : xLines) {
        if (x < range->left() || x > range->right()) continue;
        const double px = m.map(QPointF(x, 0)).x();
        QGraphicsLineItem* line = new QGraphicsLineItem(px, box.top(), px, box.bottom());
        line->setPen(QPen(grid, 0));
        place(plotter, line);
    }
    for (double y : yLines) {
        if (y < range->top() || y > range->bottom()) continue;
        const double py = m.map(QPointF(0, y)).y();
        QGraphicsLineItem* line = new QGraphicsLineItem(box.left(), py, box.right(), py);
        line->setPen(QPen(grid, 0));
        place(plotter, line);
    }
    QGraphicsRectItem* edge = new QGraphicsRectItem(box);
    edge->setPen(QPen(frame, 0));
    edge->setBrush(Qt::NoBrush);
    place(plotter, edge);
}
