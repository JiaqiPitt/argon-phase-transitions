// The same class as in OffscreenRenderer.cpp, for systems without CGL (Linux):
// the OpenGL context comes from Qt, on a surface that is never shown, and the
// picture is drawn into a frame buffer object.  It needs a QGuiApplication on
// a platform that has OpenGL (xcb with a display, or EGL); Qt's "offscreen"
// platform has none.
#include "OffscreenRenderer.h"
#include <Inventor/SbViewportRegion.h>
#include <Inventor/SoDB.h>
#include <Inventor/actions/SoGLRenderAction.h>
#include <Inventor/elements/SoGLCacheContextElement.h>
#include <Inventor/nodes/SoNode.h>
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <memory>
#include <stdexcept>

namespace {

struct Target {
    QOffscreenSurface surface;
    QOpenGLContext context;
    std::unique_ptr<QOpenGLFramebufferObject> frame;
    uint32_t cache = 0;   // Open Inventor keeps what it has sent to OpenGL per context
};

}   // namespace

OffscreenRenderer::OffscreenRenderer(int width, int height) : _width(width), _height(height) {
    if (!QGuiApplication::instance()) throw std::runtime_error("OffscreenRenderer: there is no QGuiApplication");
    if (!SoDB::isInitialized()) SoDB::init();

    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(2, 1);   // Open Inventor draws with the fixed pipeline
    format.setProfile(QSurfaceFormat::CompatibilityProfile);
    format.setDepthBufferSize(24);

    auto target = std::make_unique<Target>();
    target->surface.setFormat(format);
    target->surface.create();
    target->context.setFormat(format);
    if (!target->surface.isValid() || !target->context.create() || !target->context.makeCurrent(&target->surface))
        throw std::runtime_error("OffscreenRenderer: no OpenGL context (Qt's offscreen platform has none; use xcb or EGL)");
    QOpenGLFramebufferObjectFormat buffers;
    buffers.setAttachment(QOpenGLFramebufferObject::Depth);
    target->frame = std::make_unique<QOpenGLFramebufferObject>(2 * _width, 2 * _height, buffers);
    const bool complete = target->frame->isValid();
    target->cache = SoGLCacheContextElement::getUniqueCacheContext();
    target->context.doneCurrent();
    if (!complete) throw std::runtime_error("OffscreenRenderer: the frame buffer is not complete");
    _context = target.release();
}

OffscreenRenderer::~OffscreenRenderer() {
    Target* target = static_cast<Target*>(_context);
    if (!target) return;
    target->context.makeCurrent(&target->surface);
    target->frame.reset();
    target->context.doneCurrent();
    delete target;
}

QImage OffscreenRenderer::render(SoNode* scene, const QColor& background) {
    Target* target = static_cast<Target*>(_context);
    QOpenGLContext* before = QOpenGLContext::currentContext();
    QSurface* surfaceBefore = before ? before->surface() : nullptr;
    target->context.makeCurrent(&target->surface);
    target->frame->bind();
    QOpenGLFunctions* gl = target->context.functions();

    const int w = 2 * _width, h = 2 * _height;
    gl->glViewport(0, 0, w, h);
    gl->glEnable(GL_DEPTH_TEST);
    SbViewportRegion region(static_cast<short>(w), static_cast<short>(h));
    SoGLRenderAction action(region);
    action.setCacheContext(target->cache);
    for (int pass = 0; pass < _passes; ++pass) {
        gl->glClearColor(float(background.redF()), float(background.greenF()), float(background.blueF()), 1.0f);
        gl->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        action.apply(scene);
    }
    _passes = 1;
    gl->glFinish();
    QImage image = target->frame->toImage().convertToFormat(QImage::Format_RGBA8888);
    target->frame->release();
    if (before) before->makeCurrent(surfaceBefore);
    else target->context.doneCurrent();
    return image.scaled(_width, _height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
