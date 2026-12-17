// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The alarm's sound. The original plays System::Media::SystemSounds::Hand; on Linux the desktop's bell is silent on most
// Wayland desktops (KDE, GNOME), so the app plays its own two-tone alert through the sound server's player.
#pragma once

#include <functional>

#include <QByteArray>
#include <QString>

namespace ircam::app {

// The alert as a WAV file: 48 kHz, 16 bit, mono, two short rising tones twice, 0.6 s, faded at the edges (no clicks).
QByteArray alertWav();

// The player used: the full path of pw-play, paplay or aplay, the first found; empty when there is none (the bell then).
QString alertPlayer();

// Plays the platform alert: the system sound on Windows, alertWav() on Linux, else the desktop's bell. Does not wait.
std::function<void()> platformAlert();

}  // namespace ircam::app
