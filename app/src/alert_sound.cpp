// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "alert_sound.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

#include <QApplication>
#include <QDataStream>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace ircam::app {

QByteArray alertWav() {
    constexpr int kRate = 48000, kTone = kRate * 15 / 100, kTones = 4, kFade = kRate / 200;  // 150 ms each, 5 ms fades
    constexpr double kPitch[kTones] = {880.0, 1318.5, 880.0, 1318.5};                        // A5, E6
    QByteArray wav;
    QDataStream out(&wav, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    const quint32 dataBytes = quint32(kTone * kTones * 2);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + dataBytes);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(kRate) << quint32(kRate * 2) << quint16(2) << quint16(16);
    out.writeRawData("data", 4);
    out << dataBytes;
    for (double pitch : kPitch) {
        for (int i = 0; i < kTone; i++) {
            const double fade = std::min({1.0, double(i) / kFade, double(kTone - 1 - i) / kFade});
            const double phase = 2.0 * std::numbers::pi * pitch * i / kRate;
            // A little third harmonic: a laptop's small speakers carry it better than a pure tone.
            out << qint16(std::lround(32767.0 * 0.5 * fade * (0.85 * std::sin(phase) + 0.15 * std::sin(3.0 * phase))));
        }
    }
    return wav;
}

QString alertPlayer() {
    for (const char* name : {"pw-play", "paplay", "aplay"}) {
        const QString path = QStandardPaths::findExecutable(QLatin1String(name));
        if (!path.isEmpty()) return path;
    }
    return {};
}

std::function<void()> platformAlert() {
    if (QStandardPaths::isTestModeEnabled()) return [] {};  // the test suite is silent
#ifdef _WIN32
    return [] { MessageBeep(MB_ICONHAND); };
#else
    // The file lives as long as the returned function; written at the first alert.
    return [file = std::shared_ptr<QTemporaryFile>(), player = QString()]() mutable {
        if (!file) {
            file = std::make_shared<QTemporaryFile>(QDir::temp().filePath(QStringLiteral("ircam-alert-XXXXXX.wav")));
            player = alertPlayer();
            const QByteArray wav = alertWav();
            if (!file->open() || file->write(wav) != wav.size() || !file->flush()) player.clear();
        }
        if (player.isEmpty() || !QProcess::startDetached(player, {file->fileName()})) QApplication::beep();
    };
#endif
}

}  // namespace ircam::app
