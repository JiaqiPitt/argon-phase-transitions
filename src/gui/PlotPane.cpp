#include "PlotPane.h"
#include "Plotables.h"
#include "QatPlotWidgets/CustomRangeDivider.h"
#include "QatPlotWidgets/PlotView.h"
#include "QatPlotting/PlotStream.h"
#include "Theme.h"
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QFontMetricsF>
#include <QGraphicsItemGroup>
#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QTextDocument>
#include <QToolTip>
#include <algorithm>
#include <string>
#include <cmath>

namespace {

// The typeface of the plots: for paper unless a program with a window asks for its own
std::string FAMILY = "Helvetica Neue";
double SCALE = 1.0;   // a fixed-width face is set a little smaller

// The view is never laid out for a window smaller than this; a pane too small
// for that shows it smaller still
const double SMALLEST_WIDTH = 600, SMALLEST_HEIGHT = 400;

}   // namespace

PlotPane::PlotPane(Look look, QWidget* parent) : QWidget(parent), _look(look) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    _view = new PlotView(PRectF(_x0, _x1, _y0, _y1), PlotView::LINEAR, PlotView::LINEAR, true, this);
    _view->setMinimumSize(0, 0);
    _view->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    _view->setBox(false);   // no box for statistics
    // the numbers along the axes have the hundred pixels of margin to fit in:
    // on paper they can be long (-3.9826), so they keep the size Qat gives them
    _view->xAxisFont() = font(_look == Look::DARK ? 9 : 8);
    _view->yAxisFont() = font(_look == Look::DARK ? 9 : 8);
    _view->viewport()->installEventFilter(this);
    if (_look == Look::DARK) {
        QPalette dark = palette();
        dark.setColor(QPalette::Window, Theme::BACKGROUND);
        setPalette(dark);
        setAutoFillBackground(true);
        _view->setBackgroundBrush(Theme::BACKGROUND);
        _view->setGrid(false);
        _view->setXZero(false);
        _view->setYZero(false);
        auto backdrop = std::make_unique<PlotBackdrop>();
        backdrop->panel = Theme::PANEL;
        backdrop->grid = Theme::GRID;
        backdrop->frame = Theme::FRAME;
        _backdrop = keep(std::move(backdrop));
    }
    fitView();
    numberAxes();
}

PlotPane::~PlotPane() {
    delete _view;   // before the plotables and the divisions of the axes that it points to
}

void PlotPane::setFamily(const std::string& family, double scale) {
    FAMILY = family;
    SCALE = scale;
}

QFont PlotPane::font(double points, bool bold) {
    QFont f(QString::fromStdString(FAMILY));
    f.setStyleHint(SCALE < 1.0 ? QFont::Monospace : QFont::SansSerif);
    f.setPointSizeF(points * UNIT * SCALE);
    f.setBold(bold);
    return f;
}

void PlotPane::setTitle(const QString& title) {
    setTitle(std::vector<std::pair<QString, QColor>>{{title, _look == Look::DARK ? Theme::FAINT : QColor(Qt::black)}});
}

void PlotPane::setTitle(const std::vector<std::pair<QString, QColor>>& words) {
    // type that fits on one line: the view breaks a longer title in two, and
    // the second line would lie on the plot
    QString all;
    for (const auto& word : words) all += word.first;
    const bool dark = _look == Look::DARK;
    if (dark) all = all.toUpper();
    int points = dark ? 10 : 11;
    const double room = plotArea().width();
    while (points > 7 && QFontMetricsF(font(points)).horizontalAdvance(all) / UNIT > room - 6) --points;
    if (words == _title && points == _titlePoints) return;
    _title = words;
    _titlePoints = points;

    PlotStream stream(_view->titleTextEdit());
    stream << PlotStream::Clear();
    // on the stage: small capitals at the left, like every other label there
    if (dark) stream << PlotStream::Left() << PlotStream::Family(FAMILY) << PlotStream::Size(unsigned(points * UNIT * SCALE));
    else stream << PlotStream::Center() << PlotStream::Family(FAMILY) << PlotStream::Size(unsigned(points * UNIT * SCALE));
    for (const auto& word : words) stream << PlotStream::Color(word.second) << (dark ? word.first.toUpper() : word.first).toStdString();
    stream << PlotStream::EndP();
}

double PlotPane::titleWidth() const {
    QString all;
    for (const auto& word : _title) all += word.first;
    if (_look == Look::DARK) all = all.toUpper();
    return QFontMetricsF(font(_titlePoints)).horizontalAdvance(all) / UNIT;
}

void PlotPane::setLabels(const QString& xLabel, const QString& yLabel) {
    if (xLabel == _xLabel && yLabel == _yLabel && !_xLabel.isNull()) return;
    _xLabel = xLabel.isNull() ? QString("") : xLabel;
    _yLabel = yLabel;
    const QColor colour = _look == Look::DARK ? Theme::FAINT : QColor(Qt::black);
    const bool dark = _look == Look::DARK;
    const unsigned size = unsigned((dark ? 8 : 11) * UNIT * SCALE);
    PlotStream x(_view->xLabelTextEdit());
    x << PlotStream::Clear() << PlotStream::Center() << PlotStream::Family(FAMILY) << PlotStream::Size(size) << PlotStream::Color(colour)
      << (dark ? xLabel.toUpper() : xLabel).toStdString() << PlotStream::EndP();
    PlotStream y(_view->yLabelTextEdit());
    y << PlotStream::Clear() << PlotStream::Center() << PlotStream::Family(FAMILY) << PlotStream::Size(size) << PlotStream::Color(colour)
      << (dark ? yLabel.toUpper() : yLabel).toStdString() << PlotStream::EndP();
}

bool PlotPane::setRange(double xLow, double xHigh, double yLow, double yHigh) {
    if (!(xHigh > xLow) || !(yHigh > yLow)) return false;
    if (xLow == _x0 && xHigh == _x1 && yLow == _y0 && yHigh == _y1) return false;
    _x0 = xLow;
    _x1 = xHigh;
    _y0 = yLow;
    _y1 = yHigh;
    if (_look == Look::DARK) numberAxes();   // draws the view again, too
    else _view->setRect(PRectF(_x0, _x1, _y0, _y1));
    return true;
}

void PlotPane::adopt(std::unique_ptr<Plotable> plotable) {
    _view->add(plotable.get());
    _plotables.push_back(std::move(plotable));
}

void PlotPane::redraw() {
    _view->recreate();
}

// The axes of a dark pane: round numbers in a light colour, and grid lines
// where the numbers are.  Qat's CustomRangeDivider takes a label for each.
void PlotPane::numberAxes() {
    if (_look != Look::DARK) return;
    const QRectF area = plotArea();
    size_t longest = 0;   // of the numbers up the side, which have only the margin to fit in
    auto divide = [&longest](double low, double high, int about, std::vector<double>& lines) {
        lines = ticks(low, high, about);
        if (lines.size() < 2) lines = {low, high};   // PlotView needs two divisions at least
        const double step = lines[1] - lines[0];
        auto divider = std::make_unique<CustomRangeDivider>();
        for (double value : lines) {
            QTextDocument label;
            const QString text = number(value, step);
            longest = std::max(longest, size_t(text.size()));
            label.setHtml(QString("<span style=\"color:%1\">%2</span>").arg(Theme::FAINT.name(), text));
            divider->add(value, &label);
        }
        return divider;
    };
    // the view shows the labels of the old divisions until it is drawn again,
    // so they are kept until then
    std::unique_ptr<CustomRangeDivider> oldX = std::move(_xDivider), oldY = std::move(_yDivider);
    _xDivider = divide(_x0, _x1, std::max(3, int(area.width() / 60)), _backdrop->xLines);
    longest = 0;
    _yDivider = divide(_y0, _y1, std::max(3, int(area.height() / 45)), _backdrop->yLines);
    // a long number in smaller type, or it loses its sign at the edge of the pane
    _view->yAxisFont() = font(longest <= 5 ? 9 : longest == 6 ? 8 : 7);
    _view->setXRangeDivider(_xDivider.get());
    _view->setYRangeDivider(_yDivider.get());
    _view->setRect(PRectF(_x0, _x1, _y0, _y1));
}

// The view is laid out for a pane UNIT times as large and shown that much
// smaller.
void PlotPane::fitView() {
    if (width() <= 0 || height() <= 0) return;
    _scale = std::min({1.0 / UNIT, width() / SMALLEST_WIDTH, height() / SMALLEST_HEIGHT});
    const QSize size(int(std::ceil(width() / _scale)), int(std::ceil(height() / _scale)));
    _view->setTransform(QTransform::fromScale(_scale, _scale));
    _view->setSceneRect(QRectF(QPointF(0, 0), size));   // all of it in sight: nothing to scroll
    _view->setGeometry(QRect(QPoint(0, 0), size));
    QResizeEvent now(size, size);
    _view->resizeEvent(&now);   // lays itself out at once, shown or not
}

void PlotPane::resizeEvent(QResizeEvent*) {
    fitView();
    numberAxes();
    if (!_title.empty()) setTitle(std::vector<std::pair<QString, QColor>>(_title));   // the type may fit differently now
}

QPointF PlotPane::toPlace(double x, double y) const {
    return _view->group()->sceneTransform().map(QPointF(x, y)) * _scale;
}

QPointF PlotPane::toValue(const QPointF& place) const {
    return _view->group()->sceneTransform().inverted().map(place / _scale);
}

// From what the view shows at this moment, which during a change of the axes
// is still the old range
QRectF PlotPane::plotArea() const {
    const QRectF scene = _view->group()->sceneTransform().mapRect(*_view->qrect());
    return QRectF(scene.topLeft() * _scale, scene.size() * _scale);
}

void PlotPane::setPicking(bool picking) {
    _picking = picking;
    _view->viewport()->setCursor(picking ? Qt::CrossCursor : Qt::ArrowCursor);
}

bool PlotPane::eventFilter(QObject* watched, QEvent* event) {
    if (watched != _view->viewport()) return QWidget::eventFilter(watched, event);
    switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove: {
            const QMouseEvent* mouse = static_cast<QMouseEvent*>(event);
            const bool moving = event->type() == QEvent::MouseMove;
            const bool left = moving ? bool(mouse->buttons() & Qt::LeftButton) : mouse->button() == Qt::LeftButton;
            if (_picking && left && (moving || plotArea().contains(mouse->position()))) {
                const QPointF value = toValue(mouse->position());
                emit pointed(value.x(), value.y());
            }
            return true;
        }
        case QEvent::MouseButtonRelease:
        case QEvent::Wheel:
            return true;
        case QEvent::ContextMenu:
            offerMenu(static_cast<QContextMenuEvent*>(event)->globalPos());
            return true;
        case QEvent::ToolTip:
            // the view would answer for its scene, which has nothing to say; the tip is the pane's
            if (toolTip().isEmpty()) return false;
            QToolTip::showText(static_cast<QHelpEvent*>(event)->globalPos(), toolTip(), this);
            return true;
        default:
            return false;
    }
}

void PlotPane::offerMenu(const QPoint& where) {
    QMenu menu(this);
    const QAction* copy = menu.addAction("Copy the picture");
    const QAction* save = menu.addAction("Save the picture...");
    const QAction* chosen = menu.exec(where);
    if (chosen == copy) {
        QApplication::clipboard()->setPixmap(grab());
    } else if (chosen == save) {
        const QString path = QFileDialog::getSaveFileName(this, "Save the picture", "plot.png", "Pictures (*.png)");
        if (!path.isEmpty()) grab().save(path);
    }
}

std::vector<double> PlotPane::ticks(double low, double high, int about) {
    std::vector<double> result;
    if (!(high > low)) return result;
    const double raw = (high - low) / std::max(1, about), power = std::pow(10.0, std::floor(std::log10(raw)));
    const double fraction = raw / power, step = (fraction < 1.5 ? 1 : fraction < 3.5 ? 2 : fraction < 7.5 ? 5 : 10) * power;
    for (double v = std::ceil(low / step - 1e-9) * step; v <= high + 1e-9 * step; v += step)
        result.push_back(std::fabs(v) < 1e-12 * step ? 0.0 : v);
    return result;
}

QString PlotPane::number(double value, double step) {
    const int decimals = step >= 1 ? 0 : int(std::ceil(-std::log10(step) - 1e-9));
    return QString::number(value, 'f', std::clamp(decimals, 0, 6));
}
