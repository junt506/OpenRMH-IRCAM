// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking for the viewfinder (design 2026-12-12 Part B): runs ircam::WarmDetector and ircam::WarmTracker on
// each processed frame while enabled and exposes the shown tracks to QML. UI-neutral; it reads temperatures and never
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
    Q_PROPERTY(bool movement READ movement WRITE setMovement NOTIFY settingsChanged)
    Q_PROPERTY(int preset READ preset WRITE setPreset NOTIFY settingsChanged)
    Q_PROPERTY(double sensitivity READ sensitivity WRITE setSensitivity NOTIFY settingsChanged)  // deg C; <= 0: the preset's
    Q_PROPERTY(double presetWarmth READ presetWarmth NOTIFY settingsChanged)
    Q_PROPERTY(QStringList presetNames READ presetNames CONSTANT)
    Q_PROPERTY(int customPreset READ customPreset CONSTANT)
    Q_PROPERTY(bool movementPaused READ movementPaused NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)  // {id, slot, colour, box, centre, peak, label, pinned, lost}
    Q_PROPERTY(int count READ count NOTIFY tracksChanged)
    Q_PROPERTY(double customWarmth READ customWarmth NOTIFY settingsChanged)
    Q_PROPERTY(int customMinArea READ customMinArea NOTIFY settingsChanged)
    Q_PROPERTY(int customMaxArea READ customMaxArea NOTIFY settingsChanged)
    Q_PROPERTY(double customMinTemp READ customMinTemp NOTIFY settingsChanged)
    Q_PROPERTY(double customMaxTemp READ customMaxTemp NOTIFY settingsChanged)
    Q_PROPERTY(bool customMovement READ customMovement NOTIFY settingsChanged)
public:
    explicit TrackingModel(LiveSession* session, QObject* parent = nullptr);

    bool enabled() const { return enabled_; }
    void setEnabled(bool on);
    bool movement() const { return movement_; }
    void setMovement(bool on);
    int preset() const { return preset_; }
    void setPreset(int index);  // a preset's own Movement default applies
    double sensitivity() const { return sensitivity_; }
    void setSensitivity(double celsius);
    double presetWarmth() const { return currentPreset().warmth; }
    QStringList presetNames() const;
    int customPreset() const { return kCustomPreset; }
    bool movementPaused() const { return detector_.movementPaused(); }
    QVariantList tracks() const { return tracks_; }
    int count() const { return int(tracks_.size()); }

    Q_INVOKABLE void pin(int id);      // toggles
    Q_INVOKABLE void dismiss(int id);
    Q_INVOKABLE void setCustom(double warmth, int minArea, int maxArea, double minTemp, double maxTemp, bool movement);
    double customWarmth() const { return custom_.warmth; }
    int customMinArea() const { return custom_.minArea; }
    int customMaxArea() const { return custom_.maxArea; }
    double customMinTemp() const { return custom_.minTemp; }
    double customMaxTemp() const { return custom_.maxTemp; }
    bool customMovement() const { return custom_.movement; }

    void update();  // runs on the last frame (each processed frame while enabled)
    Q_INVOKABLE void setTestTracks(const QVariantList& tracks);  // tests: show these tracks as they are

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
    WarmPreset custom_;
    QVariantList tracks_;
    bool enabled_ = false, movement_ = false, testing_ = false;
    int preset_ = 0;  // Any: anything warm
    double sensitivity_ = 0.0;
};

}  // namespace ircam::app
