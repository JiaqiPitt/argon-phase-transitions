#include "StagePanel.h"
#include "Chart.h"
#include "MoleculeScene.h"
#include "MoleculeViewer.h"
#ifdef ARGON_OFFSCREEN
#include "OffscreenRenderer.h"
#include <Inventor/nodes/SoSeparator.h>
#endif
#include "PhaseDiagram.h"
#include "PhaseDiagramWidget.h"
#include "Recorder.h"
#include "Theme.h"
#include "Units.h"
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <functional>
#include <numbers>
#include <QMouseEvent>
#include <QPainter>
#include <QStackedLayout>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {

const double KG_PER_M3 = 1680.3;   // argon: rho* = 1

}   // namespace

// ------------------------------------------------- the strip of numbers

class StagePanel::Readouts : public QWidget {
public:
    struct Item {
        QString title, value, detail;
        QColor colour;
    };
    explicit Readouts(QWidget* parent = nullptr) : QWidget(parent) { setFixedHeight(82); }
    void set(const std::vector<Item>& items) {
        _items = items;
        update();
    }

protected:
    // Each reading: a thin rule, what it is in small capitals, the figure
    // large and light, and a line of detail.  No boxes.
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), Theme::BACKGROUND);
        if (_items.empty()) return;
        // the readings that are words (what phase it is) get more room than the numbers
        const size_t n = _items.size();
        double units = 0;
        for (size_t i = 0; i < n; ++i) units += i + 2 >= n ? 1.45 : 1.0;
        double x = 14;
        for (size_t i = 0; i < n; ++i) {
            const double w = (width() - 28) * (i + 2 >= n ? 1.45 : 1.0) / units;
            const QRectF box(x, 4, w - 18, height() - 8);
            const int room = int(box.width());
            painter.setPen(QPen(Theme::FRAME, 1));
            painter.drawLine(QPointF(box.left(), box.top() + 0.5), QPointF(box.right(), box.top() + 0.5));
            painter.setPen(Theme::FAINT);
            painter.setFont(Theme::caps(8));
            painter.drawText(box.adjusted(0, 9, 0, 0), Qt::AlignLeft | Qt::AlignTop,
                             painter.fontMetrics().elidedText(_items[i].title.toUpper(), Qt::ElideRight, room));
            // the figure in the largest type that fits
            double points = 23;
            painter.setFont(Theme::figures(points));
            while (points > 11 && painter.fontMetrics().horizontalAdvance(_items[i].value) > room) painter.setFont(Theme::figures(points -= 1));
            painter.setPen(_items[i].colour);
            painter.drawText(box.adjusted(0, 22, 0, -16), Qt::AlignLeft | Qt::AlignVCenter, _items[i].value);
            painter.setPen(Theme::FAINT);
            painter.setFont(Theme::font(9));
            painter.drawText(box.adjusted(0, 0, 0, -1), Qt::AlignLeft | Qt::AlignBottom,
                             painter.fontMetrics().elidedText(_items[i].detail, Qt::ElideRight, room));
            x += w;
        }
    }

private:
    std::vector<Item> _items;
};

// ------------------------------------------------- what the colours mean

class StagePanel::ColourScale : public QWidget {
public:
    explicit ColourScale(QWidget* parent = nullptr) : QWidget(parent) { setFixedHeight(24); }
    void set(Colouring mode) {
        _mode = mode;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::BACKGROUND);
        if (_mode == Colouring::PLAIN) return;
        painter.setFont(Theme::caps(8));
        const QString low = QString(AtomColours::lowLabel(_mode)).toUpper(), high = QString(AtomColours::highLabel(_mode)).toUpper();
        const int lowWidth = painter.fontMetrics().horizontalAdvance(low), highWidth = painter.fontMetrics().horizontalAdvance(high);
        const int bar = 220, total = lowWidth + highWidth + bar + 24;
        int x = (width() - total) / 2;
        painter.setPen(Theme::FAINT);
        painter.drawText(QRect(x, 0, lowWidth, height()), Qt::AlignVCenter | Qt::AlignLeft, low);
        x += lowWidth + 12;
        QLinearGradient gradient(x, 0, x + bar, 0);
        for (int i = 0; i <= 20; ++i) {
            MoleculeScene::Colour c = AtomColours::scale(_mode, i / 20.0);
            gradient.setColorAt(i / 20.0, QColor::fromRgbF(c[0], c[1], c[2]));
        }
        painter.fillRect(QRectF(x, height() / 2.0 - 1, bar, 2), gradient);   // a line, not a bar
        x += bar + 12;
        painter.drawText(QRect(x, 0, highWidth, height()), Qt::AlignVCenter | Qt::AlignLeft, high);
    }

private:
    Colouring _mode = Colouring::SPEED;
};

// ------------------------------------------------- the probed atom, in one line

// A column at the upper left of the atoms: a small name, the value under it
class StagePanel::ProbeLine : public QWidget {
public:
    using Items = std::vector<std::pair<QString, QString>>;
    explicit ProbeLine(QWidget* parent = nullptr) : QWidget(parent) { setFixedWidth(158); }
    // the length of the scale bar in the picture and of the edge of the cell, in nm
    void setScale(double bar, double edge) {
        if (bar == _bar && std::fabs(edge - _edge) < 0.005) return;
        _bar = bar;
        _edge = edge;
        update();
    }
    void setHint(bool shown) { _hint = shown; }
    void set(const Items& items) {
        _items = items;
        if (items.empty()) _release = QRectF();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), Theme::BACKGROUND);
        const double left = 14, room = width() - left - 4;
        // at the foot of the column: how long the white bar in the picture is, and the edge of the cell
        if (_bar > 0) {
            double y = height() - 74;
            for (const auto& [name, value] : {std::pair<QString, QString>{"SCALE BAR", QString("%1 nm").arg(_bar)},
                                              std::pair<QString, QString>{"CELL EDGE", QString("%1 nm").arg(_edge, 0, 'f', 2)}}) {
                painter.setFont(Theme::caps(8));
                painter.setPen(Theme::FAINT);
                painter.drawText(QRectF(left, y, room, 14), Qt::AlignLeft | Qt::AlignVCenter, name);
                painter.setFont(Theme::figures(13));
                painter.setPen(Theme::TEXT);
                painter.drawText(QRectF(left, y + 14, room, 20), Qt::AlignLeft | Qt::AlignVCenter, value);
                y += 38;
            }
        }
        if (_items.empty()) {
            if (!_hint) return;
            painter.setFont(Theme::caps(8));
            painter.setPen(QColor(76, 83, 97));
            painter.drawText(QRectF(left, 10, room, 60), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, "DOUBLE-CLICK AN ATOM TO PROBE IT");
            return;
        }
        double y = 8;
        for (size_t i = 0; i < _items.size(); ++i) {
            painter.setFont(Theme::caps(8));
            painter.setPen(i == 0 ? Theme::ACCENT : Theme::FAINT);
            painter.drawText(QRectF(left, y, room, 14), Qt::AlignLeft | Qt::AlignVCenter, _items[i].first);
            y += 15;
            QFont value = Theme::figures(i == 0 ? 20 : 14);
            while (QFontMetricsF(value).horizontalAdvance(_items[i].second) > room && value.pointSizeF() > 8) value.setPointSizeF(value.pointSizeF() - 0.5);
            painter.setFont(value);
            painter.setPen(Theme::TEXT);
            const double tall = i == 0 ? 28 : 21;
            painter.drawText(QRectF(left, y, room, tall), Qt::AlignLeft | Qt::AlignVCenter, _items[i].second);
            y += tall + 9;
        }
        // under the values, the way out
        _release = QRectF(left, y + 4, 86, 24);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(QPen(Theme::FRAME, 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(_release);
        painter.setFont(Theme::caps(8));
        painter.setPen(Theme::TEXT);
        painter.drawText(_release, Qt::AlignCenter, "RELEASE");
    }
    void mousePressEvent(QMouseEvent* event) override {
        if (!_items.empty() && _release.contains(event->position()) && released) released();
    }

public:
    std::function<void()> released;   // called when RELEASE is pressed
    QRectF releaseArea() const { return _release; }

private:
    Items _items;
    QRectF _release;
    double _bar = 0, _edge = 0;
    bool _hint = true;
};

// ------------------------------------------------- the panel

StagePanel::StagePanel(QWidget* parent) : QWidget(parent) {
    setAutoFillBackground(true);
    QPalette dark = palette();
    dark.setColor(QPalette::Window, Theme::BACKGROUND);
    setPalette(dark);

    _caption = new QLabel;
    _caption->setFont(Theme::caps(11));
    _caption->setStyleSheet("color: #eceff4; padding: 10px 14px 2px 14px;");

    _picture = new QLabel;
    _picture->setAlignment(Qt::AlignCenter);
    _picture->setMinimumSize(300, 300);
    _picture->setStyleSheet("background: #000000;");
    QWidget* atoms = new QWidget;
    _atoms = new QStackedLayout(atoms);
    _atoms->addWidget(_picture);

    _scale = new ColourScale;
    QVBoxLayout* left = new QVBoxLayout;
    left->setSpacing(2);
    left->addWidget(_caption);
    // the probed atom's values stand in a column at the upper left of the picture
    // (beside it, not on it: the 3D view draws over whatever lies on top of it)
    _probeLine = new ProbeLine;
    _probeLine->released = [this] {
        setProbe(-1);
        emit probed(-1);
    };
    QHBoxLayout* scene = new QHBoxLayout;
    scene->setSpacing(0);
    scene->addWidget(_probeLine);
    scene->addWidget(atoms, 1);
    left->addLayout(scene, 1);
    left->addWidget(_scale);
    _picture->installEventFilter(this);   // a double click on the picture probes an atom

    _diagram = new PhaseDiagramWidget;
    _structure = new Chart("Pair correlation g(r)", "distance  r / sigma", "");
    _structure->setXRange(0.0, 4.0);
    _structure->setYRange(0.0, 4.0);
    _energy = new Chart("Potential energy per atom", "temperature  T*", "");
    _energy->setSmallestSpan(0.2, 0.4);
    _order = new Chart("", "temperature  T*", "");
    _order->setYRange(0.0, 1.2);
    _order->setSmallestSpan(0.2, 0.0);

    QGridLayout* charts = new QGridLayout;
    charts->setSpacing(4);
    charts->addWidget(_diagram, 0, 0);
    charts->addWidget(_structure, 0, 1);
    charts->addWidget(_energy, 1, 0);
    charts->addWidget(_order, 1, 1);

    _readouts = new Readouts;

    QGridLayout* layout = new QGridLayout(this);
    layout->setContentsMargins(2, 0, 2, 0);
    layout->setSpacing(4);
    layout->addLayout(left, 0, 0);
    layout->addLayout(charts, 0, 1);
    layout->addWidget(_readouts, 1, 0, 1, 2);
    layout->setColumnStretch(0, 4);
    layout->setColumnStretch(1, 5);
    layout->setRowStretch(0, 1);
}

StagePanel::~StagePanel() = default;

void StagePanel::setViewer(MoleculeViewer* viewer) {
    _viewer = viewer;
    _viewer->scene().select(_probe);
    _viewer->onPick([this](int atom) {
        setProbe(atom);
        emit probed(atom);
    });
    _viewer->scene().setImages(_images);
    _atoms->addWidget(viewer);
    _atoms->setCurrentWidget(viewer);
}

void StagePanel::drawOffScreen() {
#ifdef ARGON_OFFSCREEN
    if (_scene) return;
    _scene = std::make_unique<MoleculeScene>();
    _scene->setImages(_images);
    _scene->select(_probe);
    _scene->setBoxColour({0.55f, 0.62f, 0.78f});
    _atoms->setCurrentWidget(_picture);
#endif
}

void StagePanel::setCamera(double azimuth, double elevation) {
    _azimuth = azimuth;
    _elevation = elevation;
}

// The atoms of a frame: handed to the viewer, or drawn into a picture
void StagePanel::drawAtoms(const Frame& frame) {
    if (_viewer) {
        _viewer->showFrame(frame, _colouring);
        return;
    }
#ifdef ARGON_OFFSCREEN
    if (!_scene || frame.positions.empty()) return;
    const int side = std::max(200, std::min(_picture->width(), _picture->height()));
    if (!_renderer || _renderer->width() != side) {
        try {
            _renderer = std::make_unique<OffscreenRenderer>(side, side);
        } catch (const std::exception& e) {   // no OpenGL to be had: the rest of the stage still works
            _scene.reset();
            _picture->setText(QString("The atoms cannot be drawn here:\n%1").arg(e.what()));
            _picture->setStyleSheet("color: rgb(134, 144, 166);");
            return;
        }
    }
    _scene->setAtomRadius(MoleculeViewer::radiusFor(frame.boxLength));
    _scene->showAtoms(frame.positions, frame.boxLength);
    _scene->colourAtoms(AtomColours::of(frame, _colouring));
    SoSeparator* scene = _scene->withCamera(_azimuth, _elevation);
    _picture->setPixmap(QPixmap::fromImage(_renderer->render(scene, Theme::BACKGROUND)));
    scene->unref();
#else
    (void)frame;
#endif
}

void StagePanel::setColouring(Colouring colouring) {
    _colouring = colouring;
    _scale->set(colouring);
}

void StagePanel::setCaption(const QString& caption) {
    _title = caption;
    _caption->setText(caption.toUpper());
}

QString StagePanel::caption() const {
    return _title;
}

void StagePanel::newScale() {
    _trail.clear();   // a new simulation: the probed atom has not been anywhere yet
    _trailBegun = false;
    if (_viewer) _viewer->scene().forgetScale();
    if (_scene) _scene->forgetScale();
}

QRect StagePanel::atomsArea() const {
    return QRect(_picture->parentWidget()->mapTo(this, QPoint(0, 0)), _picture->parentWidget()->size());
}

QRect StagePanel::readingsArea() const {
    return static_cast<const QWidget*>(_readouts)->geometry();
}

void StagePanel::setProbe(int atom) {
    if (atom < -1) atom = -1;
    if (atom == _probe) return;
    _probe = atom;
    _trail.clear();
    _trailBegun = false;
    if (_viewer) _viewer->scene().select(atom);
    if (_scene) _scene->select(atom);
    if (atom < 0) _probeLine->set({});
}

StagePanel::Felt StagePanel::felt(const Frame& frame, size_t atom, double cutoff) {
    Felt felt;
    const size_t n = frame.positions.size();
    const double box = frame.boxLength;
    if (atom >= n || box <= 0) return felt;
    cutoff = std::min(cutoff, 0.5 * box);   // as the simulation does: no atom is met twice
    for (size_t j = 0; j < n; ++j) {
        if (j == atom) continue;
        Eigen::Vector3d d = frame.positions[atom] - frame.positions[j];
        for (int k = 0; k < 3; ++k) d[k] -= box * std::round(d[k] / box);   // the nearest image
        const double r2 = d.squaredNorm();
        if (r2 >= cutoff * cutoff || r2 <= 0) continue;
        const double s6 = 1.0 / (r2 * r2 * r2);
        felt.energy += 4.0 * (s6 * s6 - s6);
        felt.force += 24.0 * (2.0 * s6 * s6 - s6) / r2 * d;
    }
    const double rc3 = 1.0 / (cutoff * cutoff * cutoff), density = double(n) / (box * box * box);
    felt.energy += 16.0 / 3.0 * std::numbers::pi * density * (rc3 * rc3 * rc3 / 3.0 - rc3);
    return felt;
}

// The probed atom of a frame: its place added to the trail, its numbers to the line
void StagePanel::followProbe(const Frame& frame) {
    const int atoms = int(frame.positions.size());
    if (_probe < 0) return;
    if (_probe >= atoms) {   // another system, with fewer atoms: there is no such atom any more
        setProbe(-1);
        emit probed(-1);
        return;
    }
    const size_t i = size_t(_probe);
    if (!_trailBegun || frame.sample.step != _trailStep) {
        if (_trailBegun && frame.sample.step < _trailStep) _trail.clear();   // gone back in time: the trail starts again
        _trail.push_back(frame.positions[i]);
        if (_trail.size() > 400) _trail.erase(_trail.begin(), _trail.begin() + 100);
        _trailStep = frame.sample.step;
        _trailBegun = true;
    }
    if (_viewer) {
        _viewer->scene().select(_probe);
        _viewer->scene().setTrail(_trail);
    }
    if (_scene) {
        _scene->select(_probe);
        _scene->setTrail(_trail);
    }
    // in SI units: sigma is 0.3405 nm, and one unit of velocity is sigma / t0 = 158.4 m/s
    const Eigen::Vector3d r = 0.3405 * frame.positions[i];
    std::vector<std::pair<QString, QString>> items = {
        {"ATOM", QString::number(_probe + 1)},
        {"POSITION", QString("%1  %2  %3 nm").arg(r[0], 0, 'f', 2).arg(r[1], 0, 'f', 2).arg(r[2], 0, 'f', 2)},
    };
    if (i < frame.speed2.size()) items.push_back({"SPEED", QString("%1 m/s").arg(158.4 * std::sqrt(double(frame.speed2[i])), 0, 'f', 0)});
    if (i < frame.travel.size()) items.push_back({"DISPLACEMENT", QString("%1 nm").arg(0.3405 * double(frame.travel[i]), 0, 'f', 2)});
    if (i < frame.neighbours.size()) items.push_back({"COORDINATION", QString::number(int(frame.neighbours[i]))});
    // epsilon = k * 119.8 K = 1.654e-21 J, and epsilon / sigma = 4.858e-12 N
    const Felt f = felt(frame, i);
    items.push_back({"FORCE", QString("%1 pN").arg(4.858 * f.force.norm(), 0, 'f', 1)});
    items.push_back({"POTENTIAL ENERGY", QString::fromUtf8("%1 \xc3\x97 10\xe2\x81\xbb\xc2\xb2\xc2\xb9 J").arg(1.654 * f.energy, 0, 'f', 2)});
    _probeLine->set(items);
}

void StagePanel::setTrackShown(bool shown) {
    if (shown == _trackShown) return;
    _trackShown = shown;
    redrawPath();
}

// The three charts beside the phase diagram can be put away: the diagram then has all the room
void StagePanel::setChartsShown(bool shown) {
    _chartsShown = shown;
    _structure->setVisible(shown);
    _energy->setVisible(shown);
    _order->setVisible(shown);
}

void StagePanel::setProbeOffered(bool offered) {
    _probeLine->setHint(offered);   // the column stays: the scale is in it
}

double StagePanel::scaleBar() const {
    const MoleculeScene* scene = _viewer ? &_viewer->scene() : _scene.get();
    return scene ? MoleculeScene::roundLength(0.3405 * scene->scaleBar() * 1.0000001) : 0;
}

QWidget* StagePanel::probeColumn() const {
    return _probeLine;
}

QRectF StagePanel::releaseArea() const {
    return _probeLine->releaseArea();
}

QWidget* StagePanel::pictureWidget() const {
    return _picture;
}

int StagePanel::pickInPicture(double across, double down) {
#ifdef ARGON_OFFSCREEN
    if (!_scene || !_renderer) return -1;
    const int side = 2 * _renderer->width();   // the picture is drawn at twice its size
    SoSeparator* scene = _scene->withCamera(_azimuth, _elevation);
    const int atom = _scene->pick(scene, side, side, int(across * side), int((1.0 - down) * side));
    scene->unref();
    return atom;
#else
    (void)across;
    (void)down;
    return -1;
#endif
}

bool StagePanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == _picture && event->type() == QEvent::MouseButtonDblClick && _renderer) {
        // the picture is a square in the middle of its label
        const QMouseEvent* mouse = static_cast<const QMouseEvent*>(event);
        const double side = _renderer->width();
        const double x = (mouse->position().x() - 0.5 * (_picture->width() - side)) / side;
        const double y = (mouse->position().y() - 0.5 * (_picture->height() - side)) / side;
        const int atom = x >= 0 && x <= 1 && y >= 0 && y <= 1 ? pickInPicture(x, y) : -1;
        setProbe(atom);
        emit probed(atom);
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void StagePanel::setAtomsDimmed(bool dimmed) {
    _dimmed = dimmed;
    const double brightness = dimmed ? 0.25 : 1.0;
    if (_viewer) _viewer->scene().setBrightness(brightness);
    if (_scene) _scene->setBrightness(brightness);
}

void StagePanel::setImages(int images) {
    _images = images;
    if (_viewer) _viewer->scene().setImages(images);
    if (_scene) _scene->setImages(images);
}

void StagePanel::clearPath() {
    _path.clear();
    redrawPath();
}

void StagePanel::addToPath(const Frame& frame) {
    // a simulation that is going: the scale follows the largest box it has had
    if (_viewer) _viewer->scene().setReferenceLength(0);
    if (_scene) _scene->setReferenceLength(0);
    const Sample& s = frame.sample;
    const double n = std::max(1u, frame.atoms());
    double near = 0;
    for (unsigned char count : frame.neighbours) near += count;
    _path.push_back({s.temperature, s.density, s.potential / n, s.pressure + s.pressureCorrection, s.order, near / n, s.wanted, s.step});
    redrawPath();
}

void StagePanel::setPath(const std::vector<Frame>& frames, size_t upTo, size_t from) {
    // a film is shown at one scale from beginning to end: that of its largest box
    double largest = 0;
    for (const Frame& frame : frames) largest = std::max(largest, frame.boxLength);
    if (_viewer) _viewer->scene().setReferenceLength(largest);
    if (_scene) _scene->setReferenceLength(largest);
    _path.clear();
    for (size_t i = from; i < frames.size() && i <= upTo; ++i) {
        const Sample& s = frames[i].sample;
        const double n = std::max(1u, frames[i].atoms());
        double near = 0;
        for (unsigned char count : frames[i].neighbours) near += count;
        _path.push_back({s.temperature, s.density, s.potential / n, s.pressure + s.pressureCorrection, s.order, near / n, s.wanted, s.step});
    }
    redrawPath();
}

// The three charts that show where the system has been
void StagePanel::redrawPath() {
    const size_t n = _path.size();

    // a running mean over a few frames calms the curves without hiding a jump
    const size_t width = n > 60 ? 7 : n > 20 ? 3 : 1;
    auto mean = [&](size_t i, double Point::*member) {
        size_t from = i + 1 > width ? i + 1 - width : 0;
        double sum = 0;
        for (size_t k = from; k <= i; ++k) sum += _path[k].*member;
        return sum / double(i - from + 1);
    };

    // does this path change the density more than the temperature?
    double t0 = 1e9, t1 = -1e9, d0 = 1e9, d1 = -1e9;
    for (const Point& p : _path) {
        t0 = std::min(t0, p.temperature);
        t1 = std::max(t1, p.temperature);
        d0 = std::min(d0, p.density);
        d1 = std::max(d1, p.density);
    }
    const bool squeezing = n > 1 && (d1 - d0) / 1.2 > (t1 - t0) / 1.8;

    PhaseDiagramWidget::Track track{"", Theme::ACCENT, {}, true};
    Chart::Series energy{"", Theme::WHITE, {}, 1.6, true};
    const QColor second(138, 146, 160);   // the second curve: grey beside white, so that the blue is left to where the system is
    Chart::Series order{"bond order Q6", second, {}, 1.6, true};
    Chart::Series near{"coordination / 12", Theme::WHITE, {}, 1.6, true};
    for (size_t i = 0; i < n; ++i) {
        const double x = squeezing ? mean(i, &Point::density) : mean(i, &Point::temperature);
        track.path.push_back(QPointF(mean(i, &Point::density), mean(i, &Point::temperature)));
        energy.points.push_back(QPointF(x, squeezing ? mean(i, &Point::pressure) : mean(i, &Point::potential)));
        order.points.push_back(QPointF(x, mean(i, &Point::order)));
        near.points.push_back(QPointF(x, mean(i, &Point::neighbours) / 12.0));
    }
    // without the track only the place of the system now is left on the diagram
    if (!_trackShown && track.path.size() > 1) track.path = {track.path.back()};
    std::vector<PhaseDiagramWidget::Track> tracks = _others;
    tracks.push_back(track);
    _diagram->setTracks(tracks);

    const QString axis = squeezing ? "density  rho*" : "temperature  T*";
    _energy->setHeading(squeezing ? "Pressure" : "Potential energy per atom");
    _energy->setLabels(axis, "");
    _energy->setSmallestSpan(squeezing ? 0.1 : 0.2, squeezing ? 0.3 : 0.4);
    _order->setLabels(axis, "");
    _order->setSmallestSpan(squeezing ? 0.1 : 0.2, 0.0);
    if (n > 0) {
        _energy->plot({energy}, {{energy.points.back(), Theme::WHITE}});
        _order->plot({near, order}, {{near.points.back(), Theme::WHITE}, {order.points.back(), second}});
    } else {
        _energy->plot({energy});
        _order->plot({near, order});
    }
}

void StagePanel::setOthers(const std::vector<PhaseDiagramWidget::Track>& others) {
    _others = others;
    redrawPath();
}

// What the atoms look like, from the order parameter and from how many
// neighbours an atom has on average.
//
// The test for clumps is whether the atoms have more neighbours than their
// density allows if they were spread evenly: N / V times the volume of the
// sphere in which neighbours are counted.  A uniform fluid has about that
// many at any density (within a few percent in MD runs across the diagram);
// drops in a gas have two or three times as many.
QString StagePanel::describe(const Frame& frame) {
    if (frame.sample.order > 0.45) return "crystalline";
    if (frame.neighbours.empty()) return "";
    double mean = 0;
    for (unsigned char count : frame.neighbours) mean += count;
    mean /= double(frame.neighbours.size());
    const double radius = Recorder::NEAR;
    const double even = frame.sample.density * 4.0 / 3.0 * 3.14159265358979 * radius * radius * radius;
    if (mean > 2.0 && mean > 1.5 * even) return "clusters and voids";
    if (mean < 1.5) return "dilute gas";
    if (mean < 6.5) return "dense gas";
    return "dense, disordered";
}

void StagePanel::setCompanion(const Frame& frame) {
    _hasCompanion = true;
    _companion = frame;
    if (!_beside.empty() && _beside.back().step == frame.sample.step) return;
    _beside.push_back({frame.sample.step, frame.sample.wanted, frame.sample.density, frame.sample.potential / std::max(1u, frame.atoms())});
    if (_beside.size() > 400) _beside.erase(_beside.begin(), _beside.begin() + 200);
}

void StagePanel::clearCompanion() {
    _hasCompanion = false;
    _beside.clear();
}

void StagePanel::showFrame(const Frame& frame) {
    const Sample& s = frame.sample;
    const double n = std::max(1u, frame.atoms());

    if (_viewer) _viewer->scene().showAtoms(frame.positions, frame.boxLength);   // so that probe and trail are of this frame's box
    followProbe(frame);
    drawAtoms(frame);
    _probeLine->setScale(scaleBar(), 0.3405 * frame.boxLength);

    // g(r) of this moment
    Chart::Series g{"", Theme::WHITE, {}, 1.5, false};
    double peak = 0;
    for (size_t bin = 0; bin < frame.g.size(); ++bin) {
        double r = (bin + 0.5) * frame.gBin;
        if (r > 0.5 * frame.boxLength) break;
        g.points.push_back(QPointF(r, frame.g[bin]));
        peak = std::max<double>(peak, frame.g[bin]);
    }
    if (_hasCompanion) {   // the same from the other method, on top: where they agree only one line is seen
        g.name = "g(r)  molecular dynamics";
        Chart::Series other{"Monte Carlo", Theme::AMBER, {}, 1.2, false};
        for (size_t bin = 0; bin < _companion.g.size(); ++bin) {
            const double r = (bin + 0.5) * _companion.gBin;
            if (r > 0.5 * _companion.boxLength) break;
            other.points.push_back(QPointF(r, _companion.g[bin]));
            peak = std::max<double>(peak, _companion.g[bin]);
        }
        _structure->setHeading("");
        _structure->setYRange(0.0, std::max(4.0, std::ceil(peak * 1.08)));
        _structure->plot({g, other});
    } else {
        _structure->setHeading("Pair correlation g(r)");
        _structure->setYRange(0.0, std::max(4.0, std::ceil(peak * 1.08)));
        _structure->plot({g});
    }

    // the numbers.  The pressure of one moment jumps about by some 10 MPa
    // in a box of 256 atoms, far more than the 1 MPa of the liquid.  So the
    // mean is shown, over the moments since the system was last sent somewhere
    // else (five seconds at most, one second at least), and next to it how far
    // single moments lie from it.
    _pressure = s.pressure + s.pressureCorrection;
    _scatter = 0;
    _settling = false;
    double potential = s.potential / n;   // the mean over the same stretch
    if (!_path.empty()) {
        const Point& now = _path.back();
        // Right after a start (atoms on a lattice, far from equilibrium) or a
        // jump of the temperature the pressure is tens of MPa off for a while.
        // Such moments are no part of a mean: nothing is shown until SETTLE
        // steps have gone by, and the mean begins only then.
        const unsigned long SETTLE = 1500;   // steps: 6 t0, 13 ps
        size_t jump = 0;
        for (size_t k = _path.size(); k-- > 1;)
            if (std::fabs(_path[k].wanted - _path[k - 1].wanted) > 0.03 || _path[k].step < _path[k - 1].step) {
                jump = k;
                break;
            }
        const unsigned long settled = _path[jump].step + SETTLE;
        _settling = now.step < settled;
        size_t count = 0;
        double sum = 0, squares = 0, energy = 0;
        for (size_t k = _path.size(); k-- > jump && count < 50;) {
            if (!_settling && _path[k].step < settled) break;
            const bool same = std::fabs(_path[k].wanted - now.wanted) < 0.01 && std::fabs(_path[k].density - now.density) < 0.002 * now.density;
            if (!same && count >= 9) break;
            sum += _path[k].pressure;
            squares += _path[k].pressure * _path[k].pressure;
            energy += _path[k].potential;
            ++count;
        }
        if (count > 0) {
            potential = energy / double(count);
            _pressure = sum / double(count);
            _scatter = std::sqrt(std::max(0.0, squares / double(count) - _pressure * _pressure));
        }
    }
    double near = 0;
    for (unsigned char count : frame.neighbours) near += count;
    near /= n;
    PhaseDiagram::Phase phase = PhaseDiagram::phaseAt(s.density, s.temperature);
    const QColor phaseColour = Theme::TEXT;
    std::vector<Readouts::Item> items = {
        {"TEMPERATURE", QString("%1 K").arg(Units::kelvin(s.temperature), 0, 'f', 1), QString("T* = %1").arg(s.temperature, 0, 'f', 3), Theme::TEXT},
        {"DENSITY", QString("%1 kg/m\xc2\xb3").arg(s.density * KG_PER_M3, 0, 'f', s.density < 0.06 ? 1 : 0),
         QString("rho* = %1").arg(s.density, 0, 'f', s.density < 0.06 ? 4 : 3), Theme::TEXT},
        {"PRESSURE", _settling ? QString("-- MPa") : QString("%1 MPa").arg(Units::megapascal(_pressure), 0, 'f', std::fabs(Units::megapascal(_pressure)) < 10 ? 2 : 1),
         _settling ? QString("settling after a change of state") : QString("mean  |  fluctuation %1 MPa").arg(Units::megapascal(_scatter), 0, 'f', 1),
         _settling ? Theme::FAINT : Theme::TEXT},
        {"EQUILIBRIUM PHASE", PhaseDiagram::name(phase), "phase diagram prediction at this state", phaseColour},
        {"OBSERVED STRUCTURE", describe(frame),
         QString("Q6 %1  |  coordination %2").arg(s.order, 0, 'f', 2).arg(near, 0, 'f', 1), Theme::WHITE},
    };
    if (_hasCompanion && !_beside.empty()) {
        // the companion's potential energy, as a mean over its last moments at this state
        const Beside& now = _beside.back();
        size_t count = 0;
        double sum = 0;
        for (size_t k = _beside.size(); k-- > 0 && count < 150;) {
            const bool same = std::fabs(_beside[k].wanted - now.wanted) < 0.01 && std::fabs(_beside[k].density - now.density) < 0.005 * now.density;
            if (!same && count >= 1) break;
            sum += _beside[k].potential;
            ++count;
        }
        items.insert(items.begin() + 3, {"POTENTIAL ENERGY   MD | MC", QString("%1 | %2").arg(potential, 0, 'f', 3).arg(sum / double(count), 0, 'f', 3),
                                         "per atom, running means", Theme::TEXT});
    } else {
        // per atom, in joules: epsilon is 1.654e-21 J.  The same mean as the pressure's.
        items.insert(items.begin() + 3, {"POTENTIAL ENERGY", QString::fromUtf8("%1 \xc3\x97 10\xe2\x81\xbb\xc2\xb2\xc2\xb9 J").arg(1.654 * potential, 0, 'f', 2),
                                         QString("per atom  |  U* = %1").arg(potential, 0, 'f', 3), Theme::TEXT});
    }
    _readouts->set(items);
}
