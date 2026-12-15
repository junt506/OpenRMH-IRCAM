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

#include <QPointer>
#include <QQuickFramebufferObject>
#include <QtQml/qqmlregistration.h>

#include "surface_model.h"

namespace ircam::app {

class SurfaceView : public QQuickFramebufferObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ircam::app::SurfaceModel* model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int pointsDrawn READ pointsDrawn)  // tests: points in the last Point Mode frame
    Q_PROPERTY(bool smoothDrawn READ smoothDrawn)  // tests: the last frame drew the Smooth Surface
public:
    explicit SurfaceView(QQuickItem* parent = nullptr);
    Renderer* createRenderer() const override;
    SurfaceModel* model() const { return model_; }
    void setModel(SurfaceModel* model);
    int pointsDrawn() const { return pointsDrawn_.load(); }
    bool smoothDrawn() const { return smoothDrawn_.load(); }
    std::atomic<int> pointsDrawn_{0};  // written by the renderer
    std::atomic<bool> smoothDrawn_{false};

signals:
    void modelChanged();

private:
    QPointer<SurfaceModel> model_;
    QMetaObject::Connection updated_;
};

}  // namespace ircam::app
