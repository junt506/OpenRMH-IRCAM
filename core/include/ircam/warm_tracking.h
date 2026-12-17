// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking (design 2026-12-12 Part B): things warmer than their surroundings, found in a frame's temperature
// field (WarmDetector) and followed over time (WarmTracker). No AI: presets tune what counts as a target (warmth over
// the room, size, plausible surface temperature), not what it is. Reads temperatures only.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "ircam/camera_motion.h"
#include "ircam/warm_regions.h"

namespace ircam {

struct WarmPreset {
    const char* name;
    double warmth;             // at least this much warmer than the surroundings, deg C
    int minArea, maxArea;      // pixels at 256 x 192 (scaled by the frame's pixel count)
    double minTemp, maxTemp;   // plausible surface temperature, deg C
    bool aboveAmbient;         // minTemp is "ambient + 3" instead (Electronics)
    bool halos = true;         // faint objects right beside much warmer ones are halos (ADR-042); not for Electronics
};

// Any, Human, Animal, Electronics, Drone, Vehicle, Custom (index 6; its values come from the user).
const std::array<WarmPreset, 7>& warmPresets();
constexpr int kCustomPreset = 6;

// One hot core of an object (see WarmObject): its middle (the aim), its box and the heat it holds above the core level.
struct WarmCore {
    double ax = 0, ay = 0;
    int kx = 0, ky = 0, kw = 0, kh = 0;
    double heat = 0;
};

struct WarmObject {
    double cx = 0, cy = 0;            // centroid, image pixels
    int x = 0, y = 0, w = 0, h = 0;   // bounding box
    // The hot core: the connected part at or above kCoreShare of the way from the room to the peak holding the most heat
    // above that level (a face rather than a lone hot speck), and the aim point at its middle. kw == 0: none (the
    // centroid and the box stand in).
    double ax = 0, ay = 0;
    int kx = 0, ky = 0, kw = 0, kh = 0;
    // Its hot cores, the hottest first (up to kMaxCores; ax..kh repeat the first): the tracker keeps the one it aims at.
    static constexpr int kMaxCores = 3;
    std::array<WarmCore, kMaxCores> cores{};
    int coreCount = 0;
    int area = 0;
    double peak = 0;                  // hottest temperature, deg C
    double warmth = 0;                // how much its hottest point stands out from the room, deg C
    bool moving = false;              // against the still background (computed when movement is asked for)
    bool halo = false;                // a faint object right beside a much warmer one (ADR-042): it starts no track
};

// Whole objects (design 2026-12-12 tracking lock; since 2026-12-16 each outlined at its own level, warm_regions.h):
// everything at least a warmth above what is right around it with a sharp outline, so a person is one object, clothes
// included, also cut off by the frame's edges; a person before a warm wall is the person. Regions whose boxes overlap or
// nearly touch merge.
class WarmDetector {
public:
    static constexpr double kCoreShare = 0.7;  // the hot core: at least this share of the way from the room to the peak
    // The warm objects of one frame. warmthOverride > 0 replaces the preset's warmth (the sensitivity slider).
    // motion: how the whole picture moved since the last frame (CameraMotion). The still background moves along when the
    // camera moved, so panning does not make every warm thing a moving one.
    std::vector<WarmObject> detect(std::span<const float> celsius, std::uint32_t width, std::uint32_t height, const WarmPreset& preset,
                                   double warmthOverride, bool movement, const FrameMotion& motion = {});
    bool movementPaused() const { return paused_; }  // the camera itself is moving: Movement waits
    void reset();
    void primeMarksForTest(int value) { seenMark_ = insideMark_ = value; }
    int smallestMarkForTest() const { return std::min(seenMark_, insideMark_); }

private:
    void core(std::span<const float> t, double level, WarmObject& o);  // o's hot cores among objectPx_ (see WarmObject)
    std::uint32_t w_ = 0, h_ = 0;
    bool paused_ = false;
    void moveBackground(std::span<const float> t, const FrameMotion& motion);
    std::vector<float> slow_, previous_, sample_, shifted_;
    int unsettled_ = 0;  // frames for which Movement still waits after a fast swing
    WarmRegions regions_;
    std::vector<int> queue_, seen_, inside_, objectPx_;
    int seenMark_ = 0, insideMark_ = 0;
    std::vector<std::uint8_t> moving_;
};

struct WarmTrack {
    int id = 0;
    int slot = -1;                       // 0..9 while shown (its tile, by appearance), -1 hidden
    double cx = 0, cy = 0, vx = 0, vy = 0;  // the velocity is over the scene (without the camera's motion)
    int x = 0, y = 0, w = 0, h = 0, area = 0;
    double peak = 0, warmth = 0;
    bool pinned = false, lost = false, dismissed = false;
    bool confirmed = false;              // seen kConfirmFrames frames in a row: only confirmed tracks are shown
    bool atEdge = false;                 // its object last touched the frame's edge: unseen, it has left
    int age = 0, misses = 0;
    double sx = 0, sy = 0, sw = 0, sh = 0;  // the steady box (x, y, w, h are it, rounded)
    double ax = 0, ay = 0;               // the steady aim (the hot core's middle)
    int kx = 0, ky = 0, kw = 0, kh = 0;  // the steady core box, rounded
    double skx = 0, sky = 0, skw = 0, skh = 0;
};

// Follows warm objects over time. A track never switches to another object; it keeps its object through a short
// loss (kGraceFrames), for ever when pinned (marked lost while unseen). A dismissed track stays hidden until its object
// leaves. At most kMaxShown are shown: pinned first, then those already shown, then the most clearly warm waiting.
// With movementRequired only moving objects start tracks (not while the camera moves); a track keeps a still object.
class WarmTracker {
public:
    static constexpr int kMaxShown = 10, kGraceFrames = 25, kConfirmFrames = 3, kEdgeMisses = 2;

    // width x height: the frame (0: unknown). Known, it keeps tracks on it: an unpinned track coasting out of it ends.
    // motion: how the whole picture moved since the last frame (CameraMotion); every track moves along first, so its
    // own velocity is over the scene and a handheld camera's swings neither lose nor drag the targets.
    const std::vector<WarmTrack>& update(const std::vector<WarmObject>& objects, bool movementRequired, bool movementPaused,
                                         std::uint32_t width = 0, std::uint32_t height = 0, const FrameMotion& motion = {});
    void pin(int id, bool on);
    void dismiss(int id);  // while single and locked on it: the lock moves to the next hottest at once
    void reset();
    std::vector<WarmTrack> shown() const;  // in slot order
    const std::vector<WarmTrack>& tracks() const { return tracks_; }

    // Hottest lock (design 2026-12-12 tracking lock): only the locked track is shown (slot 0). It locks the hottest
    // confirmed track, keeps it while it lasts (whatever turns up hotter), and kRelockFrames after it ends locks the
    // hottest again. lockAt moves the lock to the track at (or within 20 px of) a point; false if there is none.
    static constexpr int kRelockFrames = 12;
    void setSingle(bool on);
    bool single() const { return single_; }
    bool lockAt(double x, double y);
    bool lock(int id);  // the confirmed, not dismissed track with this id; false if there is none
    int lockedId() const { return lockedId_; }
    std::vector<WarmTrack> candidates() const;  // single: the other confirmed, shown-able tracks seen this frame

private:
    void assignSlots();
    void lockHottest();
    std::vector<WarmTrack> tracks_;
    int nextId_ = 1;
    bool single_ = false;
    int lockedId_ = 0, relockWait_ = 0;
};

}  // namespace ircam
