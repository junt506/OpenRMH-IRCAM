// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Thermal Master P3 (USB 3474:45A2, pool 5) vendor protocol, separated from its transport so that it runs over
// libusb on Linux and can be tested byte for byte without a camera. Every sequence, length, timeout and retry is
// taken from the upstream WinUSB implementation, src/p3_winusb_camera.cpp (reverse engineered from USB captures of
// the vendor app; see its protocol notes), which stays the reference on Windows.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "ircam/cameras.h"

namespace ircam::cam::p3 {

inline constexpr UsbId kUsbId{0x3474, 0x45A2};
inline constexpr std::uint32_t kFrameWidth = 256;
inline constexpr std::uint32_t kFrameHeight = 386;
inline constexpr std::uint32_t kFrameBytes = kFrameWidth * kFrameHeight * 2;  // YUY2, 197632 bytes, no header
inline constexpr std::uint8_t kStreamEndpoint = 0x81;                         // bulk IN on interface 1, alt setting 1
inline constexpr int kControlInterface = 0;
inline constexpr int kStreamInterface = 1;

// CRC16/XMODEM (poly 0x1021, init 0).
std::uint16_t crc16Xmodem(std::span<const std::uint8_t> data);

// The 18-byte command: opcode pair, byte2 (0x81 normally, 0x43 shutter, 0x41 range), 0, parameter, reserved,
// expected response length (uint32 LE), CRC16/XMODEM of bytes 0-15 (LE).
std::array<std::uint8_t, 18> commandPayload(std::uint8_t opcodeHi, std::uint8_t opcodeLo, std::uint8_t paramId,
                                            std::uint32_t expectedResponseLen, std::uint8_t byte2 = 0x81);

struct ControlSetup {
    std::uint8_t requestType = 0;
    std::uint8_t request = 0;
    std::uint16_t value = 0;
    std::uint16_t index = 0;
    std::uint16_t length = 0;
};

// What the protocol needs from USB. Return values: bytes transferred, or a negative number on error/timeout.
class Transport {
public:
    virtual ~Transport() = default;
    virtual int control(const ControlSetup& setup, std::uint8_t* data, unsigned timeoutMs) = 0;
    virtual bool setAltSetting(int interfaceNumber, int altSetting) = 0;
    virtual int bulkRead(std::uint8_t endpoint, std::uint8_t* buffer, int length, unsigned timeoutMs) = 0;
};

// Thread use: one thread may call readFrame while another sends commands (the transport must allow that, as
// libusb does); start/stop are not concurrent with readFrame.
class Device {
public:
    using Sleep = std::function<void(unsigned ms)>;
    explicit Device(Transport& transport, Sleep sleep = {});

    // Vendor command: OUT 0x41/0x20 with the payload, IN 0xC1/0x22 1-byte ready poll (3 s: slow while the shutter
    // moves), then for a non-zero length IN 0xC1/0x21 of exactly that length and a trailing 1-byte poll. A
    // zero-length command gets no trailing poll (it stops the camera from carrying the command out).
    bool sendCommand(std::uint8_t opcodeHi, std::uint8_t opcodeLo, std::uint8_t paramId, std::uint32_t expectedResponseLen,
                     std::uint8_t* responseOut = nullptr, std::uint8_t byte2 = 0x81);

    // Interface 1 to alt setting 1, the device-level unlock (0x40/0xEE, wIndex 1), then start-stream (0x01 0x2f,
    // 1-byte response) with up to 20 tries 500 ms apart: a cold camera answers only after a few seconds.
    bool startStream();
    bool stopStream();  // interface 1 back to alt setting 0
    bool triggerShutterCalibration();  // 0x01 0x36, byte2 0x43, no response
    bool setTemperatureRange(bool highRange);  // 0x01 0x2f, byte2 0x41, param 0 = 100-600 C, 1 = -20-150 C

    // One 197632-byte frame; the two 12-byte packets before each frame are skipped (up to 12 reads).
    bool readFrame(std::vector<std::uint8_t>& frame);

    bool streaming() const { return streaming_; }
    std::string lastError() const;

private:
    void fail(std::string text);

    Transport& transport_;
    Sleep sleep_;
    std::atomic<bool> streaming_{false};
    mutable std::mutex errorMutex_;  // readFrame runs on the capture thread, commands on the caller's
    std::string lastError_;
};

// The legacy getFrame buffer for pool 5: the frame followed by its last 6 pixels repeated (12 bytes), because pool 5's
// FrameWidthPixelOffset of 6 makes the conversion read 6 pixels past the end (p3_winusb_camera.cpp). Consumers that
// feed the legacy conversion apply this; the backend itself delivers the camera's bytes untouched (ADR-011).
void appendPool5Padding(std::vector<std::uint8_t>& frame);

}  // namespace ircam::cam::p3
