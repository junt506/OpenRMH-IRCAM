// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The P3 vendor protocol against a scripted transport: every transfer must match the sequence upstream's
// p3_winusb_camera.cpp sends (bmRequestType, bRequest, wIndex, lengths, timeouts, retries, skipped packets).

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "doctest.h"

#include "ircam/camera/p3_protocol.h"

using namespace ircam::cam;

namespace {

struct Call {
    std::string kind;  // "ctl", "alt", "bulk"
    std::uint8_t requestType = 0, request = 0;
    std::uint16_t index = 0, length = 0;
    unsigned timeout = 0;
    std::vector<std::uint8_t> out;  // data sent (OUT control)
    int alt = -1;
};

struct FakeTransport : p3::Transport {
    std::vector<Call> calls;
    std::deque<int> controlResults;  // per control call; default: full length
    std::deque<int> bulkResults;     // per bulk read; default: a full frame
    std::uint8_t responseByte = 0x5A;
    bool altOk = true;

    int control(const p3::ControlSetup& s, std::uint8_t* data, unsigned timeoutMs) override {
        Call c{"ctl", s.requestType, s.request, s.index, s.length, timeoutMs, {}, -1};
        if (!(s.requestType & 0x80) && data) c.out.assign(data, data + s.length);
        calls.push_back(c);
        int r = s.length;
        if (!controlResults.empty()) {
            r = controlResults.front();
            controlResults.pop_front();
        }
        if ((s.requestType & 0x80) && data && r > 0)
            for (int i = 0; i < r; i++) data[i] = responseByte;
        return r;
    }
    bool setAltSetting(int iface, int alt) override {
        calls.push_back({"alt", 0, 0, static_cast<std::uint16_t>(iface), 0, 0, {}, alt});
        return altOk;
    }
    int bulkRead(std::uint8_t endpoint, std::uint8_t* buffer, int length, unsigned timeoutMs) override {
        calls.push_back({"bulk", endpoint, 0, 0, static_cast<std::uint16_t>(length > 0xFFFF ? 0xFFFF : length), timeoutMs, {}, -1});
        int r = static_cast<int>(p3::kFrameBytes);
        if (!bulkResults.empty()) {
            r = bulkResults.front();
            bulkResults.pop_front();
        }
        for (int i = 0; i < r && i < length; i++) buffer[i] = static_cast<std::uint8_t>(i);
        return r;
    }
};

bool isCtl(const Call& c, std::uint8_t type, std::uint8_t req, std::uint16_t len, unsigned timeout) {
    return c.kind == "ctl" && c.requestType == type && c.request == req && c.length == len && c.timeout == timeout;
}

}  // namespace

TEST_CASE("P3: CRC16/XMODEM and the 18-byte command layout") {
    const std::string check = "123456789";
    CHECK(p3::crc16Xmodem({reinterpret_cast<const std::uint8_t*>(check.data()), check.size()}) == 0x31C3);  // standard check value

    const auto p = p3::commandPayload(0x01, 0x36, 0x00, 0, 0x43);  // shutter
    CHECK(p[0] == 0x01);
    CHECK(p[1] == 0x36);
    CHECK(p[2] == 0x43);
    CHECK(p[3] == 0x00);
    CHECK(p[4] == 0x00);
    for (int i = 5; i < 16; i++) CHECK(p[i] == 0);
    const std::uint16_t crc = p3::crc16Xmodem(std::span<const std::uint8_t>(p.data(), 16));
    CHECK(p[16] == (crc & 0xFF));
    CHECK(p[17] == (crc >> 8));

    const auto start = p3::commandPayload(0x01, 0x2f, 0x00, 1);  // start-stream: byte2 0x81, length 1 LE
    CHECK(start[2] == 0x81);
    CHECK(start[12] == 1);
    CHECK(start[13] == 0);
    const auto big = p3::commandPayload(0x01, 0x01, 0x07, 0x01020304);
    CHECK(big[4] == 0x07);
    CHECK(big[12] == 0x04);
    CHECK(big[15] == 0x01);
}

TEST_CASE("P3: shutter and range are write + ready poll only, with no trailing poll") {
    FakeTransport t;
    p3::Device d(t, [](unsigned) {});
    REQUIRE(d.triggerShutterCalibration());
    REQUIRE(t.calls.size() == 2);
    CHECK(isCtl(t.calls[0], 0x41, 0x20, 18, 300));
    const auto shutter = p3::commandPayload(0x01, 0x36, 0x00, 0, 0x43);
    CHECK(t.calls[0].out == std::vector<std::uint8_t>(shutter.begin(), shutter.end()));
    CHECK(isCtl(t.calls[1], 0xC1, 0x22, 1, 3000));  // the slow ready poll while the shutter moves

    t.calls.clear();
    REQUIRE(d.setTemperatureRange(true));
    REQUIRE(t.calls.size() == 2);
    CHECK(t.calls[0].out[0] == 0x01);
    CHECK(t.calls[0].out[1] == 0x2f);
    CHECK(t.calls[0].out[2] == 0x41);
    CHECK(t.calls[0].out[4] == 0x00);  // high range: 100-600 C
    t.calls.clear();
    REQUIRE(d.setTemperatureRange(false));
    CHECK(t.calls[0].out[4] == 0x01);  // low range: -20-150 C
}

TEST_CASE("P3: a command with a response reads exactly that length, then a trailing poll") {
    FakeTransport t;
    p3::Device d(t, [](unsigned) {});
    std::uint8_t out[4] = {};
    REQUIRE(d.sendCommand(0x01, 0x01, 0x05, 4, out));
    REQUIRE(t.calls.size() == 4);
    CHECK(isCtl(t.calls[0], 0x41, 0x20, 18, 300));
    CHECK(isCtl(t.calls[1], 0xC1, 0x22, 1, 3000));
    CHECK(isCtl(t.calls[2], 0xC1, 0x21, 4, 300));
    CHECK(isCtl(t.calls[3], 0xC1, 0x22, 1, 300));
    for (std::uint8_t b : out) CHECK(b == 0x5A);

    FakeTransport shortRead;
    shortRead.controlResults = {18, 1, 3};  // the response comes back short
    p3::Device d2(shortRead, [](unsigned) {});
    CHECK_FALSE(d2.sendCommand(0x01, 0x01, 0x05, 4, out));
    CHECK(d2.lastError() == "P3 command response failed or short");
}

TEST_CASE("P3: start-stream switches alt setting 1, unlocks, and retries a cold camera") {
    FakeTransport t;
    // Two failed start commands (the write fails), then success: write, ready poll, 1-byte response, trailing poll.
    t.controlResults = {0 /*unlock*/, -1, -1, 18, 1, 1, 1};
    std::vector<unsigned> slept;
    p3::Device d(t, [&](unsigned ms) { slept.push_back(ms); });
    REQUIRE(d.startStream());
    CHECK(d.streaming());
    REQUIRE(t.calls.size() >= 7);
    CHECK(t.calls[0].kind == "alt");
    CHECK(t.calls[0].index == 1);
    CHECK(t.calls[0].alt == 1);
    CHECK(isCtl(t.calls[1], 0x40, 0xEE, 0, 300));
    CHECK(t.calls[1].index == 1);
    CHECK(slept == std::vector<unsigned>{500, 500});
    CHECK(d.startStream());  // already streaming: no new transfers
    const auto n = t.calls.size();
    REQUIRE(d.stopStream());
    REQUIRE(t.calls.size() == n + 1);
    CHECK(t.calls.back().kind == "alt");
    CHECK(t.calls.back().alt == 0);

    FakeTransport dead;
    dead.controlResults = std::deque<int>(1 + 20, -1);
    std::vector<unsigned> waits;
    p3::Device d3(dead, [&](unsigned ms) { waits.push_back(ms); });
    CHECK_FALSE(d3.startStream());
    CHECK(waits.size() == 20);
    CHECK(d3.lastError().rfind("Start-stream command failed: ", 0) == 0);
}

TEST_CASE("P3: frames skip the 12-byte packets; pool 5 padding repeats the last 6 pixels") {
    FakeTransport t;
    p3::Device d(t, [](unsigned) {});
    std::vector<std::uint8_t> frame;
    CHECK_FALSE(d.readFrame(frame));  // not streaming yet
    t.controlResults = {0, 18, 1, 1, 1};
    REQUIRE(d.startStream());
    t.calls.clear();
    t.bulkResults = {12, 12, static_cast<int>(p3::kFrameBytes)};
    REQUIRE(d.readFrame(frame));
    CHECK(frame.size() == p3::kFrameBytes);
    REQUIRE(t.calls.size() == 3);
    for (const auto& c : t.calls) {
        CHECK(c.kind == "bulk");
        CHECK(c.requestType == p3::kStreamEndpoint);
        CHECK(c.timeout == 500);
    }
    t.bulkResults = std::deque<int>(12, 12);  // never a full frame
    CHECK_FALSE(d.readFrame(frame));
    CHECK(d.lastError() == "Timed out waiting for a full video frame");

    std::vector<std::uint8_t> f(p3::kFrameBytes);
    for (std::size_t i = 0; i < f.size(); i++) f[i] = static_cast<std::uint8_t>(i * 7);
    const std::vector<std::uint8_t> tail(f.end() - 12, f.end());
    p3::appendPool5Padding(f);
    CHECK(f.size() == p3::kFrameBytes + 12);
    CHECK(std::vector<std::uint8_t>(f.end() - 12, f.end()) == tail);
    CHECK(std::vector<std::uint8_t>(f.end() - 24, f.end() - 12) == tail);
}

#ifdef IRCAM_HAVE_LIBUSB
#include "ircam/camera/p3_libusb_backend.h"

TEST_CASE("P3 libusb backend: without a P3 it enumerates nothing and fails to open cleanly") {
    ircam::cam::P3LibusbBackend backend;
    for (const auto& d : backend.enumerate()) CHECK(d.usb == p3::kUsbId);  // normally empty: nobody here owns a P3
    ircam::cam::DeviceInfo missing;
    missing.backend = "p3-libusb";
    missing.id = "usb:250-9";
    std::string error;
    CHECK_FALSE(backend.open(missing, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(backend.isOpen());
    CHECK(backend.calibrate() == ircam::cam::ControlResult::NotSupported);
    CHECK_FALSE(backend.start([](const ircam::cam::Frame&) {}, &error));
    backend.stop();  // idempotent
}
#endif
