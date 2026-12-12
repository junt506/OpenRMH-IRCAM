// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "thermal_image_item.h"

#include <cmath>

#include <memory>
#include <vector>

#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QQuickOpenGLUtils>

#include "ircam/live_pipeline.h"
#include "ircam/render/thermal_renderer.h"
#include "display_filter.h"
#include "live_session.h"
#include "live_view.h"

namespace ircam::app {
namespace {

// Runs on the scene graph's render thread; synchronize() copies what render() needs while the GUI thread waits.
class ImageRenderer final : public QQuickFramebufferObject::Renderer {
public:
    ~ImageRenderer() override {
        if (initialised_) renderer_.release();
    }

    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override {
        fbSize_ = size;
        return new QOpenGLFramebufferObject(size);
    }

    void synchronize(QQuickFramebufferObject* item) override {
        LiveSession* s = static_cast<ThermalImageItem*>(item)->session();
        if (!s) {
            have_ = false;
            return;
        }
        upscale_ = s->upscale();
        fixed_ = s->fixedAspect();
        rotation_ = s->rotation();
        dualOn_ = s->dualPaletteEnabled();
        dualInvert_ = s->settings().invertDual;
        dualBox_ = s->dualBox();
        const LiveFrame* f = s->lastFrame();
        if (!f) {
            have_ = false;
            return;
        }
        if (s->framesProcessed() != seen_ || s->generation() != generation_ || !have_) {
            if (s->generation() != generation_) denoise_.reset();  // a new source: start the average over
            seen_ = s->framesProcessed();
            generation_ = s->generation();
            if (s->noiseReduction()) {
                agc_ = denoise_.apply(f->agc, f->width, f->height);  // display only: the frame itself is untouched
            } else {
                agc_ = f->agc;
                denoise_.reset();
            }
            width_ = f->width;
            height_ = f->height;
            invert_ = f->invertLive;
            copy(f->livePalette, live_);
            copy(f->dualPalette, dual_);
            uploadPending_ = true;
        }
        have_ = true;
    }

    void render() override {
        auto* gl = QOpenGLContext::currentContext()->functions();
        if (!initialised_) initialised_ = renderer_.initialize();
        gl->glClearColor(0.1f, 0.1f, 0.1f, 1.0f);  // RMH_OpenGL_Winforms: the area around a fixed-aspect image
        gl->glClear(GL_COLOR_BUFFER_BIT);
        if (have_ && initialised_ && width_ > 0 && height_ > 0) {
            if (uploadPending_) {
                renderer_.uploadGray(agc_.data(), width_, height_);
                if (live_) renderer_.setPaletteTable(live_->rgb);
                if (dual_) renderer_.setDualPalette(dual_->rgb);
                uploadPending_ = false;
            }
            // The dual-palette box in image pixels (RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData).
            // Rounded like the legacy rectangles (RMH_Math_Round), so the box drawn is the box outlined.
            renderer_.setDualBox(dualOn_ && dual_ != nullptr, unsigned(std::lround(dualBox_.x())), unsigned(std::lround(dualBox_.y())),
                                 unsigned(std::lround(dualBox_.width())), unsigned(std::lround(dualBox_.height())), dualInvert_);
            renderer_.setView(rotation_, 0.0f, 0.0f, 1.0f, 1.0f);
            const bool turned = rotation_ == 90 || rotation_ == 270;  // shown H wide, W tall
            const QRect r = fitImage(fbSize_, turned ? QSize(int(height_), int(width_)) : QSize(int(width_), int(height_)), fixed_);
            renderer_.draw(r.x(), fbSize_.height() - r.y() - r.height(), r.width(), r.height(), invert_, upscale_);
        }
        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    static void copy(const PaletteTable* from, std::unique_ptr<PaletteTable>& to) {
        if (!from) {
            to.reset();
            return;
        }
        if (!to) to = std::make_unique<PaletteTable>();
        *to = *from;
    }

    render::ThermalRenderer renderer_;
    bool initialised_ = false, have_ = false, uploadPending_ = false, invert_ = false, fixed_ = true;
    bool dualOn_ = false, dualInvert_ = false;
    int rotation_ = 0;
    QRectF dualBox_;
    render::Upscale upscale_ = render::Upscale::Bilinear;
    std::uint64_t seen_ = ~std::uint64_t(0), generation_ = ~std::uint64_t(0);
    TemporalDenoise denoise_;
    std::vector<std::uint16_t> agc_;
    std::uint32_t width_ = 0, height_ = 0;
    std::unique_ptr<PaletteTable> live_, dual_;
    QSize fbSize_;
};

}  // namespace

ThermalImageItem::ThermalImageItem(QQuickItem* parent) : QQuickFramebufferObject(parent) {
    // ThermalRenderer draws for a GL default framebuffer (row 0 at the bottom); the scene graph shows an FBO texture
    // top-down, so mirror it.
    setMirrorVertically(true);
}

QQuickFramebufferObject::Renderer* ThermalImageItem::createRenderer() const { return new ImageRenderer(); }

void ThermalImageItem::setSession(LiveSession* session) {
    if (session_ == session) return;
    if (session_) disconnect(session_, nullptr, this, nullptr);
    session_ = session;
    if (session_) {
        connect(session_, &LiveSession::frameProcessed, this, [this] {
            update();
            emit imageRectChanged();
        });
        connect(session_, &LiveSession::stateChanged, this, [this] {
            update();
            emit imageRectChanged();
        });
    }
    emit sessionChanged();
    emit imageRectChanged();
    update();
}

namespace {

// The view position (0..1, row 0 at the top) of the frame position q (0..1), and back: the shader's framePosition
// (ThermalRenderer::setView) and its inverse. At 90 the image's top edge is on the left, as the original.
QPointF frameToView(QPointF q, int rotation) {
    switch (rotation) {
        case 90: return {q.y(), 1.0 - q.x()};
        case 180: return {1.0 - q.x(), 1.0 - q.y()};
        case 270: return {1.0 - q.y(), q.x()};
        default: return q;
    }
}

QPointF viewToFrame(QPointF v, int rotation) {
    switch (rotation) {
        case 90: return {1.0 - v.y(), v.x()};
        case 180: return {1.0 - v.x(), 1.0 - v.y()};
        case 270: return {v.y(), 1.0 - v.x()};
        default: return v;
    }
}

}  // namespace

int ThermalImageItem::rotation() const { return session_ ? session_->rotation() : 0; }

int ThermalImageItem::displayQuadrant(int imageQuadrant) const {
    if (imageQuadrant < 1 || imageQuadrant > 4) return imageQuadrant;
    // 90: Q1->Q2, Q2->Q3, Q3->Q4, Q4->Q1; 180: two steps; 270: three.
    const int steps = rotation() / 90;
    return (imageQuadrant - 1 + steps) % 4 + 1;
}

QRectF ThermalImageItem::imageRect() const {
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    const QSize area = size().toSize();
    if (!f) return QRectF(QPointF(0, 0), size());
    const bool turned = rotation() == 90 || rotation() == 270;
    const QSize shown = turned ? QSize(int(f->height), int(f->width)) : QSize(int(f->width), int(f->height));
    return QRectF(fitImage(area, shown, session_->fixedAspect()));
}

QPointF ThermalImageItem::imageToItem(double x, double y) const {
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    if (!f || f->width == 0 || f->height == 0) return {x, y};
    const QRectF r = imageRect();
    const QPointF v = frameToView(QPointF(x / f->width, y / f->height), rotation());
    return {r.x() + v.x() * r.width(), r.y() + v.y() * r.height()};
}

QPointF ThermalImageItem::itemToImage(double x, double y) const {
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    const QRectF r = imageRect();
    if (!f || f->width == 0 || f->height == 0 || r.width() <= 0 || r.height() <= 0) return {x, y};
    const QPointF q = viewToFrame(QPointF((x - r.x()) / r.width(), (y - r.y()) / r.height()), rotation());
    return {q.x() * f->width, q.y() * f->height};
}

QSize ThermalImageItem::frameSize() const {
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    return f ? QSize(int(f->width), int(f->height)) : QSize();
}

void ThermalImageItem::setOverlayRight(qreal x) {
    if (x == overlayRight_) return;
    overlayRight_ = x;
    emit overlayRightChanged();
}

void ThermalImageItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickFramebufferObject::geometryChange(newGeometry, oldGeometry);
    emit imageRectChanged();
    if (overlayRight_ < 0 && newGeometry.width() != oldGeometry.width()) emit overlayRightChanged();
}

}  // namespace ircam::app
