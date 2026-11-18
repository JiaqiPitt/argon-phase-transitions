#include "MoleculeViewer.h"
#include <Inventor/Qt/viewers/SoQtExaminerViewer.h>
#include <Inventor/SbColor.h>
#include <Inventor/nodes/SoCamera.h>
#include <Inventor/nodes/SoSeparator.h>
#include <Inventor/SoSceneManager.h>
#include <QCoreApplication>
#include <QMouseEvent>
#include <QWindow>
#include <QVBoxLayout>
#include <algorithm>

MoleculeViewer::MoleculeViewer(QWidget* parent) : QWidget(parent) {
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    _scene.setBoxColour({0.55f, 0.62f, 0.78f});
    _viewer = new SoQtExaminerViewer(this);
    _viewer->setSceneGraph(_scene.root());
    _viewer->setBackgroundColor(SbColor(0.0f, 0.0f, 0.0f));
    layout->addWidget(_viewer->getWidget(), 1);
    // SoQt draws in a widget, or a native window, of its own making, which it may
    // make anew; so the double click is looked for among all events of the application
    QCoreApplication::instance()->installEventFilter(this);
}

// A double click on the picture: which atom is there?  The event is taken
// by where on the screen it happened, whatever object it was sent to.
bool MoleculeViewer::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() != QEvent::MouseButtonDblClick || !_picked || !isVisible()) return QWidget::eventFilter(watched, event);
    const QMouseEvent* mouse = static_cast<const QMouseEvent*>(event);
    if (mouse->button() != Qt::LeftButton) return QWidget::eventFilter(watched, event);
    // only what lies under this widget in its own window: a widget inside it, or the window that carries it
    if (QWidget* widget = qobject_cast<QWidget*>(watched)) {
        if (widget != this && !isAncestorOf(widget)) return QWidget::eventFilter(watched, event);
    } else if (!qobject_cast<QWindow*>(watched) || !isActiveWindow()) {
        return QWidget::eventFilter(watched, event);
    }
    const QWidget* canvas = _viewer->getGLWidget() ? _viewer->getGLWidget() : this;
    const QPointF at = canvas->mapFromGlobal(mouse->globalPosition());
    if (canvas->width() <= 0 || canvas->height() <= 0 || !QRectF(canvas->rect()).contains(at) || !_viewer->getSceneManager())
        return QWidget::eventFilter(watched, event);
    // the viewport is in pixels of the screen, the mouse in points of the widget, with y downwards
    const SbVec2s pixels = _viewer->getViewportRegion().getViewportSizePixels();
    const double sx = double(pixels[0]) / canvas->width(), sy = double(pixels[1]) / canvas->height();
    const int x = int(at.x() * sx), y = int((canvas->height() - 1 - at.y()) * sy);
    _picked(_scene.pick(_viewer->getSceneManager()->getSceneGraph(), pixels[0], pixels[1], x, y, 4.0 * sx));
    return true;
}

MoleculeViewer::~MoleculeViewer() {
    delete _viewer;
}

// Half of sigma, whatever the box: an atom is as large in a gas as in a crystal
double MoleculeViewer::radiusFor(double) {
    return 0.5;
}

void MoleculeViewer::showFrame(const Frame& frame, Colouring colouring) {
    _scene.setAtomRadius(radiusFor(frame.boxLength));
    _scene.showAtoms(frame.positions, frame.boxLength);
    _scene.colourAtoms(AtomColours::of(frame, colouring));
    if (!_framed && !frame.positions.empty()) {
        _viewer->viewAll();
        // viewAll leaves a wide margin; the box may come nearer
        if (SoCamera* camera = _viewer->getCamera()) camera->position.setValue(0.82f * camera->position.getValue());
        _framed = true;
    }
}

void MoleculeViewer::showAtoms(const std::vector<Eigen::Vector3d>& positions, double boxLength) {
    _scene.setAtomRadius(radiusFor(boxLength));
    _scene.showAtoms(positions, boxLength);
    _scene.colourAtoms({});
    if (!_framed && !positions.empty()) {
        _viewer->viewAll();
        // viewAll leaves a wide margin; the box may come nearer
        if (SoCamera* camera = _viewer->getCamera()) camera->position.setValue(0.82f * camera->position.getValue());
        _framed = true;
    }
}
