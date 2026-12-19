// Pegasus Frontend
// Copyright (C) 2026  Giorgio Longobardo
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.


#include "SecondaryScreenRenderer.h"

#include "Log.h"

#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickWindow>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#define SECONDARY_RENDERER_OPENGL
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QSurfaceFormat>
#elif QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
#define SECONDARY_RENDERER_RHI
#include <QQuickRenderTarget>
#include <rhi/qrhi.h>
#endif
// Qt 6.0 - 6.5: QRhi is not a public API yet, the feature is not available


namespace model {

#if defined(SECONDARY_RENDERER_OPENGL)

struct SecondaryScreenRenderer::Private {
    QOpenGLContext* gl = nullptr;
    QOffscreenSurface* surface = nullptr;
    QQuickRenderControl* rc = nullptr;
    QQuickWindow* window = nullptr;
    QOpenGLFramebufferObject* fbo = nullptr;
    QQuickItem* content = nullptr;

    ~Private()
    {
        // The scene graph resources have to be released with the context current
        const bool is_current = gl && surface && gl->makeCurrent(surface);
        delete content;
        if (rc && is_current)
            rc->invalidate();
        delete window;
        delete fbo;
        if (is_current)
            gl->doneCurrent();

        delete rc;
        delete surface;
        delete gl;
    }

    bool create(const QSize& size)
    {
        QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
        fmt.setDepthBufferSize(16);
        fmt.setStencilBufferSize(8);

        gl = new QOpenGLContext();
        gl->setFormat(fmt);
        if (!gl->create()) {
            Log::warning(LOGMSG("Secondary screen: could not create the OpenGL context"));
            return false;
        }

        surface = new QOffscreenSurface();
        surface->setFormat(gl->format());
        surface->create();

        rc = new QQuickRenderControl();
        window = new QQuickWindow(rc);
        window->setGeometry(0, 0, size.width(), size.height());

        if (!gl->makeCurrent(surface)) {
            Log::warning(LOGMSG("Secondary screen: could not make the OpenGL context current"));
            return false;
        }
        rc->initialize(gl);
        fbo = new QOpenGLFramebufferObject(size, QOpenGLFramebufferObject::CombinedDepthStencil);
        window->setRenderTarget(fbo);
        gl->doneCurrent();
        return true;
    }

    QImage render()
    {
        if (!gl->makeCurrent(surface))
            return QImage();

        rc->polishItems();
        rc->sync();
        rc->render();
        window->resetOpenGLState();
        const QImage frame = fbo->toImage();  // already top-down
        gl->doneCurrent();

        // On GLES this is usually RGBA8888 already, then this conversion is a no-op
        return frame.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    }
};

#elif defined(SECONDARY_RENDERER_RHI)

struct SecondaryScreenRenderer::Private {
    QQuickRenderControl* rc = nullptr;
    QQuickWindow* window = nullptr;
    QQuickItem* content = nullptr;
    std::unique_ptr<QRhiTexture> texture;
    std::unique_ptr<QRhiRenderBuffer> depth_stencil;
    std::unique_ptr<QRhiTextureRenderTarget> render_target;
    std::unique_ptr<QRhiRenderPassDescriptor> render_pass;

    ~Private()
    {
        delete content;
        render_pass.reset();
        render_target.reset();
        depth_stencil.reset();
        texture.reset();
        delete window;
        delete rc;
    }

    bool create(const QSize& size)
    {
        // The graphics API is the same as the one of the main window (by default OpenGL ES
        // on Android); QQuickRenderControl creates the matching QRhi on its own
        rc = new QQuickRenderControl();
        window = new QQuickWindow(rc);
        window->setGeometry(0, 0, size.width(), size.height());

        if (!rc->initialize()) {
            Log::warning(LOGMSG("Secondary screen: could not initialize the renderer"));
            return false;
        }

        QRhi* const rhi = rc->rhi();
        if (!rhi) {
            Log::warning(LOGMSG("Secondary screen: the current Qt Quick backend is not supported"));
            return false;
        }

        texture.reset(rhi->newTexture(QRhiTexture::RGBA8, size, 1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        depth_stencil.reset(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1));
        if (!texture->create() || !depth_stencil->create()) {
            Log::warning(LOGMSG("Secondary screen: could not create the render target"));
            return false;
        }

        QRhiTextureRenderTargetDescription rt_desc((QRhiColorAttachment(texture.get())));
        rt_desc.setDepthStencilBuffer(depth_stencil.get());
        render_target.reset(rhi->newTextureRenderTarget(rt_desc));
        render_pass.reset(render_target->newCompatibleRenderPassDescriptor());
        render_target->setRenderPassDescriptor(render_pass.get());
        if (!render_target->create()) {
            Log::warning(LOGMSG("Secondary screen: could not create the render target"));
            return false;
        }

        window->setRenderTarget(QQuickRenderTarget::fromRhiRenderTarget(render_target.get()));
        return true;
    }

    QImage render()
    {
        QRhi* const rhi = rc->rhi();

        rc->polishItems();
        rc->beginFrame();
        rc->sync();
        rc->render();

        QRhiReadbackResult readback;
        QRhiResourceUpdateBatch* const batch = rhi->nextResourceUpdateBatch();
        batch->readBackTexture(texture.get(), &readback);
        rc->commandBuffer()->resourceUpdate(batch);

        // Offscreen frames are not pipelined: the readback is complete when endFrame() returns
        rc->endFrame();

        if (readback.data.isEmpty())
            return QImage();

        const QImage wrapper(reinterpret_cast<const uchar*>(readback.data.constData()),
            readback.pixelSize.width(), readback.pixelSize.height(),
            QImage::Format_RGBA8888_Premultiplied);
        if (!rhi->isYUpInFramebuffer())
            return wrapper.copy();
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        return wrapper.flipped(Qt::Vertical);
#else
        return wrapper.mirrored();
#endif
    }
};

#else

struct SecondaryScreenRenderer::Private {
    QQuickWindow* window = nullptr;
    QQuickItem* content = nullptr;
    ~Private() { delete content; }
    bool create(const QSize&) { return false; }
    QImage render() { return QImage(); }
};

#endif


SecondaryScreenRenderer::SecondaryScreenRenderer(QObject* parent)
    : QObject(parent)
    , d(new Private())
{}

SecondaryScreenRenderer::~SecondaryScreenRenderer() = default;

bool SecondaryScreenRenderer::isSupported()
{
#if defined(SECONDARY_RENDERER_OPENGL) || defined(SECONDARY_RENDERER_RHI)
    return true;
#else
    return false;
#endif
}

bool SecondaryScreenRenderer::create(const QSize& size)
{
    Q_ASSERT(!d->window);
    if (!d->create(size))
        return false;

#if defined(SECONDARY_RENDERER_OPENGL) || defined(SECONDARY_RENDERER_RHI)
    connect(d->rc, &QQuickRenderControl::sceneChanged, this, &SecondaryScreenRenderer::updateRequested);
    connect(d->rc, &QQuickRenderControl::renderRequested, this, &SecondaryScreenRenderer::updateRequested);
#endif
    return true;
}

QQuickWindow* SecondaryScreenRenderer::window() const
{
    return d->window;
}

void SecondaryScreenRenderer::setContent(QQuickItem* item)
{
    Q_ASSERT(d->window);
    Q_ASSERT(!d->content);

    // NOTE: a parent item does not delete its child items, the item is deleted
    // explicitly in the destructor (with the graphics resources still available)
    // NOTE: the window is never shown, so the size of its content item has to be set
    // manually, otherwise the input events may not reach the items
    d->content = item;
    d->window->contentItem()->setSize(d->window->size());
    item->setParentItem(d->window->contentItem());
    item->setSize(d->window->size());
}

QImage SecondaryScreenRenderer::render()
{
    if (!d->window)
        return QImage();
    return d->render();
}

} // namespace model
