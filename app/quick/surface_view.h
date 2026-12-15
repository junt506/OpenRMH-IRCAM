// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 3D surface's drawing surface (surface design 2026-12-14): the core's mesh (surfaceMesh) drawn with the core's
// matrices (surfaceMvp) in an OpenGL 3.3 core framebuffer object, as RMH_OpenGL_RenderSurfacePlot: background
// (35,35,35), depth test, flat-coloured quads, point / line / fill polygon modes with their sizes; or, with Smooth
// Surface (an addition), the smooth, lit grid (surfaceSmoothMesh). Point Mode draws the
// vertices as points (not glPolygonMode(GL_POINT), which some laptop drivers ignore), sized in device pixels.
#pragma once

#include <atomic>
#include <memory>
#include <mutex>

#include <QPointer>
#include <QQuickFramebufferObject>
#include <QtQml/qqmlregistration.h>

#include "surface_model.h"

namespace ircam::app {

class SurfaceView;

// How the renderer (render thread) posts a pick to its view: the view clears `item` when it goes, under the lock, so a
// post never reaches a view being destroyed.
struct SurfacePickChannel {
    std::mutex lock;
    SurfaceView* item = nullptr;
};

class SurfaceView : public QQuickFramebufferObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ircam::app::SurfaceModel* model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int pointsDrawn READ pointsDrawn)  // tests: points in the last Point Mode frame
    Q_PROPERTY(bool smoothDrawn READ smoothDrawn)  // tests: the last frame drew the Smooth Surface
    // The 3D read-out (2026-12-15): the mouse in item pixels ((-1, -1): none) and the image pixel drawn there ((-1, -1):
    // none, the background), read from the depth buffer after each draw.
    Q_PROPERTY(QPointF hoverPoint READ hoverPoint WRITE setHoverPoint NOTIFY hoverPointChanged)
    Q_PROPERTY(QPoint pickedPixel READ pickedPixel NOTIFY pickedPixelChanged)
public:
    explicit SurfaceView(QQuickItem* parent = nullptr);
    ~SurfaceView() override;
    std::shared_ptr<SurfacePickChannel> pickChannel() const { return channel_; }
    Renderer* createRenderer() const override;
    SurfaceModel* model() const { return model_; }
    void setModel(SurfaceModel* model);
    int pointsDrawn() const { return pointsDrawn_.load(); }
    bool smoothDrawn() const { return smoothDrawn_.load(); }
    QPointF hoverPoint() const { return hover_; }
    void setHoverPoint(const QPointF& p);
    QPoint pickedPixel() const { return picked_; }
    void setPickedPixel(const QPoint& p);  // from the renderer, on the GUI thread
    std::atomic<int> pointsDrawn_{0};  // written by the renderer
    std::atomic<bool> smoothDrawn_{false};

signals:
    void modelChanged();
    void hoverPointChanged();
    void pickedPixelChanged();

private:
    QPointer<SurfaceModel> model_;
    QPointF hover_{-1, -1};
    QPoint picked_{-1, -1};
    std::shared_ptr<SurfacePickChannel> channel_ = std::make_shared<SurfacePickChannel>();
    QMetaObject::Connection updated_;
};

}  // namespace ircam::app
