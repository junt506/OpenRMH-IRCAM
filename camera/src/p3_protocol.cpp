// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/camera/p3_protocol.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace ircam::cam::p3 {

std::uint16_t crc16Xmodem(std::span<const std::uint8_t> data) {
    std::uint16_t crc = 0;
    for (std::uint8_t byte : data) {
        crc = static_cast<std::uint16_t>(crc ^ (byte << 8));
        for (int bit = 0; bit < 8; bit++)
            crc = (crc & 0x8000) ? static_cast<std::uint16_t>((crc << 1) ^ 0x1021) : static_cast<std::uint16_t>(crc << 1);
    }
    return crc;
}

std::array<std::uint8_t, 18> commandPayload(std::uint8_t opcodeHi, std::uint8_t opcodeLo, std::uint8_t paramId,
                                            std::uint32_t expectedResponseLen, std::uint8_t byte2) {
    std::array<std::uint8_t, 18> p{};
    p[0] = opcodeHi;
    p[1] = opcodeLo;
    p[2] = byte2;
    p[3] = 0x00;
    p[4] = paramId;
    for (int i = 0; i < 4; i++) p[12 + i] = static_cast<std::uint8_t>(expectedResponseLen >> (8 * i));
    const std::uint16_t crc = crc16Xmodem(std::span<const std::uint8_t>(p.data(), 16));
    p[16] = static_cast<std::uint8_t>(crc & 0xFF);
    p[17] = static_cast<std::uint8_t>(crc >> 8);
    return p;
}

Device::Device(Transport& transport, Sleep sleep) : transport_(transport), sleep_(std::move(sleep)) {
    if (!sleep_) sleep_ = [](unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
}

std::string Device::lastError() const {
    std::lock_guard lock(errorMutex_);
    return lastError_;
}

void Device::fail(std::string text) {
    std::lock_guard lock(errorMutex_);
    lastError_ = std::move(text);
}

bool Device::sendCommand(std::uint8_t opcodeHi, std::uint8_t opcodeLo, std::uint8_t paramId, std::uint32_t expectedResponseLen,
                         std::uint8_t* responseOut, std::uint8_t byte2) {
    auto payload = commandPayload(opcodeHi, opcodeLo, paramId, expectedResponseLen, byte2);
    if (transport_.control({0x41, 0x20, 0, 0, static_cast<std::uint16_t>(payload.size())}, payload.data(), 300) !=
        static_cast<int>(payload.size())) {
        fail("P3 command write failed");
        return false;
    }
    std::uint8_t poll = 0;
    if (transport_.control({0xC1, 0x22, 0, 0, 1}, &poll, 3000) < 0) {  // "ready" poll
        fail("P3 ready poll failed");
        return false;
    }
    std::uint8_t scratch[64];
    if (expectedResponseLen > 0 && expectedResponseLen <= sizeof scratch) {
        const int got = transport_.control({0xC1, 0x21, 0, 0, static_cast<std::uint16_t>(expectedResponseLen)}, scratch, 300);
        if (got != static_cast<int>(expectedResponseLen)) {
            fail("P3 command response failed or short");
            return false;
        }
        if (responseOut) std::copy_n(scratch, expectedResponseLen, responseOut);
        std::uint8_t trail = 0;
        (void)transport_.control({0xC1, 0x22, 0, 0, 1}, &trail, 300);  // trailing poll, result ignored as upstream
    }
    return true;
}

bool Device::startStream() {
    if (streaming_) return true;
    if (!transport_.setAltSetting(kStreamInterface, 1)) {
        fail("P3: setting interface 1 to alternate setting 1 failed");
        return false;
    }
    (void)transport_.control({0x40, 0xEE, 0, 1, 0}, nullptr, 300);  // unlock; best effort, no data stage
    bool started = false;
    for (int attempt = 0; attempt < 20 && !started; attempt++) {
        started = sendCommand(0x01, 0x2f, 0x00, 1);
        if (!started) sleep_(500);
    }
    if (!started) {
        fail("Start-stream command failed: " + lastError());
        return false;
    }
    streaming_ = true;
    return true;
}

bool Device::stopStream() {
    if (!streaming_) return true;
    (void)transport_.setAltSetting(kStreamInterface, 0);
    streaming_ = false;
    return true;
}

bool Device::triggerShutterCalibration() { return sendCommand(0x01, 0x36, 0x00, 0, nullptr, 0x43); }

bool Device::setTemperatureRange(bool highRange) { return sendCommand(0x01, 0x2f, highRange ? 0x00 : 0x01, 0, nullptr, 0x41); }

bool Device::readFrame(std::vector<std::uint8_t>& frame) {
    if (!streaming_) {
        fail("P3: not streaming");
        return false;
    }
    frame.resize(kFrameBytes);
    for (int attempt = 0; attempt < 12; attempt++) {
        const int got = transport_.bulkRead(kStreamEndpoint, frame.data(), static_cast<int>(kFrameBytes), 500);
        if (got < 0) {
            fail("P3 bulk read failed");
            return false;
        }
        if (got == 12) continue;  // the two small packets before each frame
        if (got == static_cast<int>(kFrameBytes)) return true;
    }
    fail("Timed out waiting for a full video frame");
    return false;
}

void appendPool5Padding(std::vector<std::uint8_t>& frame) {
    if (frame.size() < 12) return;
    const std::size_t n = frame.size();
    frame.resize(n + 12);
    std::copy_n(frame.begin() + static_cast<std::ptrdiff_t>(n - 12), 12, frame.begin() + static_cast<std::ptrdiff_t>(n));
}

}  // namespace ircam::cam::p3
