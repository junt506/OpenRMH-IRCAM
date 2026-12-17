// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking (design 2026-12-12 Part B): identities over time, grace, pins, dismissals, ten at most.
#include <algorithm>
#include <cmath>
#include <vector>

#include "doctest.h"

#include "ircam/warm_tracking.h"

namespace {

ircam::WarmObject at(double cx, double cy, int area = 80, double warmth = 10.0, bool moving = false) {
    ircam::WarmObject o;
    o.cx = cx;
    o.cy = cy;
    const int side = std::max(1, int(std::sqrt(double(area))));
    o.x = int(cx) - side / 2;
    o.y = int(cy) - side / 2;
    o.w = o.h = side;
    o.area = area;
    o.peak = 34.0;
    o.warmth = warmth;
    o.moving = moving;
    return o;
}

const ircam::WarmTrack* nearest(const std::vector<ircam::WarmTrack>& tracks, double x, double y) {
    const ircam::WarmTrack* best = nullptr;
    for (const auto& t : tracks)
        if (!best || std::hypot(t.cx - x, t.cy - y) < std::hypot(best->cx - x, best->cy - y)) best = &t;
    return best;
}

}  // namespace

TEST_CASE("tracker: one object, one stable track") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 100; k++) tr.update({at(100 + (k % 3), 80 - (k % 2))}, false, false);
    const auto shown = tr.shown();
    REQUIRE(shown.size() == 1);
    CHECK(shown[0].slot == 0);
    CHECK(shown[0].id == 1);
}

TEST_CASE("tracker: crossing keeps identities") {
    ircam::WarmTracker tr;
    int idLeft = -1, idRight = -1;
    for (int k = 0; k < 40; k++) {
        const double a = 40 + 4 * k, b = 200 - 4 * k;  // they cross around k = 20
        tr.update({at(a, 96), at(b, 100)}, false, false);
        if (k == 2) {
            idLeft = nearest(tr.shown(), a, 96)->id;
            idRight = nearest(tr.shown(), b, 100)->id;
        }
    }
    REQUIRE(tr.shown().size() == 2);
    CHECK(nearest(tr.shown(), 40 + 4 * 39, 96)->id == idLeft);
    CHECK(nearest(tr.shown(), 200 - 4 * 39, 100)->id == idRight);
}

TEST_CASE("tracker: grace and end") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({at(50, 50)}, false, false);
    for (int k = 0; k < ircam::WarmTracker::kGraceFrames; k++) {
        tr.update({}, false, false);
        CHECK(tr.shown().size() == 1);
    }
    tr.update({}, false, false);
    CHECK(tr.shown().empty());
}

TEST_CASE("tracker: a pinned track survives and picks up again") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({at(60, 60)}, false, false);
    const int id = tr.shown()[0].id;
    tr.pin(id, true);
    for (int k = 0; k < 100; k++) tr.update({}, false, false);
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].lost);
    tr.update({at(66, 63)}, false, false);
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].id == id);
    CHECK_FALSE(tr.shown()[0].lost);
    tr.pin(id, false);
    CHECK_FALSE(tr.shown()[0].pinned);
}

TEST_CASE("tracker: a dismissed target stays hidden until it leaves") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({at(80, 80)}, false, false);
    const int id = tr.shown()[0].id;
    tr.dismiss(id);
    for (int k = 0; k < 30; k++) tr.update({at(80 + k % 2, 80)}, false, false);
    CHECK(tr.shown().empty());
    for (int k = 0; k < 40; k++) tr.update({}, false, false);  // it leaves
    for (int k = 0; k < ircam::WarmTracker::kConfirmFrames; k++) tr.update({at(80, 80)}, false, false);  // back: a new target
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].id != id);
}

TEST_CASE("tracker: at most ten shown, pinned first") {
    ircam::WarmTracker tr;
    std::vector<ircam::WarmObject> objects;
    for (int i = 0; i < 12; i++) objects.push_back(at(20 + 18 * i, 40 + 10 * (i % 3), 80, 5.0 + i));
    for (int k = 0; k < 3; k++) tr.update(objects, false, false);
    auto shown = tr.shown();
    REQUIRE(shown.size() == 10);
    std::vector<int> slots;
    for (const auto& t : shown) slots.push_back(t.slot);
    std::sort(slots.begin(), slots.end());
    for (int i = 0; i < 10; i++) CHECK(slots[std::size_t(i)] == i);
    // A hidden track, pinned, is shown.
    int hidden = -1;
    for (const auto& t : tr.tracks()) {
        bool isShown = false;
        for (const auto& s : shown) isShown = isShown || s.id == t.id;
        if (!isShown) hidden = t.id;
    }
    REQUIRE(hidden > 0);
    tr.pin(hidden, true);
    tr.update(objects, false, false);
    shown = tr.shown();
    CHECK(shown.size() == 10);
    CHECK(std::any_of(shown.begin(), shown.end(), [&](const ircam::WarmTrack& t) { return t.id == hidden; }));
}

TEST_CASE("tracker: movement starts tracks, it does not keep them") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({at(100, 100, 80, 10, false)}, true, false);
    CHECK(tr.shown().empty());  // still: no track
    for (int k = 0; k < 5; k++) tr.update({at(100 + 4 * k, 100, 80, 10, true)}, true, false);
    REQUIRE(tr.shown().size() == 1);
    for (int k = 0; k < 30; k++) tr.update({at(116, 100, 80, 10, false)}, true, false);  // it stops: kept
    CHECK(tr.shown().size() == 1);
    for (int k = 0; k < 5; k++) tr.update({at(116, 100, 80, 10, false), at(30, 30, 80, 10, true)}, true, true);  // the camera moves
    CHECK(tr.shown().size() == 1);  // the existing track continues, nothing new starts
}

TEST_CASE("tracker: a target splitting keeps the larger part") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({at(120, 90, 200)}, false, false);
    const int id = tr.shown()[0].id;
    for (int k = 0; k < 5; k++) tr.update({at(116, 90, 150), at(132, 90, 40)}, false, false);  // behind a post
    const auto shown = tr.shown();  // nearest() points into it: keep it alive
    const ircam::WarmTrack* big = nearest(shown, 116, 90);
    REQUIRE(big != nullptr);
    CHECK(big->id == id);
    CHECK(std::abs(big->cx - 116) < 3);
}

TEST_CASE("tracker: a lost track stays in the frame and ends at its edge") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 6; k++) tr.update({at(200 + 8 * k, 100)}, false, false, 256, 192);  // fast, to the right
    for (int k = 0; k < 20; k++) {
        tr.update({}, false, false, 256, 192);
        for (const auto& t : tr.shown()) {
            CHECK(t.cx >= 0);
            CHECK(t.cx <= 255);
            CHECK(t.x >= 0);
            CHECK(t.x + t.w <= 256);
        }
    }
    CHECK(tr.shown().empty());  // coasted out of the frame: ended, not kept as an empty tile
}

TEST_CASE("tracker: a large lost track does not jump to a far object") {
    ircam::WarmTracker tr;
    ircam::WarmObject big = at(60, 100, 4000);
    big.w = 240;
    big.h = 48;
    big.x = 0;
    for (int k = 0; k < 3; k++) tr.update({big}, false, false, 256, 192);
    const int id = tr.shown().front().id;
    tr.update({at(200, 40)}, false, false, 256, 192);  // 150 px away
    for (const auto& t : tr.shown())
        if (t.id == id) CHECK(std::abs(t.cx - 200) > 50);  // not grabbed
}

TEST_CASE("tracker: ids keep increasing after a reset") {
    ircam::WarmTracker tr;
    tr.update({at(50, 50)}, false, false);
    const int first = tr.tracks().front().id;
    tr.reset();
    tr.update({at(50, 50)}, false, false);
    CHECK(tr.tracks().front().id > first);
}

namespace {

ircam::WarmObject box(int x, int y, int w, int h) {
    ircam::WarmObject o;
    o.x = x;
    o.y = y;
    o.w = w;
    o.h = h;
    o.cx = x + (w - 1) / 2.0;
    o.cy = y + (h - 1) / 2.0;
    o.area = w * h;
    o.peak = 31.0;
    o.warmth = 9.0;
    return o;
}

}  // namespace

TEST_CASE("tracker: a flicker never gets a tile") {
    ircam::WarmTracker tr;
    for (int k = 0; k < ircam::WarmTracker::kConfirmFrames - 1; k++) {
        tr.update({at(100, 100)}, false, false);
        CHECK(tr.shown().empty());
    }
    tr.update({}, false, false);
    CHECK(tr.shown().empty());
    CHECK(tr.tracks().empty());  // a tentative track missing a frame ends at once
    for (int k = 0; k < ircam::WarmTracker::kConfirmFrames; k++) tr.update({at(100, 100)}, false, false);
    CHECK(tr.shown().size() == 1);  // seen three frames in a row: shown
}

TEST_CASE("tracker: a piece inside a tracked box starts no track") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({box(80, 40, 80, 120)}, false, false);
    REQUIRE(tr.tracks().size() == 1);
    for (int k = 0; k < 10; k++) tr.update({box(84, 40, 76, 120), box(100, 60, 12, 12)}, false, false);  // a hand, split off
    CHECK(tr.tracks().size() == 1);
    CHECK(tr.shown().size() == 1);
    for (int k = 0; k < ircam::WarmTracker::kConfirmFrames - 1; k++)  // a piece apart for a moment: no tile either
        tr.update({box(90, 40, 70, 120), box(60, 100, 8, 20)}, false, false);
    tr.update({box(90, 40, 70, 120)}, false, false);
    CHECK(tr.shown().size() == 1);
}

TEST_CASE("tracker: a blob that grows keeps its track") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({box(100, 60, 40, 40)}, false, false);
    const int id = tr.shown().front().id;
    for (int k = 0; k < 5; k++) tr.update({box(100, 60, 100, 100)}, false, false);  // the rest of the body warms into view
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown().front().id == id);
}

TEST_CASE("tracker: boxes move smoothly") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({box(100, 60, 20, 20)}, false, false);
    REQUIRE(tr.shown().front().x == 100);
    tr.update({box(102, 60, 20, 20)}, false, false);
    CHECK(tr.shown().front().x == 101);  // a small move (jitter): half way this frame
    for (int k = 0; k < 10; k++) tr.update({box(102, 60, 20, 20)}, false, false);
    CHECK(tr.shown().front().x == 102);  // and there soon after
    tr.update({box(112, 60, 20, 20)}, false, false);
    CHECK(tr.shown().front().x == 112);  // a real move: at once (2026-12-16: boxes lagged behind)
    tr.update({box(112, 60, 28, 20)}, false, false);
    CHECK(tr.shown().front().x == 112);  // only grown a little: the edge that stays, stays, the other goes half way
    CHECK(tr.shown().front().w == 24);
    tr.update({box(112, 60, 60, 20)}, false, false);
    CHECK(tr.shown().front().w == 60);  // coming into the picture: at once
}

// Hottest lock (design 2026-12-12 tracking lock): one target, the hottest, until it leaves.
namespace {

ircam::WarmObject hot(double cx, double cy, double peak) {
    ircam::WarmObject o = at(cx, cy, 100);
    o.peak = peak;
    return o;
}

int idNear(const ircam::WarmTracker& tr, double x, double y) {
    const ircam::WarmTrack* t = nearest(tr.tracks(), x, y);
    return t ? t->id : 0;
}

}  // namespace

TEST_CASE("lock: picks the hottest and stays when a hotter one appears") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 3; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36)}, false, false, 256, 192);
    const int b = idNear(tr, 180, 100);
    REQUIRE(tr.lockedId() == b);
    for (int k = 0; k < 20; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36), hot(120, 150, 45)}, false, false, 256, 192);
    CHECK(tr.lockedId() == b);
    const auto shown = tr.shown();
    REQUIRE(shown.size() == 1);
    CHECK(shown[0].id == b);
    CHECK(shown[0].slot == 0);
}

TEST_CASE("lock: leaving the frame releases, then the hottest after the wait") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 5; k++) tr.update({hot(60, 60, 33), hot(230 + 4 * k, 100, 36)}, false, false, 256, 192);
    const int a = idNear(tr, 60, 60);
    REQUIRE(tr.lockedId() != a);
    int frames = 0;
    while (tr.lockedId() != 0 && frames < 10) {  // it runs out of the right edge
        tr.update({hot(60, 60, 33)}, false, false, 256, 192);
        frames++;
    }
    CHECK(frames <= 3);  // released at once, not after the grace
    for (int k = 1; k < ircam::WarmTracker::kRelockFrames; k++) {
        tr.update({hot(60, 60, 33)}, false, false, 256, 192);
        CHECK(tr.lockedId() == 0);  // a short wait before the next target
    }
    tr.update({hot(60, 60, 33)}, false, false, 256, 192);
    CHECK(tr.lockedId() == a);
}

TEST_CASE("lock: lockAt moves the lock; a point on nothing changes nothing") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 3; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36)}, false, false, 256, 192);
    const int a = idNear(tr, 60, 60), b = idNear(tr, 180, 100);
    REQUIRE(tr.lockedId() == b);
    CHECK(tr.lockAt(61, 59));
    CHECK(tr.lockedId() == a);
    CHECK_FALSE(tr.lockAt(5, 185));
    CHECK(tr.lockedId() == a);
    for (int k = 0; k < 10; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36)}, false, false, 256, 192);
    CHECK(tr.lockedId() == a);  // the chosen target stays, though the other is hotter
}

TEST_CASE("lock: dismiss moves to the next hottest at once") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 3; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36)}, false, false, 256, 192);
    const int a = idNear(tr, 60, 60), b = idNear(tr, 180, 100);
    REQUIRE(tr.lockedId() == b);
    tr.dismiss(b);
    CHECK(tr.lockedId() == a);
    for (int k = 0; k < 5; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36)}, false, false, 256, 192);
    CHECK(tr.lockedId() == a);
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].id == a);
}

TEST_CASE("lock: only the locked track has a slot; candidates are the others") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 3; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36), hot(120, 150, 30)}, false, false, 256, 192);
    CHECK(tr.shown().size() == 1);
    const auto c = tr.candidates();
    CHECK(c.size() == 2);
    for (const auto& t : c) CHECK(t.id != tr.lockedId());
    tr.setSingle(false);  // ALL: everyone shown again
    CHECK(tr.shown().size() == 3);
}

TEST_CASE("lock: lock(id) chooses that target; an unknown id changes nothing") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 3; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36)}, false, false, 256, 192);
    const int a = idNear(tr, 60, 60), b = idNear(tr, 180, 100);
    REQUIRE(tr.lockedId() == b);
    CHECK(tr.lock(a));
    CHECK(tr.lockedId() == a);
    CHECK_FALSE(tr.lock(999));
    CHECK(tr.lockedId() == a);
}

// Final review fixes (2026-12-12).
TEST_CASE("tracker: a small object left inside a vanished target's box does not take its track") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 5; k++) tr.update({box(80, 20, 100, 160)}, false, false, 256, 192);  // a person, locked
    const int person = tr.lockedId();
    REQUIRE(person != 0);
    for (int k = 0; k < 40; k++) tr.update({box(122, 92, 20, 15)}, false, false, 256, 192);  // only a warm seat is left
    for (const auto& t : tr.tracks())
        if (t.id == person) CHECK(t.misses > 0);  // never matched to the seat
    CHECK(tr.lockedId() != person);
}

TEST_CASE("tracker: a target fading out at the frame's edge ends at once") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 5; k++) tr.update({box(200, 60, 56, 80)}, false, false, 256, 192);  // standing at the right edge
    REQUIRE(tr.lockedId() != 0);
    int frames = 0;
    while (tr.lockedId() != 0 && frames < 30) {  // no longer detected (it left), no velocity
        tr.update({}, false, false, 256, 192);
        frames++;
    }
    CHECK(frames <= 3);
}

TEST_CASE("lock: candidates are only targets seen this frame") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 3; k++) tr.update({hot(60, 60, 33), hot(180, 100, 36)}, false, false, 256, 192);
    REQUIRE(tr.candidates().size() == 1);
    tr.update({hot(180, 100, 36)}, false, false, 256, 192);  // the other one has gone (its track coasts)
    CHECK(tr.candidates().empty());
}

TEST_CASE("tracker: a close target spanning the frame survives a short miss") {
    ircam::WarmTracker tr;
    tr.setSingle(true);
    for (int k = 0; k < 5; k++) tr.update({box(40, 0, 180, 192)}, false, false, 256, 192);  // top to bottom, still
    const int id = tr.lockedId();
    REQUIRE(id != 0);
    for (int k = 0; k < 3; k++) tr.update({}, false, false, 256, 192);  // the detector misses it for three frames
    tr.update({box(40, 0, 180, 192)}, false, false, 256, 192);
    CHECK(tr.lockedId() == id);
}

// The aim (the hot core's middle) and the core's box glide like the box, and coast with the track.
TEST_CASE("tracker: the aim and the core follow the object smoothly") {
    auto aimed = [](double ax, double ay) {
        ircam::WarmObject o = at(100, 100, 400);
        o.ax = ax;
        o.ay = ay;
        o.kx = int(ax) - 4;
        o.ky = int(ay) - 4;
        o.kw = o.kh = 8;
        return o;
    };
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({aimed(100, 90)}, false, false);
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].ax == doctest::Approx(100.0));
    CHECK(tr.shown()[0].ay == doctest::Approx(90.0));
    CHECK(tr.shown()[0].kx == 96);
    CHECK(tr.shown()[0].kw == 8);
    tr.update({aimed(100, 100)}, false, false);
    CHECK(tr.shown()[0].ay == doctest::Approx(95.0));  // half way this frame
    for (int k = 0; k < 12; k++) tr.update({aimed(100, 100)}, false, false);
    CHECK(tr.shown()[0].ay == doctest::Approx(100.0).epsilon(0.01));
    CHECK(tr.shown()[0].ky == 96);
}

TEST_CASE("tracker: an object without a core aims at its centroid") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 4; k++) tr.update({at(60, 70, 100)}, false, false);
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].ax == doctest::Approx(60.0));
    CHECK(tr.shown()[0].ay == doctest::Approx(70.0));
    CHECK(tr.shown()[0].kw == tr.shown()[0].w);
}

// Review (2026-12-15): two equally hot cores in one object (two faces merged, a face and a hand) must not pull the
// aim into the gap between them. The aim keeps the core nearest it unless another clearly holds more heat (1.3x), and
// then jumps to it.
namespace {

ircam::WarmObject twoCores(double heatA, double heatB, bool bFirst) {
    ircam::WarmObject o = at(100, 100, 2000);
    ircam::WarmCore a{80, 100, 75, 95, 10, 10, heatA}, b{120, 100, 115, 95, 10, 10, heatB};
    o.cores[0] = bFirst ? b : a;
    o.cores[1] = bFirst ? a : b;
    o.coreCount = 2;
    o.ax = o.cores[0].ax;
    o.ay = o.cores[0].ay;
    o.kx = o.cores[0].kx;
    o.ky = o.cores[0].ky;
    o.kw = o.cores[0].kw;
    o.kh = o.cores[0].kh;
    return o;
}

}  // namespace

TEST_CASE("tracker: the aim stays on one of two equally hot cores") {
    ircam::WarmTracker tr;
    tr.update({twoCores(100, 99, false)}, false, false);  // starts on the hotter: a, at 80
    for (int k = 0; k < 20; k++) tr.update({twoCores(100, 101 + (k % 2), k % 2 == 0)}, false, false);  // b now and then first
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].ax == doctest::Approx(80.0));
    CHECK(tr.shown()[0].kx == 75);
}

TEST_CASE("tracker: the aim jumps to a core clearly hotter than its own") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 4; k++) tr.update({twoCores(100, 99, false)}, false, false);
    tr.update({twoCores(100, 140, true)}, false, false);
    REQUIRE(tr.shown().size() == 1);
    CHECK(tr.shown()[0].ax == doctest::Approx(120.0));  // at once, not through the gap
    CHECK(tr.shown()[0].kx == 115);
}

// Halos (ADR-042, review 2026-12-15): a halo starts no track, but a track already following an object keeps it while
// it is a halo (a person walking past a hot stove is not lost, nor is a pin).
TEST_CASE("tracker: a halo starts no track") {
    ircam::WarmTracker tr;
    ircam::WarmObject o = at(60, 60, 100);
    o.halo = true;
    for (int k = 0; k < 10; k++) tr.update({o}, false, false);
    CHECK(tr.tracks().empty());
}

TEST_CASE("tracker: a followed object stays followed while it is a halo") {
    for (bool pinned : {false, true}) {
        CAPTURE(pinned);
        ircam::WarmTracker tr;
        ircam::WarmObject o = at(60, 60, 100);
        for (int k = 0; k < 5; k++) tr.update({o}, false, false);
        REQUIRE(tr.shown().size() == 1);
        const int id = tr.shown()[0].id;
        if (pinned) tr.pin(id, true);
        o.halo = true;
        for (int k = 0; k < 30; k++) {  // past the grace
            o.cx = 60 + k;
            o.x = int(o.cx) - 5;
            tr.update({o}, false, false);
        }
        REQUIRE(tr.shown().size() == 1);
        CHECK(tr.shown()[0].id == id);
        CHECK_FALSE(tr.shown()[0].lost);
        CHECK(tr.shown()[0].cx == doctest::Approx(89.0));
    }
}

// Camera motion compensation (2026-12-16): a handheld camera moves the picture 20-40 pixels a frame.
TEST_CASE("tracker: a swinging camera keeps every target, on its object") {
    ircam::WarmTracker tr;
    double ox = 0.0;
    for (int k = 0; k < 60; k++) {
        const double before = ox;
        ox = 45.0 * std::sin(k * 0.6);  // up to 27 pixels a frame
        tr.update({at(90 + ox, 60, 100), at(150 + ox, 70, 100), at(120 + ox, 130, 100)}, false, false, 256, 192, {ox - before, 0.0, true});
        if (k < 3) continue;
        const auto shown = tr.shown();
        REQUIRE(shown.size() == 3);
        for (const auto& t : shown) CHECK(t.id <= 3);  // never a new one
        const double x[3] = {90 + ox, 150 + ox, 120 + ox}, y[3] = {60, 70, 130};
        for (int i = 0; i < 3; i++) {
            const auto* t = nearest(shown, x[i], y[i]);
            CHECK(std::hypot(t->ax - x[i], t->ay - y[i]) < 1.0);
            CHECK(std::fabs(t->x + t->w / 2.0 - x[i]) < 1.6);
        }
    }
}

TEST_CASE("tracker: an unseen target stays at its place in the scene while the camera pans") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({at(60, 90)}, false, false, 256, 192);
    for (int k = 1; k <= 5; k++) tr.update({}, false, false, 256, 192, {16.0, 0.0, true});
    const auto shown = tr.shown();
    REQUIRE(shown.size() == 1);
    CHECK(shown[0].cx == doctest::Approx(140.0).epsilon(0.01));
    const int id = shown[0].id;
    tr.update({at(156, 90)}, false, false, 256, 192, {16.0, 0.0, true});
    CHECK(tr.shown().front().id == id);
    CHECK(tr.shown().front().misses == 0);
}

TEST_CASE("tracker: panned out of the picture, a target ends at once") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 5; k++) tr.update({at(236, 90)}, false, false, 256, 192);
    tr.update({}, false, false, 256, 192, {30.0, 0.0, true});
    CHECK(tr.shown().empty());
}

TEST_CASE("tracker: a still target's box does not shake, a quick one is followed without a lag") {
    ircam::WarmTracker tr;
    for (int k = 0; k < 20; k++) tr.update({at(100, 80, 400)}, false, false, 256, 192);
    tr.update({at(102, 80, 400)}, false, false, 256, 192);  // the detector's jitter: half taken
    CHECK(tr.shown().front().ax == doctest::Approx(101.0));
    for (int k = 1; k <= 10; k++) tr.update({at(102 + 9 * k, 80, 400)}, false, false, 256, 192);
    CHECK(std::fabs(tr.shown().front().ax - 192.0) < 1.0);
}
