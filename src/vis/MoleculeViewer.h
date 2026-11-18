// Visualization: a widget that shows the atoms in an Open Inventor examiner
// viewer.  Drag to turn the box, scroll to zoom.
//
// SoQt::init() must have been called before the first MoleculeViewer is made.
#ifndef MOLECULEVIEWER_H
#define MOLECULEVIEWER_H
#include "AtomColours.h"
#include "Frame.h"
#include "MoleculeScene.h"
#include <QWidget>
#include <functional>
#include <vector>

class SoQtExaminerViewer;

class MoleculeViewer : public QWidget {
public:
    explicit MoleculeViewer(QWidget* parent = nullptr);
    ~MoleculeViewer() override;

    // Shows a frame with its atoms coloured in the given way.  In a big box
    // (a gas) the atoms are drawn larger than life so that they can be seen.
    void showFrame(const Frame& frame, Colouring colouring);

    // The same for bare positions, all atoms alike
    void showAtoms(const std::vector<Eigen::Vector3d>& positions, double boxLength);

    MoleculeScene& scene() { return _scene; }

    // Called with the number of the atom that is double-clicked, -1 for a
    // double click on nothing.  (Dragging turns the box, so a single click
    // cannot mean anything else.)
    void onPick(std::function<void(int)> picked) { _picked = std::move(picked); }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

public:

    // The radius the atoms are drawn with, in sigma: 0.5, their true size (the
    // distance at which two of them begin to repel is sigma)
    static double radiusFor(double boxLength);

private:
    MoleculeScene _scene;
    SoQtExaminerViewer* _viewer;
    std::function<void(int)> _picked;
    bool _framed = false;     // the camera has been set to see the whole box
};

#endif
