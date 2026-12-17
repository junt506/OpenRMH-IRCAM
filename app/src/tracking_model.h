// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking for the viewfinder (design 2026-12-12 Part B, and the tracking lock design): runs
// ircam::WarmDetector and ircam::WarmTracker on each processed frame while enabled and exposes the shown tracks to QML.
// Modes: 0 Hottest (one target, locked until it leaves), 1 All (up to ten), 2 Moving (only moving things start). UI-neutral; it reads temperatures and never
// changes a reading. The Custom preset's values are remembered between runs (QSettings "tracking/custom/*").
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>

#include "ircam/warm_tracking.h"

namespace ircam::app {

class LiveSession;

class TrackingModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY settingsChanged)
    Q_PROPERTY(int preset READ preset WRITE setPreset NOTIFY settingsChanged)
    Q_PROPERTY(double sensitivity READ sensitivity WRITE setSensitivity NOTIFY settingsChanged)  // deg C; <= 0: the preset's
    Q_PROPERTY(double presetWarmth READ presetWarmth NOTIFY settingsChanged)
    Q_PROPERTY(QStringList presetNames READ presetNames CONSTANT)
    Q_PROPERTY(int customPreset READ customPreset CONSTANT)
    Q_PROPERTY(bool movementPaused READ movementPaused NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)  // {id, slot, colour, box, centre (the aim), core, peak, label, pinned, lost, seen, locked}
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY tracksChanged)  // Hottest: the others, {id, box}
    Q_PROPERTY(int count READ count NOTIFY tracksChanged)
    Q_PROPERTY(double customWarmth READ customWarmth NOTIFY settingsChanged)
    Q_PROPERTY(int customMinArea READ customMinArea NOTIFY settingsChanged)
    Q_PROPERTY(int customMaxArea READ customMaxArea NOTIFY settingsChanged)
    Q_PROPERTY(double customMinTemp READ customMinTemp NOTIFY settingsChanged)
    Q_PROPERTY(double customMaxTemp READ customMaxTemp NOTIFY settingsChanged)
public:
    explicit TrackingModel(LiveSession* session, QObject* parent = nullptr);

    bool enabled() const { return enabled_; }
    void setEnabled(bool on);
    enum Mode { Hottest = 0, All = 1, Moving = 2 };
    int mode() const { return mode_; }
    void setMode(int mode);
    int preset() const { return preset_; }
    void setPreset(int index);  // the mode stays
    double sensitivity() const { return sensitivity_; }
    void setSensitivity(double celsius);
    double presetWarmth() const { return currentPreset().warmth; }
    QStringList presetNames() const;
    int customPreset() const { return kCustomPreset; }
    bool movementPaused() const { return detector_.movementPaused(); }
    QVariantList tracks() const { return tracks_; }
    QVariantList candidates() const { return candidates_; }
    int count() const { return int(tracks_.size()); }

    Q_INVOKABLE void pin(int id);      // toggles
    Q_INVOKABLE void dismiss(int id);  // Hottest: skips to the next hottest
    Q_INVOKABLE bool lockAt(double x, double y);  // Hottest: the target at an image point; false if none there
    Q_INVOKABLE bool lockTrack(int id);           // Hottest: that target (a candidate's LOCK chip)
    Q_INVOKABLE void setCustom(double warmth, int minArea, int maxArea, double minTemp, double maxTemp);
    double customWarmth() const { return custom_.warmth; }
    int customMinArea() const { return custom_.minArea; }
    int customMaxArea() const { return custom_.maxArea; }
    double customMinTemp() const { return custom_.minTemp; }
    double customMaxTemp() const { return custom_.maxTemp; }

    void update();  // runs on the last frame (each processed frame while enabled)
    Q_INVOKABLE void setTestTracks(const QVariantList& tracks, const QVariantList& candidates = {});  // tests: shown as they are

signals:
    void settingsChanged();
    void tracksChanged();

private:
    WarmPreset currentPreset() const;
    void publish();
    void clear();

    LiveSession* session_;
    WarmDetector detector_;
    WarmTracker tracker_;
    CameraMotion camera_;  // a handheld camera's own motion, frame to frame
    WarmPreset custom_;
    QVariantList tracks_, candidates_;
    bool enabled_ = false, testing_ = false;
    int mode_ = Hottest;
    int preset_ = 0;  // Any: anything warm
    double sensitivity_ = 0.0;
};

}  // namespace ircam::app
