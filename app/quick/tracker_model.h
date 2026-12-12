// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Max/Min/Center tracker crosshairs of the viewfinder (design §5.6). Each frame gives a measured position; the
// crosshair's target is the sticky choice refined between pixels, and the crosshair glides there at the display rate.
// The label is always the frame's measured extreme ("Max: 33.580 °C"). "Exact tracking (original)" turns glide and
// stickiness off: the crosshair then sits on the frame's Tmax/Tmin pixel, as the original draws it.
#pragma once

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "tracker_motion.h"

namespace ircam::app {

class LiveSession;

class Tracker : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("provided by TrackerModel")
    Q_PROPERTY(QPointF position READ position NOTIFY changed)  // smoothed, image pixels
    Q_PROPERTY(QPointF target READ target NOTIFY changed)      // where it glides to
    Q_PROPERTY(QPointF measured READ measured NOTIFY changed)  // the frame's measured position
    Q_PROPERTY(QString label READ label NOTIFY changed)
    Q_PROPERTY(bool visible READ isVisible NOTIFY changed)
    Q_PROPERTY(QColor colour READ colour CONSTANT)
    Q_PROPERTY(int quadrant READ quadrant NOTIFY changed)      // 1..4 as RMH_OpenGL_RenderCrossHairWithLabel
public:
    Tracker(QColor colour, QObject* parent = nullptr) : QObject(parent), colour_(colour) {}

    QPointF position() const { return spring_.position(); }
    QPointF target() const { return spring_.target(); }
    QPointF measured() const { return measured_; }
    const QString& label() const { return label_; }
    bool isVisible() const { return visible_; }
    QColor colour() const { return colour_; }
    int quadrant() const { return quadrant_; }

    // The quadrant of `pos` in a frame (1 upper right, 2 upper left, 3 lower left, 4 lower right; on a border the
    // later one wins, as the legacy checks run in order), keeping `current` while pos is within 4 pixels of it.
    static int quadrantFor(QPointF pos, QSizeF frame, int current);

signals:
    void changed();

private:
    friend class TrackerModel;
    Spring spring_;
    QPointF measured_;
    QString label_;
    QColor colour_;
    bool visible_ = false, placed_ = false;
    int quadrant_ = 0;
};

class TrackerModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("provided by the application")
    Q_PROPERTY(ircam::app::Tracker* maximum READ maximum CONSTANT)
    Q_PROPERTY(ircam::app::Tracker* minimum READ minimum CONSTANT)
    Q_PROPERTY(ircam::app::Tracker* centre READ centre CONSTANT)
    // The zoom window's Max/Min (split view): the zoom box's extremes with the same sticky, sub-pixel, gliding motion.
    Q_PROPERTY(ircam::app::Tracker* zoomMaximum READ zoomMaximum CONSTANT)
    Q_PROPERTY(ircam::app::Tracker* zoomMinimum READ zoomMinimum CONSTANT)
    Q_PROPERTY(bool zoomMarks READ zoomMarks WRITE setZoomMarks NOTIFY settingsChanged)  // shown in the zoom window
    Q_PROPERTY(bool exactTracking READ exactTracking WRITE setExactTracking NOTIFY settingsChanged)
    Q_PROPERTY(double stickyThreshold READ stickyThreshold WRITE setStickyThreshold NOTIFY settingsChanged)
public:
    explicit TrackerModel(LiveSession* session, QObject* parent = nullptr);

    Tracker* maximum() { return &max_; }
    Tracker* minimum() { return &min_; }
    Tracker* centre() { return &centre_; }
    Tracker* zoomMaximum() { return &zoomMax_; }
    Tracker* zoomMinimum() { return &zoomMin_; }
    bool zoomMarks() const { return zoomMarks_; }
    void setZoomMarks(bool on);
    bool exactTracking() const { return exact_; }
    void setExactTracking(bool exact);
    double stickyThreshold() const { return threshold_; }  // °C
    void setStickyThreshold(double celsius);
    double zoomStickyThreshold() const { return stickyZoomMax_.threshold(); }

    Q_INVOKABLE void advance(double dtSeconds);  // once per displayed frame (FrameAnimation)

signals:
    void settingsChanged();

private:
    void onFrame();
    void relabel();  // the labels from the last frame in the current unit
    void updateZoomMarks();  // the zoom box's extremes from the last frame

    LiveSession* session_;
    Tracker max_{QColor(255, 0, 0)}, min_{QColor(0, 127, 255)}, centre_{QColor(255, 255, 255)};  // legacy colours
    StickyExtreme stickyMax_{StickyExtreme::Maximum}, stickyMin_{StickyExtreme::Minimum};
    Tracker zoomMax_{QColor(255, 0, 0)}, zoomMin_{QColor(0, 127, 255)};
    StickyExtreme stickyZoomMax_{StickyExtreme::Maximum}, stickyZoomMin_{StickyExtreme::Minimum};
    QRectF zoomBoxSeen_;
    bool zoomMarks_ = true;
    bool exact_ = false;
    double threshold_ = 0.1;
};

}  // namespace ircam::app
