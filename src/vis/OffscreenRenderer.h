// Draws an Open Inventor scene into a picture without any window.
//
// The scene needs a camera (MoleculeScene::withCamera() adds one).  One
// renderer can draw many pictures; it keeps its OpenGL context between them.
//
// There are two implementations of this one class.  On macOS the context is
// made with CGL (OffscreenRenderer.cpp), which needs no application object
// and no screen.  Elsewhere it is made with Qt (OffscreenRendererQt.cpp):
// that needs a QGuiApplication on a platform with OpenGL.
#ifndef OFFSCREENRENDERER_H
#define OFFSCREENRENDERER_H
#include <QColor>
#include <QImage>

class SoNode;

class OffscreenRenderer {
public:
    // Pictures of this size.  They are drawn at twice the size and scaled
    // down, which smooths the edges.
    OffscreenRenderer(int width, int height);
    ~OffscreenRenderer();
    OffscreenRenderer(const OffscreenRenderer&) = delete;
    OffscreenRenderer& operator=(const OffscreenRenderer&) = delete;

    QImage render(SoNode* scene, const QColor& background = Qt::white);

    int width() const { return _width; }
    int height() const { return _height; }

private:
    int _width, _height;
    void* _context = nullptr;        // what the implementation keeps: a CGL context, or Qt's context with its surface
    unsigned int _frame = 0, _colour = 0, _depth = 0;
    int _passes = 3;                 // the first picture needs extra passes to fill the caches
};

#endif
