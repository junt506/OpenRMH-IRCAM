// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include <array>
#include <cstdint>
#include <thread>

#include "doctest.h"
#include "ircam/camera/triple_buffer.h"

using ircam::cam::TripleBuffer;

TEST_CASE("TripleBuffer: the consumer gets the newest published value") {
    TripleBuffer<int> tb;
    CHECK_FALSE(tb.update());
    tb.back() = 1;
    tb.publish();
    CHECK(tb.update());
    CHECK(tb.front() == 1);
    CHECK_FALSE(tb.update());  // nothing new
    CHECK(tb.front() == 1);
    tb.back() = 2;
    tb.publish();
    tb.back() = 3;
    tb.publish();  // 2 is overwritten before the consumer looks
    CHECK(tb.update());
    CHECK(tb.front() == 3);
    CHECK_FALSE(tb.update());
}

TEST_CASE("TripleBuffer: concurrent producer and consumer never tear a value and never go backwards") {
    struct Payload {
        std::uint64_t sequence = 0;
        std::array<std::uint64_t, 512> words{};  // all equal to sequence when complete
    };
    TripleBuffer<Payload> tb;
    constexpr std::uint64_t kCount = 200000;
    std::thread producer([&] {
        for (std::uint64_t s = 1; s <= kCount; s++) {
            Payload& p = tb.back();
            p.sequence = s;
            p.words.fill(s);
            tb.publish();
        }
    });
    std::uint64_t last = 0, seen = 0;
    bool torn = false, backwards = false;
    while (last < kCount) {
        if (!tb.update()) continue;
        const Payload& p = tb.front();
        for (std::uint64_t w : p.words) torn |= (w != p.sequence);
        backwards |= (p.sequence <= last);
        last = p.sequence;
        seen++;
    }
    producer.join();
    CHECK_FALSE(torn);
    CHECK_FALSE(backwards);
    CHECK(last == kCount);
    CHECK(seen >= 1);
}
