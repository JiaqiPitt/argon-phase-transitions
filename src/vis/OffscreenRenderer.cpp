#define GL_SILENCE_DEPRECATION
#include "OffscreenRenderer.h"
#include <Inventor/SbViewportRegion.h>
#include <Inventor/SoDB.h>
#include <Inventor/actions/SoGLRenderAction.h>
#include <Inventor/nodes/SoNode.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdexcept>

OffscreenRenderer::OffscreenRenderer(int width, int height) : _width(width), _height(height) {
    if (!SoDB::isInitialized()) SoDB::init();

    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, CGLPixelFormatAttribute(24),
                                            kCGLPFADepthSize, CGLPixelFormatAttribute(24), CGLPixelFormatAttribute(0)};
    CGLPixelFormatObj format = nullptr;
    GLint formats = 0;
    CGLChoosePixelFormat(attributes, &format, &formats);
    CGLContextObj context = nullptr;
    if (!format || CGLCreateContext(format, nullptr, &context) != kCGLNoError)
        throw std::runtime_error("OffscreenRenderer: no OpenGL context");
    CGLDestroyPixelFormat(format);
    _context = context;
    CGLSetCurrentContext(context);

    const int w = 2 * _width, h = 2 * _height;
    glGenFramebuffersEXT(1, &_frame);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, _frame);
    glGenRenderbuffersEXT(1, &_colour);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, _colour);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, w, h);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, _colour);
    glGenRenderbuffersEXT(1, &_depth);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, _depth);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, _depth);
    if (glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT)
        throw std::runtime_error("OffscreenRenderer: the frame buffer is not complete");
    CGLSetCurrentContext(nullptr);
}

OffscreenRenderer::~OffscreenRenderer() {
    CGLContextObj context = static_cast<CGLContextObj>(_context);
    CGLSetCurrentContext(context);
    glDeleteRenderbuffersEXT(1, &_colour);
    glDeleteRenderbuffersEXT(1, &_depth);
    glDeleteFramebuffersEXT(1, &_frame);
    CGLSetCurrentContext(nullptr);
    CGLDestroyContext(context);
}

QImage OffscreenRenderer::render(SoNode* scene, const QColor& background) {
    CGLContextObj before = CGLGetCurrentContext();
    CGLSetCurrentContext(static_cast<CGLContextObj>(_context));
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, _frame);

    const int w = 2 * _width, h = 2 * _height;
    glViewport(0, 0, w, h);
    glEnable(GL_DEPTH_TEST);
    SbViewportRegion region(static_cast<short>(w), static_cast<short>(h));
    SoGLRenderAction action(region);
    for (int pass = 0; pass < _passes; ++pass) {
        glClearColor(float(background.redF()), float(background.greenF()), float(background.blueF()), 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        action.apply(scene);
    }
    _passes = 1;
    glFinish();

    QImage image(w, h, QImage::Format_RGBA8888);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, image.bits());
    CGLSetCurrentContext(before);
    return image.flipped(Qt::Vertical).scaled(_width, _height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
