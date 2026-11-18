#include "Intro.h"
#include "Theme.h"
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <algorithm>
#include <cmath>

// ------------------------------------------------- the veil over the page

// Dims the page and leaves one rectangle clear, with a line round it and a
// second line that breathes.  It only paints: the mouse goes through it.
class Intro::Veil : public QWidget {
public:
    explicit Veil(QWidget* page) : QWidget(page) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        _pulse = new QTimer(this);
        connect(_pulse, &QTimer::timeout, this, [this] {
            _phase += 0.035;
            if (_phase > 1) _phase -= 1;
            update();
        });
    }
    void light(const QRectF& where) {
        _lit = where;
        update();
    }
    QRectF lit() const { return _lit; }
    void breathe(bool on) {
        if (on) _pulse->start(33);
        else _pulse->stop();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath dark;
        dark.addRect(rect());
        QPainterPath clear;
        clear.addRect(_lit);
        painter.fillPath(dark.subtracted(clear), QColor(0, 0, 0, 185));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Theme::ACCENT, 1));
        painter.drawRect(_lit);
        // the second line: grows out of the first and fades
        const double grow = 14 * _phase;
        QColor fading = Theme::ACCENT;
        fading.setAlphaF(0.7 * (1 - _phase));
        painter.setPen(QPen(fading, 1));
        painter.drawRect(_lit.adjusted(-grow, -grow, grow, grow));
    }

private:
    QRectF _lit;
    double _phase = 0;
    QTimer* _pulse;
};

// ------------------------------------------------- the tour

Intro::Intro(QWidget* page, std::vector<Step> steps) : QObject(page), _page(page), _steps(std::move(steps)) {
    _veil = new Veil(page);
    _veil->hide();

    _card = new QFrame(page);
    _card->setObjectName("introCard");
    _card->setStyleSheet("#introCard { background: #000000; border: 1px solid #343a46; }");
    _card->setFixedWidth(340);
    _count = new QLabel;
    _count->setFont(Theme::caps(8));
    _count->setStyleSheet("color: #00c4ff;");
    _title = new QLabel;
    _title->setFont(Theme::caps(12));
    _title->setStyleSheet("color: #eceff4;");
    _text = new QLabel;
    _text->setWordWrap(true);
    _text->setFont(Theme::font(12));
    _text->setStyleSheet("color: #b4bac6;");
    _task = new QLabel;
    _task->setWordWrap(true);
    _task->setFont(Theme::caps(9));
    _task->setStyleSheet("color: #00c4ff;");
    _next = new QPushButton("NEXT");
    _next->setProperty("kind", "primary");
    _next->setFont(Theme::caps(9));
    _next->setCursor(Qt::PointingHandCursor);
    QPushButton* leave = new QPushButton("SKIP");
    leave->setFont(Theme::caps(9));
    leave->setCursor(Qt::PointingHandCursor);
    connect(_next, &QPushButton::clicked, this, &Intro::next);
    connect(leave, &QPushButton::clicked, this, &Intro::skip);
    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(leave);
    buttons->addStretch(1);
    buttons->addWidget(_next);
    QVBoxLayout* layout = new QVBoxLayout(_card);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(9);
    layout->addWidget(_count);
    layout->addWidget(_title);
    layout->addWidget(_text);
    layout->addWidget(_task);
    layout->addSpacing(4);
    layout->addLayout(buttons);
    _card->hide();

    _move = new QVariantAnimation(this);
    _move->setDuration(420);
    _move->setEasingCurve(QEasingCurve::InOutCubic);
    connect(_move, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) { _veil->light(value.toRectF()); });

    page->installEventFilter(this);
}

void Intro::start() {
    if (_steps.empty()) return;
    _active = true;
    _veil->setGeometry(_page->rect());
    _veil->light(QRectF(_page->rect().center(), QSizeF(1, 1)));   // the light opens from the middle
    _veil->show();
    _veil->raise();
    _veil->breathe(true);
    _card->show();
    _card->raise();
    show(0);
}

void Intro::show(int step) {
    _step = step;
    emit at(step);
    const Step& s = _steps[size_t(step)];
    _count->setText(QString("%1 / %2").arg(step + 1, 2, 10, QChar('0')).arg(_steps.size(), 2, 10, QChar('0')));
    _title->setText(s.title.toUpper());
    _text->setText(s.text);
    _task->setText(s.task.toUpper());
    _task->setVisible(!s.task.isEmpty());
    _next->setText(step + 1 == int(_steps.size()) ? "DONE" : "NEXT");
    _card->adjustSize();
    _move->stop();
    _move->setStartValue(_veil->lit());
    _move->setEndValue(QRectF(s.where ? s.where() : _page->rect()));
    _move->start();
    place();
}

// The card goes beside the lit part, wherever there is room for it, and never
// over the part of the page that must stay clear: the 3D view of the atoms is
// drawn by OpenGL in a surface of its own, on top of any widget laid over it,
// so a card placed there would be hidden.
void Intro::place() {
    if (!_active) return;
    const Step& s = _steps[size_t(_step)];
    const QRect lit = s.where ? s.where() : _page->rect(), page = _page->rect().adjusted(8, 8, -8, -8);
    const QRect clear = _keepClear ? _keepClear() : QRect();
    const QSize card = _card->size();   // as show() has just sized it
    const int gap = 18;
    const QPoint places[] = {
        QPoint(lit.right() + gap, lit.top()),                                    // to the right
        QPoint(lit.left() - gap - card.width(), lit.top()),                      // to the left
        QPoint(lit.right() - card.width(), lit.top() - gap - card.height()),     // above, at its right end
        QPoint(lit.left(), lit.top() - gap - card.height()),                     // above, at its left end
        QPoint(lit.right() - card.width(), lit.bottom() + gap),                  // below, at its right end
        QPoint(lit.left(), lit.bottom() + gap),                                  // below, at its left end
    };
    QPoint at = places[0];
    bool found = false;
    for (QPoint place : places) {
        // pushed back into the page if it sticks out, then it must cover neither the lit part nor the clear one
        place.setX(std::clamp(place.x(), page.left(), std::max(page.left(), page.right() - card.width())));
        place.setY(std::clamp(place.y(), page.top(), std::max(page.top(), page.bottom() - card.height())));
        const QRect there(place, card);
        if (there.intersects(lit) || (!clear.isEmpty() && there.intersects(clear))) continue;
        at = place;
        found = true;
        break;
    }
    if (!found) {   // nowhere quite right: the corner farthest from what must stay clear
        at = QPoint(page.right() - card.width(), page.top());
        if (!clear.isEmpty() && QRect(at, card).intersects(clear)) at = QPoint(page.left(), page.top());
    }
    _card->move(at);
    _card->raise();
}

QRect Intro::cardArea() const {
    return _card->geometry();
}

void Intro::next() {
    if (!_active) return;
    if (_step + 1 >= int(_steps.size())) skip();
    else show(_step + 1);
}

void Intro::skip() {
    _active = false;
    _move->stop();
    _veil->breathe(false);
    _veil->hide();
    _card->hide();
    emit at(-1);
}

void Intro::happened(Event event) {
    if (_active && event != Event::NONE && _steps[size_t(_step)].waitsFor == event) next();
}

bool Intro::eventFilter(QObject* watched, QEvent* event) {
    if (watched == _page && _active) {
        if (event->type() == QEvent::Resize) {
            _veil->setGeometry(_page->rect());
            const Step& s = _steps[size_t(_step)];
            _move->stop();
            _veil->light(QRectF(s.where ? s.where() : _page->rect()));
            place();
        } else if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            skip();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}
