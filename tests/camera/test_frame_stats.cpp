// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// CaptureStats: the start-up delay (first to second frame) is reported apart from the steady rate. At HC-1 the P2
// paused 2.8 s after its first frame on every stream start; a 25 fps camera must still read 25 fps.

#include <cstdint>
#include <string>

#include "doctest.h"

#include "ircam/camera/frame_stats.h"

using ircam::cam::CaptureStats;
using ircam::cam::Frame;

namespace {
Frame at(std::int64_t ns, std::uint32_t lost = 0) {
    Frame f;
    f.timestampNs = ns;
    f.lost = lost;
    return f;
}
constexpr std::int64_t kMs = 1'000'000;
}  // namespace

TEST_CASE("CaptureStats: a start-up pause does not lower the steady rate") {
    CaptureStats s;
    s.add(at(0));
    std::int64_t t = 2796 * kMs;  // the P2's pause after frame 0
    for (int i = 1; i < 250; i++, t += 40 * kMs) s.add(at(t));
    CHECK(s.frames() == 250);
    CHECK(s.startupMs() == doctest::Approx(2796.0));
    CHECK(s.fps() == doctest::Approx(25.0));
    CHECK(s.meanIntervalMs() == doctest::Approx(40.0));
    CHECK(s.maxIntervalMs() == doctest::Approx(40.0));
    CHECK(s.seconds() == doctest::Approx(248 * 0.040));
    CHECK(s.lost() == 0);
    const std::string line = s.summary();
    CHECK(line.find("25.00 fps") != std::string::npos);
    CHECK(line.find("lost 0") != std::string::npos);
    CHECK(line.find("start-up 2796 ms") != std::string::npos);
}

TEST_CASE("CaptureStats: lost frames count in the rate and the total") {
    CaptureStats s;
    s.add(at(0));
    s.add(at(40 * kMs, 1));             // one lost before the second frame: in the total, not in the steady rate
    s.add(at(80 * kMs));
    s.add(at(160 * kMs, 1));            // one lost in the steady part: the interval is split over two frames
    s.add(at(200 * kMs));
    CHECK(s.lost() == 2);
    CHECK(s.fps() == doctest::Approx(25.0));  // 3 intervals + 1 lost over 160 ms
    CHECK(s.maxIntervalMs() == doctest::Approx(40.0));
}

TEST_CASE("CaptureStats: too few frames") {
    CaptureStats s;
    CHECK(s.fps() == 0.0);
    s.add(at(0));
    CHECK(s.startupMs() == 0.0);
    CHECK(s.fps() == 0.0);
    s.add(at(40 * kMs));
    CHECK(s.startupMs() == doctest::Approx(40.0));
    CHECK(s.fps() == 0.0);  // no steady interval yet
}
