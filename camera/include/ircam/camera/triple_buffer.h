// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Lock-free triple buffer (handover §7 "Hand-off"): one producer thread, one consumer thread. The producer fills the
// back slot and publishes it without waiting; the consumer always takes the newest published value and never sees
// a half-written one. Values that are overwritten before the consumer looks are skipped (the newest wins).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace ircam::cam {

template <typename T>
class TripleBuffer {
public:
    TripleBuffer() = default;
    TripleBuffer(const TripleBuffer&) = delete;
    TripleBuffer& operator=(const TripleBuffer&) = delete;

    // Producer: the slot to fill. Valid until publish(); it keeps whatever it held before (reuse its capacity).
    T& back() { return slots_[back_]; }

    // Producer: make back() the newest value and take a fresh back slot.
    void publish() {
        const std::uint8_t previous = middle_.exchange(static_cast<std::uint8_t>(back_ | kFresh), std::memory_order_acq_rel);
        back_ = previous & kIndex;
    }

    // Consumer: if a value was published since the last call, make it current and return true.
    bool update() {
        if ((middle_.load(std::memory_order_relaxed) & kFresh) == 0) return false;
        const std::uint8_t previous = middle_.exchange(front_, std::memory_order_acq_rel);
        front_ = previous & kIndex;
        return true;
    }

    // Consumer: the current value (the newest one as of the last update() that returned true).
    const T& front() const { return slots_[front_]; }
    T& front() { return slots_[front_]; }

private:
    static constexpr std::uint8_t kIndex = 0x3;
    static constexpr std::uint8_t kFresh = 0x4;
    std::array<T, 3> slots_{};
    std::uint8_t back_ = 0;                // owned by the producer
    std::atomic<std::uint8_t> middle_{1};  // shared: index | kFresh
    std::uint8_t front_ = 2;               // owned by the consumer
};

}  // namespace ircam::cam
