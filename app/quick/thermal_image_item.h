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
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY imageRectChanged)  // the image in pixels (0 x 0 without a frame)
    // The right edge overlay labels keep to (left of the temperature tape); the item's width unless set.
    Q_PROPERTY(qreal overlayRight READ overlayRight WRITE setOverlayRight RESET resetOverlayRight NOTIFY overlayRightChanged)
public:
    explicit ThermalImageItem(QQuickItem* parent = nullptr);
    Renderer* createRenderer() const override;

    LiveSession* session() const { return session_; }
    void setSession(LiveSession* session);
    QRectF imageRect() const;                                      // where the image sits in the item
    QSize frameSize() const;
    qreal overlayRight() const { return overlayRight_ < 0 ? width() : overlayRight_; }
    void setOverlayRight(qreal x);
    void resetOverlayRight() { setOverlayRight(-1); }
    Q_INVOKABLE QPointF imageToItem(double x, double y) const;   // image pixels -> item coordinates
    Q_INVOKABLE QPointF itemToImage(double x, double y) const;   // item coordinates -> image pixels (the inverse)

signals:
    void sessionChanged();
    void imageRectChanged();
    void overlayRightChanged();

protected:
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    LiveSession* session_ = nullptr;
    qreal overlayRight_ = -1;
};

}  // namespace ircam::app
