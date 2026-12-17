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
constexpr double kBoxKeep = 0.5;       // the steady box takes half of a small change each frame (the detector's jitter) ...
constexpr double kFollow = 6.0;        // ... and all of a move of this many pixels: no lag behind a quick target
constexpr double kGrown = 24.0;        // an edge this many pixels off is taken over at once
constexpr double kContained = 0.5;     // share of the smaller box inside the other: the same object (grown, or a piece)
constexpr double kMinShrink = 0.2;     // an object under this share of a track's size is not that track (a seat left
                                       // where a person stood)
constexpr int kEdgeMargin = 2;         // pixels: an object this close to the frame's edge is at it
constexpr double kCoreSwitch = 1.3;    // another hot core must hold this much more heat to take the aim

double diagonal(const WarmTrack& t) { return std::hypot(double(t.w), double(t.h)); }

bool overlaps(const WarmTrack& t, const WarmObject& o) {
    return t.x < o.x + o.w && o.x < t.x + t.w && t.y < o.y + o.h && o.y < t.y + t.h;
}

struct Rect {
    double x, y, w, h;
};

double intersection(const Rect& a, const Rect& b) {
    const double w = std::min(a.x + a.w, b.x + b.w) - std::max(a.x, b.x), h = std::min(a.y + a.h, b.y + b.h) - std::max(a.y, b.y);
    return w > 0 && h > 0 ? w * h : 0.0;
}

Rect rectOf(const WarmObject& o) { return {double(o.x), double(o.y), double(o.w), double(o.h)}; }
Rect rectOf(const WarmTrack& t) { return {double(t.x), double(t.y), double(t.w), double(t.h)}; }

// The share of the smaller of the two boxes that lies inside the other.
double contained(const Rect& a, const Rect& b) {
    const double small = std::min(a.w * a.h, b.w * b.h);
    return small > 0 ? intersection(a, b) / small : 0.0;
}

void roundBox(WarmTrack& t) {
    t.x = int(std::lround(t.sx));
    t.y = int(std::lround(t.sy));
    t.w = std::max(1, int(std::lround(t.sw)));
    t.h = std::max(1, int(std::lround(t.sh)));
}

// How far the object itself has moved from the steady box: what both edges moved the same way (a box that only grows or
// shrinks, as the detector's threshold flickers, has not moved); and the share of that to take now: half of a small move
// (jitter), all of one of kFollow pixels or more. Of what is left of a change half, all of it from kGrown pixels (coming into
// the picture).
struct Move {
    double x = 0, y = 0, share = kBoxKeep;
    double take(double now, double then, double moved) const {
        const double rest = then - now - moved;
        return now + share * moved + std::clamp(std::fabs(rest) / kGrown, kBoxKeep, 1.0) * rest;
    }
};

Move moveOf(const WarmTrack& t, const WarmObject& o) {
    const auto both = [](double a, double b) { return a * b > 0 ? (std::fabs(a) < std::fabs(b) ? a : b) : 0.0; };
    Move m;
    m.x = both(o.x - t.sx, o.x + o.w - (t.sx + t.sw));
    m.y = both(o.y - t.sy, o.y + o.h - (t.sy + t.sh));
    m.share = std::clamp(std::hypot(m.x, m.y) / kFollow, kBoxKeep, 1.0);
    return m;
}

void setBox(WarmTrack& t, const WarmObject& o) {
    t.sx = o.x;
    t.sy = o.y;
    t.sw = o.w;
    t.sh = o.h;
    roundBox(t);
}

void followBox(WarmTrack& t, const WarmObject& o, const Move& m) {
    const double right = m.take(t.sx + t.sw, o.x + o.w, m.x), bottom = m.take(t.sy + t.sh, o.y + o.h, m.y);
    t.sx = m.take(t.sx, o.x, m.x);
    t.sy = m.take(t.sy, o.y, m.y);
    t.sw = right - t.sx;
    t.sh = bottom - t.sy;
    roundBox(t);
}

void roundCore(WarmTrack& t) {
    t.kx = int(std::lround(t.skx));
    t.ky = int(std::lround(t.sky));
    t.kw = std::max(1, int(std::lround(t.skw)));
    t.kh = std::max(1, int(std::lround(t.skh)));
}

// The aim and the core box: the object's hot core (or, without one, its centroid and box), steady like the box. Of
// several cores the track keeps the one nearest its aim unless another holds kCoreSwitch times its heat; then it
// jumps there (gliding would cross the gap between them). `move` null: a new track.
void takeAim(WarmTrack& t, const WarmObject& o, const Move* move) {
    const bool steady = move != nullptr;
    WarmCore c{o.cx, o.cy, o.x, o.y, o.w, o.h, 0.0};
    bool jump = false;
    if (o.coreCount > 0) {
        int pick = 0;
        if (steady && o.coreCount > 1) {
            int nearest = 0;
            for (int k = 1; k < o.coreCount; k++)
                if (std::hypot(o.cores[std::size_t(k)].ax - t.ax, o.cores[std::size_t(k)].ay - t.ay) <
                    std::hypot(o.cores[std::size_t(nearest)].ax - t.ax, o.cores[std::size_t(nearest)].ay - t.ay))
                    nearest = k;
            pick = o.cores[0].heat >= kCoreSwitch * o.cores[std::size_t(nearest)].heat ? 0 : nearest;
            jump = pick != nearest;
        }
        c = o.cores[std::size_t(pick)];
    } else if (o.kw > 0 && o.kh > 0) {
        c = {o.ax, o.ay, o.kx, o.ky, o.kw, o.kh, 0.0};
    }
    if (steady && !jump) {
        t.ax = move->take(t.ax, c.ax, move->x);
        t.ay = move->take(t.ay, c.ay, move->y);
        t.skx = move->take(t.skx, c.kx, move->x);
        t.sky = move->take(t.sky, c.ky, move->y);
        t.skw += kBoxKeep * (c.kw - t.skw);
        t.skh += kBoxKeep * (c.kh - t.skh);
    } else {
        t.ax = c.ax;
        t.ay = c.ay;
        t.skx = c.kx;
        t.sky = c.ky;
        t.skw = c.kw;
        t.skh = c.kh;
    }
    roundCore(t);
}

}  // namespace

void WarmTracker::reset() {
    tracks_.clear();  // ids keep increasing: a new target never takes an old one's id
    lockedId_ = 0;
    relockWait_ = 0;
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
    if (single_ && id == lockedId_) {  // skip it: the next hottest at once
        relockWait_ = 0;
        lockHottest();
    }
    assignSlots();
}

const std::vector<WarmTrack>& WarmTracker::update(const std::vector<WarmObject>& objects, bool movementRequired, bool movementPaused,
                                                  std::uint32_t width, std::uint32_t height, const FrameMotion& motion) {
    const bool known = width > 0 && height > 0;
    // The picture moved: every track with it, so what follows is over the scene.
    for (WarmTrack& t : tracks_) {
        t.cx += motion.dx;
        t.cy += motion.dy;
        t.sx += motion.dx;
        t.sy += motion.dy;
        t.ax += motion.dx;
        t.ay += motion.dy;
        t.skx += motion.dx;
        t.sky += motion.dy;
        roundBox(t);
        roundCore(t);
    }
    // Leaving at the frame's edge: the object touches one side only, or a side it is moving towards (a close person
    // spanning the frame touches several and is not leaving because the detector misses it for a frame or two).
    auto atEdge = [&](const WarmObject& o, double vx, double vy) {
        if (!known) return false;
        const bool left = o.x <= kEdgeMargin, top = o.y <= kEdgeMargin, right = o.x + o.w >= int(width) - kEdgeMargin,
                   bottom = o.y + o.h >= int(height) - kEdgeMargin;
        const int sides = int(left) + int(right) + int(top) + int(bottom);
        constexpr double kOutward = 0.5;  // pixels per frame
        return sides == 1 || (left && vx < -kOutward) || (right && vx > kOutward) || (top && vy < -kOutward) ||
               (bottom && vy > kOutward);
    };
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
            if (o.area < kMinShrink * t.area) continue;
            const double d = std::hypot(o.cx - px, o.cy - py);
            const double sizeChange = std::fabs(std::log(std::max(1, o.area) / double(std::max(1, t.area))));
            if (d > gate) {
                // Outside the gate only the same object grown or shrunk around its box (its centroid jumped).
                const Rect predicted{t.x + px - t.cx, t.y + py - t.cy, double(t.w), double(t.h)};
                if (contained(predicted, rectOf(o)) < kContained) continue;
                pairs.push_back({gate + 0.5 * gate * sizeChange, ti, oi});
                continue;
            }
            const double cost = d + 0.5 * gate * sizeChange - (overlaps(t, o) ? 0.25 * gate : 0.0);
            pairs.push_back({cost, ti, oi});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.cost < b.cost; });
    std::vector<char> trackTaken(tracks_.size(), 0), objectTaken(objects.size(), 0);
    std::vector<Rect> before;  // the boxes before this frame (pieces of an object stay inside them)
    for (const WarmTrack& t : tracks_) before.push_back(rectOf(t));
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
        const Move move = moveOf(t, o);
        followBox(t, o, move);
        takeAim(t, o, &move);
        t.atEdge = atEdge(o, t.vx + motion.dx, t.vy + motion.dy);
        t.area = o.area;
        t.peak = o.peak;
        t.warmth = o.warmth;
        t.misses = 0;
        t.lost = false;
        t.age++;
        if (t.age >= kConfirmFrames) t.confirmed = true;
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
        t.sx += t.vx;
        t.sy += t.vy;
        roundBox(t);
        t.ax += t.vx;
        t.ay += t.vy;
        t.skx += t.vx;
        t.sky += t.vy;
        roundCore(t);
        t.vx *= kCoastDecay;
        t.vy *= kCoastDecay;
    }
    // An unpinned track ends after its grace, when it has coasted off the frame, or soon when it was last seen at the
    // frame's edge (it left, though the detector lost it before its centre crossed).
    auto off = [&](const WarmTrack& t) { return known && (t.cx < 0 || t.cy < 0 || t.cx > width - 1.0 || t.cy > height - 1.0); };
    // A tentative track (not yet confirmed) that misses a frame was a flicker: it ends at once.
    tracks_.erase(std::remove_if(tracks_.begin(), tracks_.end(),
                                 [&](const WarmTrack& t) {
                                     return !t.pinned && (t.misses > kGraceFrames || (t.misses > 0 && (off(t) || !t.confirmed)) ||
                                                          (t.atEdge && t.misses >= kEdgeMisses));
                                 }),
                  tracks_.end());
    if (known)  // boxes on the frame: what has left it is cut off
        for (WarmTrack& t : tracks_) {
            const double right = std::clamp(t.sx + t.sw, 1.0, double(width)), bottom = std::clamp(t.sy + t.sh, 1.0, double(height));
            t.sx = std::clamp(t.sx, 0.0, right - 1.0);
            t.sy = std::clamp(t.sy, 0.0, bottom - 1.0);
            t.sw = right - t.sx;
            t.sh = bottom - t.sy;
            roundBox(t);
            t.x = std::clamp(t.x, 0, int(width) - 1);
            t.y = std::clamp(t.y, 0, int(height) - 1);
            t.w = std::clamp(t.w, 1, int(width) - t.x);
            t.h = std::clamp(t.h, 1, int(height) - t.y);
            t.cx = std::clamp(t.cx, 0.0, width - 1.0);
            t.cy = std::clamp(t.cy, 0.0, height - 1.0);
            t.ax = std::clamp(t.ax, 0.0, width - 1.0);
            t.ay = std::clamp(t.ay, 0.0, height - 1.0);
            t.skw = std::min(t.skw, double(width));
            t.skh = std::min(t.skh, double(height));
            t.skx = std::clamp(t.skx, 0.0, width - t.skw);
            t.sky = std::clamp(t.sky, 0.0, height - t.skh);
            roundCore(t);
        }
    // New objects start tracks (only moving ones with Movement, and not while the camera moves).
    for (std::size_t oi = 0; oi < objects.size(); oi++) {
        if (objectTaken[oi]) continue;
        const WarmObject& o = objects[oi];
        if (movementRequired && (!o.moving || movementPaused)) continue;
        if (o.halo) continue;  // a halo starts no track (ADR-042); one already followed keeps it above
        // A piece of an object already followed (an arm come apart) starts no track of its own.
        bool piece = false;
        for (std::size_t ti = 0; ti < trackTaken.size() && !piece; ti++)
            piece = trackTaken[ti] && contained(before[ti], rectOf(o)) >= kContained &&
                    rectOf(o).w * rectOf(o).h <= before[ti].w * before[ti].h;
        if (piece) continue;
        WarmTrack t;
        t.id = nextId_++;
        t.cx = o.cx;
        t.cy = o.cy;
        setBox(t, o);
        takeAim(t, o, nullptr);
        t.atEdge = atEdge(o, motion.dx, motion.dy);
        t.area = o.area;
        t.peak = o.peak;
        t.warmth = o.warmth;
        t.age = 1;
        t.confirmed = kConfirmFrames <= 1;
        tracks_.push_back(t);
    }
    if (single_) {
        // The lock lasts as long as its track; then, after a short wait, the hottest again.
        const bool alive = std::any_of(tracks_.begin(), tracks_.end(), [&](const WarmTrack& t) { return t.id == lockedId_ && !t.dismissed; });
        if (lockedId_ != 0 && !alive) {
            lockedId_ = 0;
            relockWait_ = kRelockFrames;
        } else if (lockedId_ == 0) {
            if (relockWait_ > 0) relockWait_--;
            if (relockWait_ == 0) lockHottest();
        }
    }
    assignSlots();
    return tracks_;
}

void WarmTracker::assignSlots() {
    if (single_) {  // only the locked track, in slot 0
        for (WarmTrack& t : tracks_) t.slot = t.id == lockedId_ && t.confirmed && !t.dismissed ? 0 : -1;
        return;
    }
    // Who is shown: pinned, then those already shown, then the most clearly warm waiting; at most kMaxShown.
    std::vector<WarmTrack*> order;
    for (WarmTrack& t : tracks_)
        if (!t.dismissed && t.confirmed) order.push_back(&t);
        else t.slot = -1;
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

void WarmTracker::setSingle(bool on) {
    single_ = on;
    lockedId_ = 0;
    relockWait_ = 0;
    if (single_) lockHottest();
    assignSlots();
}

void WarmTracker::lockHottest() {
    const WarmTrack* best = nullptr;
    for (const WarmTrack& t : tracks_)
        if (t.confirmed && !t.dismissed && (!best || t.peak > best->peak)) best = &t;
    lockedId_ = best ? best->id : 0;
}

bool WarmTracker::lockAt(double x, double y) {
    constexpr double kReach = 20.0;  // pixels around a box that still count as on it
    const WarmTrack* best = nullptr;
    double bestDistance = kReach;
    for (const WarmTrack& t : tracks_) {
        if (!t.confirmed || t.dismissed) continue;
        const double dx = std::max({double(t.x) - x, 0.0, x - double(t.x + t.w - 1)});
        const double dy = std::max({double(t.y) - y, 0.0, y - double(t.y + t.h - 1)});
        const double d = std::hypot(dx, dy);
        // On a box: the smallest box under the point; near boxes: the nearest.
        if (d < bestDistance || (d == 0.0 && best && bestDistance == 0.0 && t.w * t.h < best->w * best->h)) {
            best = &t;
            bestDistance = d;
        }
    }
    if (!best) return false;
    lockedId_ = best->id;
    relockWait_ = 0;
    assignSlots();
    return true;
}

bool WarmTracker::lock(int id) {
    for (const WarmTrack& t : tracks_)
        if (t.id == id && t.confirmed && !t.dismissed) {
            lockedId_ = id;
            relockWait_ = 0;
            assignSlots();
            return true;
        }
    return false;
}

std::vector<WarmTrack> WarmTracker::candidates() const {
    std::vector<WarmTrack> out;
    if (!single_) return out;
    for (const WarmTrack& t : tracks_)
        if (t.confirmed && !t.dismissed && t.misses == 0 && t.id != lockedId_) out.push_back(t);
    return out;
}

std::vector<WarmTrack> WarmTracker::shown() const {
    std::vector<WarmTrack> out;
    for (const WarmTrack& t : tracks_)
        if (t.slot >= 0) out.push_back(t);
    std::sort(out.begin(), out.end(), [](const WarmTrack& a, const WarmTrack& b) { return a.slot < b.slot; });
    return out;
}

}  // namespace ircam
