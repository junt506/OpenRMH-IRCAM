// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Playback of a RAW recording (playback design 2026-12-13): the original's Video Playback Controls (VideoPlayBackTools)
// over the session's replay. Play / Stop, step back and forward (wrapping as the original: back from the first frame is
// the last, forward past the last is the first), a frame slider, the elapsed and remaining time ("HHH:MM:SS:mmm"),
// the information labels, and "Keep on top" (the original's Top most: the playback bar stays shown). Active while
// the session plays a RAW recording (not a snapshot, not a camera). UI-neutral.
#pragma once

#include <QObject>
#include <QVariantMap>

namespace ircam::cam {
class ReplayBackend;
}

namespace ircam::app {

class LiveSession;

class PlaybackModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(int position READ position NOTIFY changed)
    Q_PROPERTY(int frameCount READ frameCount NOTIFY changed)
    Q_PROPERTY(double fps READ fps NOTIFY changed)
    Q_PROPERTY(double durationSeconds READ durationSeconds NOTIFY changed)
    Q_PROPERTY(QString elapsedText READ elapsedText NOTIFY changed)
    Q_PROPERTY(QString remainingText READ remainingText NOTIFY changed)
    Q_PROPERTY(QVariantMap info READ info NOTIFY changed)
    Q_PROPERTY(bool keepShown READ keepShown WRITE setKeepShown NOTIFY changed)
public:
    explicit PlaybackModel(LiveSession* session, QObject* parent = nullptr);

    bool active() const { return replay() != nullptr; }
    bool playing() const;
    int position() const { return position_; }
    int frameCount() const;
    double fps() const;
    double durationSeconds() const;
    QString elapsedText() const;
    QString remainingText() const;
    QVariantMap info() const;
    bool keepShown() const { return keepShown_; }
    void setKeepShown(bool on);

    Q_INVOKABLE void playStop();      // PlayStopButton_Click
    Q_INVOKABLE void stepForward();   // ForwardStepButton_Click
    Q_INVOKABLE void stepBackward();  // BackwardStepButton_Click
    Q_INVOKABLE void seek(int frame); // FrameTrackBar_ValueChanged

    static QString formatTime(double milliseconds);  // "HHH:MM:SS:mmm", as the original's labels

signals:
    void changed();

private:
    cam::ReplayBackend* replay() const;
    void refresh();

    LiveSession* session_;
    int position_ = 0;
    bool wasActive_ = false, keepShown_ = false;
    QString unit_;
};

}  // namespace ircam::app
