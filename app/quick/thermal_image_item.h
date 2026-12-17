// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live thermal image in the Qt Quick scene: the newest LiveFrame (AGC field and formatted palettes) drawn by the
// unchanged ThermalRenderer into this item's framebuffer object, fitted as FixedLiveViewAspectRatio says. Overlays
// map image pixels into the item with imageToItem().
#pragma once

#include <QQuickFramebufferObject>
#include <QRectF>
#include <QSize>
#include <QtQml/qqmlregistration.h>

namespace ircam::app {

class LiveSession;

class ThermalImageItem : public QQuickFramebufferObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ircam::app::LiveSession* session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(QRectF imageRect READ imageRect NOTIFY imageRectChanged)
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY frameSizeChanged)  // its own signal: a source change is no frame change
    Q_PROPERTY(int rotation READ rotation NOTIFY imageRectChanged)
    // Show only this region of the frame, in image pixels (the zoom window); empty: the whole frame.
    Q_PROPERTY(QRectF sourceRect READ sourceRect WRITE setSourceRect NOTIFY imageRectChanged)
    // Always interpolate (the zoom window's GL_LINEAR), whatever the live view's upscaling setting.
    Q_PROPERTY(bool forceLinear READ forceLinear WRITE setForceLinear NOTIFY forceLinearChanged)  // the image in pixels (0 x 0 without a frame)
    // The right edge overlay labels keep to (left of the temperature tape); the item's width unless set.
    // The width at the right edge the colour bar stands over: the image keeps clear of it as far as its margins allow.
    Q_PROPERTY(qreal coveredRight READ coveredRight WRITE setCoveredRight NOTIFY imageRectChanged)
    Q_PROPERTY(qreal overlayRight READ overlayRight WRITE setOverlayRight RESET resetOverlayRight NOTIFY overlayRightChanged)
public:
    explicit ThermalImageItem(QQuickItem* parent = nullptr);
    Renderer* createRenderer() const override;

    LiveSession* session() const { return session_; }
    void setSession(LiveSession* session);
    QRectF imageRect() const;                                      // where the image sits in the item
    QSize frameSize() const;
    qreal coveredRight() const { return coveredRight_; }
    void setCoveredRight(qreal width);
    qreal overlayRight() const { return overlayRight_ < 0 ? width() : overlayRight_; }
    void setOverlayRight(qreal x);
    void resetOverlayRight() { setOverlayRight(-1); }
    Q_INVOKABLE QPointF imageToItem(double x, double y) const;   // image pixels -> item coordinates
    Q_INVOKABLE QPointF itemToImage(double x, double y) const;   // item coordinates -> image pixels (the inverse)
    // A tracker label's quadrant (1 upper right .. 4 lower right, from its image position) on the rotated view, as
    // RMH_OpenGL_RenderCrossHairWithLabel remaps it.
    Q_INVOKABLE int displayQuadrant(int imageQuadrant) const;
    int rotation() const;  // the session's LiveViewRotationDegrees (0 without a session)
    QRectF sourceRect() const { return sourceRect_; }
    void setSourceRect(QRectF r);
    bool forceLinear() const { return forceLinear_; }
    Q_INVOKABLE int effectiveUpscale() const;  // the render::Upscale this item draws with
    void setForceLinear(bool on);

signals:
    void sessionChanged();
    void imageRectChanged();
    void frameSizeChanged();
    void overlayRightChanged();
    void forceLinearChanged();

protected:
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    LiveSession* session_ = nullptr;
    qreal overlayRight_ = -1, coveredRight_ = 0;
    QRectF sourceRect_;
    QSize notifiedFrame_;
    void checkFrameSize();
    bool forceLinear_ = false;
    QRectF shownRegion() const;  // the source rect, or the whole frame
};

}  // namespace ircam::app
