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
        auto* self = static_cast<ThermalImageItem*>(item);
        source_ = self->sourceRect();
        covered_ = self->width() > 0 ? self->coveredRight() / self->width() : 0.0;
        upscale_ = static_cast<render::Upscale>(self->effectiveUpscale());
        dualOn_ = s->dualPaletteEnabled();
        dualInvert_ = s->settings().invertDual;
        dualBox_ = s->dualBox();
        if (s->ultraResolution() != ultra_) {
            ultra_ = s->ultraResolution();
            uploadPending_ = true;
        }
        const LiveFrame* f = s->lastFrame();
        if (!f) {
            have_ = false;
            return;
        }
        if (s->framesProcessed() != seen_ || s->generation() != generation_ || !have_) {
            seen_ = s->framesProcessed();
            generation_ = s->generation();
            agc_ = f->agc;  // Clear view, when on, has already cleaned it (LivePipeline)
            width_ = f->width;
            height_ = f->height;
            invert_ = f->invertLive;
            copy(f->livePalette, live_);
            copy(f->dualPalette, dual_);
            uploadPending_ = true;
        }
        if (uploadPending_ && ultra_) ultraData_ = s->ultraGray();  // made once per frame, shared by every view
        have_ = true;
    }

    void render() override {
        auto* gl = QOpenGLContext::currentContext()->functions();
        if (!initialised_) initialised_ = renderer_.initialize();
        gl->glClearColor(0.1f, 0.1f, 0.1f, 1.0f);  // RMH_OpenGL_Winforms: the area around a fixed-aspect image
        gl->glClear(GL_COLOR_BUFFER_BIT);
        if (have_ && initialised_ && width_ > 0 && height_ > 0) {
            // Ultra Resolution: the original's 2x bilinear image (RMH_ThermalViewer_SecondaryProcessingSequence) is what
            // the renderer maps and upscales; the dual box is on its pixels (x2). Region and fit stay in image units.
            const unsigned k = ultra_ ? kUltraResolutionScale : 1;
            if (uploadPending_) {
                if (ultra_ && ultraData_.size() == std::size_t(width_) * k * height_ * k) {
                    renderer_.uploadGray(ultraData_.data(), width_ * k, height_ * k);
                } else if (ultra_) {  // not made for this frame's size: native until the next frame (k stays)
                    const auto ultra = ultraResolutionGray(agc_, width_, height_);
                    renderer_.uploadGray(ultra.data(), width_ * k, height_ * k);
                } else {
                    renderer_.uploadGray(agc_.data(), width_, height_);
                }
                if (live_) renderer_.setPaletteTable(live_->rgb);
                if (dual_) renderer_.setDualPalette(dual_->rgb);
                uploadPending_ = false;
            }
            // The dual-palette box in image pixels (RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData).
            // Rounded like the legacy rectangles (RMH_Math_Round), so the box drawn is the box outlined.
            renderer_.setDualBox(dualOn_ && dual_ != nullptr, unsigned(std::lround(dualBox_.x())) * k, unsigned(std::lround(dualBox_.y())) * k,
                                 unsigned(std::lround(dualBox_.width())) * k, unsigned(std::lround(dualBox_.height())) * k, dualInvert_);
            // The region shown: the source rect (the zoom window) clipped to the frame, or the whole frame.
            const QRectF frame(0, 0, width_, height_);
            const QRectF region = source_.isEmpty() ? frame : source_.intersected(frame);
            const QRectF shown = region.isEmpty() ? frame : region;
            renderer_.setView(rotation_, float(shown.left() / width_), float(shown.top() / height_), float(shown.right() / width_),
                              float(shown.bottom() / height_));
            const bool turned = rotation_ == 90 || rotation_ == 270;  // shown H wide, W tall
            const QSize size = QSize(int(std::lround(shown.width())), int(std::lround(shown.height())));
            const QRect r = fitImage(fbSize_, turned ? size.transposed() : size, fixed_, int(std::lround(covered_ * fbSize_.width())));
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
    bool initialised_ = false, have_ = false, uploadPending_ = false, invert_ = false, fixed_ = true, ultra_ = false;
    bool dualOn_ = false, dualInvert_ = false;
    int rotation_ = 0;
    QRectF dualBox_, source_;
    double covered_ = 0.0;  // the share of the width under the colour bar
    render::Upscale upscale_ = render::Upscale::Bilinear;
    std::uint64_t seen_ = ~std::uint64_t(0), generation_ = ~std::uint64_t(0);
    std::vector<std::uint16_t> agc_, ultraData_;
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
            checkFrameSize();
        });
        connect(session_, &LiveSession::stateChanged, this, [this] {
            update();
            emit imageRectChanged();
            checkFrameSize();
        });
    }
    emit sessionChanged();
    emit imageRectChanged();
    checkFrameSize();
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

QRectF ThermalImageItem::shownRegion() const {
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    if (!f) return {};
    const QRectF frame(0, 0, f->width, f->height);
    const QRectF region = sourceRect_.isEmpty() ? frame : sourceRect_.intersected(frame);
    return region.isEmpty() ? frame : region;
}

void ThermalImageItem::setSourceRect(QRectF r) {
    if (r == sourceRect_) return;
    sourceRect_ = r;
    update();
    emit imageRectChanged();
}

int ThermalImageItem::effectiveUpscale() const {
    if (!session_) return int(render::Upscale::Nearest);
    const render::Upscale u = session_->upscale();
    // The zoom window interpolates (GL_LINEAR) at least: the chosen upscaler when there is one, never nearest.
    return int(forceLinear_ && u == render::Upscale::Nearest ? render::Upscale::Bilinear : u);
}

void ThermalImageItem::setForceLinear(bool on) {
    if (on == forceLinear_) return;
    forceLinear_ = on;
    update();
    emit forceLinearChanged();
}

QRectF ThermalImageItem::imageRect() const {
    const QRectF shown = shownRegion();
    if (shown.isEmpty()) return QRectF(QPointF(0, 0), size());
    const bool turned = rotation() == 90 || rotation() == 270;
    const QSize s(int(std::lround(shown.width())), int(std::lround(shown.height())));
    return QRectF(fitImage(size().toSize(), turned ? s.transposed() : s, session_->fixedAspect(), int(std::lround(coveredRight_))));
}

QPointF ThermalImageItem::imageToItem(double x, double y) const {
    const QRectF shown = shownRegion();
    if (shown.isEmpty()) return {x, y};
    const QRectF r = imageRect();
    const QPointF v = frameToView(QPointF((x - shown.x()) / shown.width(), (y - shown.y()) / shown.height()), rotation());
    return {r.x() + v.x() * r.width(), r.y() + v.y() * r.height()};
}

QPointF ThermalImageItem::itemToImage(double x, double y) const {
    const QRectF shown = shownRegion();
    const QRectF r = imageRect();
    if (shown.isEmpty() || r.width() <= 0 || r.height() <= 0) return {x, y};
    const QPointF q = viewToFrame(QPointF((x - r.x()) / r.width(), (y - r.y()) / r.height()), rotation());
    return {shown.x() + q.x() * shown.width(), shown.y() + q.y() * shown.height()};
}

void ThermalImageItem::checkFrameSize() {
    const QSize now = frameSize();
    if (now == notifiedFrame_) return;
    notifiedFrame_ = now;
    emit frameSizeChanged();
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

void ThermalImageItem::setCoveredRight(qreal width) {
    if (width == coveredRight_) return;
    coveredRight_ = width;
    update();
    emit imageRectChanged();
}

void ThermalImageItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickFramebufferObject::geometryChange(newGeometry, oldGeometry);
    emit imageRectChanged();
    if (overlayRight_ < 0 && newGeometry.width() != oldGeometry.width()) emit overlayRightChanged();
}

}  // namespace ircam::app
