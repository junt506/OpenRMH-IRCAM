// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include <algorithm>
#include <cmath>

#include "ircam/warm_tracking.h"

namespace ircam {
namespace {

constexpr double kMinGate = 12.0;      // pixels
constexpr double kMaxGate = 40.0;      // a large box never searches far: no jump to a far object
constexpr double kMaxSpeed = 12.0;     // pixels per frame, so a lost track cannot fly off
constexpr double kVelocityKeep = 0.5;  // velocity smoothing
constexpr double kCoastDecay = 0.8;    // an unseen track's velocity fades

double diagonal(const WarmTrack& t) { return std::hypot(double(t.w), double(t.h)); }

bool overlaps(const WarmTrack& t, const WarmObject& o) {
    return t.x < o.x + o.w && o.x < t.x + t.w && t.y < o.y + o.h && o.y < t.y + t.h;
}

}  // namespace

void WarmTracker::reset() {
    tracks_.clear();  // ids keep increasing: a new target never takes an old one's id
}

void WarmTracker::pin(int id, bool on) {
    for (WarmTrack& t : tracks_)
        if (t.id == id) t.pinned = on;
    assignSlots();
}

void WarmTracker::dismiss(int id) {
    for (WarmTrack& t : tracks_)
        if (t.id == id) {
            t.dismissed = true;
            t.pinned = false;
            t.slot = -1;
        }
    assignSlots();
}

const std::vector<WarmTrack>& WarmTracker::update(const std::vector<WarmObject>& objects, bool movementRequired, bool movementPaused,
                                                  std::uint32_t width, std::uint32_t height) {
    // Candidate pairs within each track's gate around its prediction, cheapest first.
    struct Pair {
        double cost;
        std::size_t track, object;
    };
    std::vector<Pair> pairs;
    for (std::size_t ti = 0; ti < tracks_.size(); ti++) {
        const WarmTrack& t = tracks_[ti];
        const bool waiting = t.pinned && t.lost;
        const double px = waiting ? t.cx : t.cx + t.vx, py = waiting ? t.cy : t.cy + t.vy;
        const double gate = std::clamp(diagonal(t), kMinGate, kMaxGate);
        for (std::size_t oi = 0; oi < objects.size(); oi++) {
            const WarmObject& o = objects[oi];
            const double d = std::hypot(o.cx - px, o.cy - py);
            if (d > gate) continue;
            const double sizeChange = std::fabs(std::log(std::max(1, o.area) / double(std::max(1, t.area))));
            const double cost = d + 0.5 * gate * sizeChange - (overlaps(t, o) ? 0.25 * gate : 0.0);
            pairs.push_back({cost, ti, oi});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.cost < b.cost; });
    std::vector<char> trackTaken(tracks_.size(), 0), objectTaken(objects.size(), 0);
    for (const Pair& p : pairs) {
        if (trackTaken[p.track] || objectTaken[p.object]) continue;
        trackTaken[p.track] = objectTaken[p.object] = 1;
        WarmTrack& t = tracks_[p.track];
        const WarmObject& o = objects[p.object];
        if (t.age > 0 && !t.lost) {
            t.vx = kVelocityKeep * t.vx + (1.0 - kVelocityKeep) * (o.cx - t.cx);
            t.vy = kVelocityKeep * t.vy + (1.0 - kVelocityKeep) * (o.cy - t.cy);
            const double speed = std::hypot(t.vx, t.vy);
            if (speed > kMaxSpeed) {
                t.vx *= kMaxSpeed / speed;
                t.vy *= kMaxSpeed / speed;
            }
        } else {
            t.vx = t.vy = 0.0;
        }
        t.cx = o.cx;
        t.cy = o.cy;
        t.x = o.x;
        t.y = o.y;
        t.w = o.w;
        t.h = o.h;
        t.area = o.area;
        t.peak = o.peak;
        t.warmth = o.warmth;
        t.misses = 0;
        t.lost = false;
        t.age++;
    }
    // Unseen tracks coast, wait (pinned) or end.
    for (std::size_t ti = 0; ti < tracks_.size(); ti++) {
        if (trackTaken[ti]) continue;
        WarmTrack& t = tracks_[ti];
        t.misses++;
        if (t.pinned) {
            t.lost = true;
            continue;
        }
        t.cx += t.vx;
        t.cy += t.vy;
        t.x += int(std::lround(t.vx));
        t.y += int(std::lround(t.vy));
        t.vx *= kCoastDecay;
        t.vy *= kCoastDecay;
    }
    // An unpinned track ends after its grace, or when it has coasted off the frame.
    const bool known = width > 0 && height > 0;
    auto off = [&](const WarmTrack& t) { return known && (t.cx < 0 || t.cy < 0 || t.cx > width - 1.0 || t.cy > height - 1.0); };
    tracks_.erase(std::remove_if(tracks_.begin(), tracks_.end(),
                                 [&](const WarmTrack& t) { return !t.pinned && (t.misses > kGraceFrames || (t.misses > 0 && off(t))); }),
                  tracks_.end());
    if (known)  // boxes on the frame
        for (WarmTrack& t : tracks_) {
            t.w = std::min(t.w, int(width));
            t.h = std::min(t.h, int(height));
            t.x = std::clamp(t.x, 0, int(width) - t.w);
            t.y = std::clamp(t.y, 0, int(height) - t.h);
            t.cx = std::clamp(t.cx, 0.0, width - 1.0);
            t.cy = std::clamp(t.cy, 0.0, height - 1.0);
        }
    // New objects start tracks (only moving ones with Movement, and not while the camera moves).
    for (std::size_t oi = 0; oi < objects.size(); oi++) {
        if (objectTaken[oi]) continue;
        const WarmObject& o = objects[oi];
        if (movementRequired && (!o.moving || movementPaused)) continue;
        WarmTrack t;
        t.id = nextId_++;
        t.cx = o.cx;
        t.cy = o.cy;
        t.x = o.x;
        t.y = o.y;
        t.w = o.w;
        t.h = o.h;
        t.area = o.area;
        t.peak = o.peak;
        t.warmth = o.warmth;
        t.age = 1;
        tracks_.push_back(t);
    }
    assignSlots();
    return tracks_;
}

void WarmTracker::assignSlots() {
    // Who is shown: pinned, then those already shown, then the most clearly warm waiting; at most kMaxShown.
    std::vector<WarmTrack*> order;
    for (WarmTrack& t : tracks_)
        if (!t.dismissed) order.push_back(&t);
    std::stable_sort(order.begin(), order.end(), [](const WarmTrack* a, const WarmTrack* b) {
        const int ra = a->pinned ? 0 : a->slot >= 0 ? 1 : 2, rb = b->pinned ? 0 : b->slot >= 0 ? 1 : 2;
        if (ra != rb) return ra < rb;
        if (ra == 1) return a->id < b->id;  // already shown: keep the oldest
        return a->warmth > b->warmth;
    });
    std::vector<char> used(kMaxShown, 0);
    for (std::size_t k = 0; k < order.size(); k++)
        if (k >= std::size_t(kMaxShown)) order[k]->slot = -1;
    for (std::size_t k = 0; k < order.size() && k < std::size_t(kMaxShown); k++)
        if (order[k]->slot >= 0 && order[k]->slot < kMaxShown && !used[std::size_t(order[k]->slot)]) used[std::size_t(order[k]->slot)] = 1;
        else order[k]->slot = -2;  // to be given the lowest free slot
    for (std::size_t k = 0; k < order.size() && k < std::size_t(kMaxShown); k++)
        if (order[k]->slot == -2) {
            int s = 0;
            while (used[std::size_t(s)]) s++;
            used[std::size_t(s)] = 1;
            order[k]->slot = s;
        }
    for (WarmTrack& t : tracks_)
        if (t.dismissed) t.slot = -1;
}

std::vector<WarmTrack> WarmTracker::shown() const {
    std::vector<WarmTrack> out;
    for (const WarmTrack& t : tracks_)
        if (t.slot >= 0) out.push_back(t);
    std::sort(out.begin(), out.end(), [](const WarmTrack& a, const WarmTrack& b) { return a.slot < b.slot; });
    return out;
}

}  // namespace ircam
