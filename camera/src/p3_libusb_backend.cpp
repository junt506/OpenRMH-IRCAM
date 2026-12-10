// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/camera/p3_libusb_backend.h"

#include <chrono>
#include <cstdio>

#include <libusb.h>

namespace ircam::cam {
namespace {

std::string usbId(libusb_device* dev) {
    std::uint8_t ports[8];
    const int n = libusb_get_port_numbers(dev, ports, 8);
    std::string id = "usb:" + std::to_string(libusb_get_bus_number(dev)) + "-";
    for (int i = 0; i < n; i++) id += (i ? "." : "") + std::to_string(ports[i]);
    return id;
}

void setError(std::string* error, std::string text) {
    if (error) *error = std::move(text);
}

}  // namespace

class P3LibusbBackend::Transport final : public p3::Transport {
public:
    explicit Transport(libusb_device_handle* h) : handle_(h) {}
    int control(const p3::ControlSetup& s, std::uint8_t* data, unsigned timeoutMs) override {
        return libusb_control_transfer(handle_, s.requestType, s.request, s.value, s.index, data, s.length, timeoutMs);
    }
    bool setAltSetting(int interfaceNumber, int altSetting) override {
        return libusb_set_interface_alt_setting(handle_, interfaceNumber, altSetting) == 0;
    }
    int bulkRead(std::uint8_t endpoint, std::uint8_t* buffer, int length, unsigned timeoutMs) override {
        int got = 0;
        const int r = libusb_bulk_transfer(handle_, endpoint, buffer, length, &got, timeoutMs);
        // A timeout with data is a short packet the protocol may want (the 12-byte packets); with none it is an error.
        if (r == 0 || (r == LIBUSB_ERROR_TIMEOUT && got > 0)) return got;
        return r < 0 ? r : -1;
    }

private:
    libusb_device_handle* handle_;
};

P3LibusbBackend::P3LibusbBackend() {
    if (libusb_init(&context_) != 0) context_ = nullptr;
}

P3LibusbBackend::~P3LibusbBackend() {
    close();
    if (context_) libusb_exit(context_);
}

std::vector<DeviceInfo> P3LibusbBackend::enumerate() {
    std::vector<DeviceInfo> out;
    if (!context_) return out;
    libusb_device** list = nullptr;
    const ssize_t n = libusb_get_device_list(context_, &list);
    for (ssize_t i = 0; i < n; i++) {
        libusb_device_descriptor desc{};
        if (libusb_get_device_descriptor(list[i], &desc) != 0) continue;
        if (desc.idVendor != p3::kUsbId.vid || desc.idProduct != p3::kUsbId.pid) continue;
        DeviceInfo d;
        d.backend = "p3-libusb";
        d.id = usbId(list[i]);
        d.usb = p3::kUsbId;
        d.models = camerasForUsbId(d.usb);
        d.name = "Thermal Master P3";
        out.push_back(std::move(d));
    }
    if (list) libusb_free_device_list(list, 1);
    return out;
}

bool P3LibusbBackend::open(const DeviceInfo& device, std::string* error) {
    close();
    if (!context_) {
        setError(error, "libusb could not be initialised");
        return false;
    }
    libusb_device** list = nullptr;
    const ssize_t n = libusb_get_device_list(context_, &list);
    int rc = LIBUSB_ERROR_NO_DEVICE;
    for (ssize_t i = 0; i < n && !handle_; i++) {
        libusb_device_descriptor desc{};
        if (libusb_get_device_descriptor(list[i], &desc) != 0 || desc.idVendor != p3::kUsbId.vid || desc.idProduct != p3::kUsbId.pid)
            continue;
        if (!device.id.empty() && usbId(list[i]) != device.id) continue;
        rc = libusb_open(list[i], &handle_);
    }
    if (list) libusb_free_device_list(list, 1);
    if (!handle_) {
        setError(error, std::string("libusb_open: ") + libusb_error_name(rc) +
                            (rc == LIBUSB_ERROR_ACCESS ? " (install packaging/linux/70-openrmh-ircam.rules)" : ""));
        return false;
    }
    libusb_set_auto_detach_kernel_driver(handle_, 1);
    for (int iface : {p3::kControlInterface, p3::kStreamInterface}) {
        if (const int r = libusb_claim_interface(handle_, iface); r != 0) {
            setError(error, "libusb_claim_interface(" + std::to_string(iface) + "): " + libusb_error_name(r));
            close();
            return false;
        }
    }
    transport_ = std::make_unique<Transport>(handle_);
    device_ = std::make_unique<p3::Device>(*transport_);
    return true;
}

void P3LibusbBackend::close() {
    stop();
    device_.reset();
    transport_.reset();
    if (handle_) {
        libusb_release_interface(handle_, p3::kStreamInterface);
        libusb_release_interface(handle_, p3::kControlInterface);
        libusb_close(handle_);
        handle_ = nullptr;
    }
}

FrameFormat P3LibusbBackend::format() const {
    return handle_ ? FrameFormat{p3::kFrameWidth, p3::kFrameHeight, kFourccYUYV, 25.0} : FrameFormat{};
}

bool P3LibusbBackend::start(FrameCallback onFrame, std::string* error) {
    if (!device_) {
        setError(error, "not open");
        return false;
    }
    if (running_) return true;
    {
        std::lock_guard lock(controlMutex_);
        if (!device_->startStream()) {
            setError(error, device_->lastError());
            return false;
        }
    }
    running_ = true;
    thread_ = std::thread([this, onFrame = std::move(onFrame)] {
        std::uint64_t sequence = 0;
        unsigned failures = 0;
        std::vector<std::uint8_t> data;
        while (running_) {
            if (!device_->readFrame(data)) {
                if (++failures >= 10) break;  // the camera is gone or stuck; stop() still cleans up
                continue;
            }
            failures = 0;
            Frame f;
            f.data = data;
            f.format = {p3::kFrameWidth, p3::kFrameHeight, kFourccYUYV, 25.0};
            f.sequence = sequence++;
            f.timestampNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                std::chrono::steady_clock::now().time_since_epoch()).count();
            f.lost = 0;  // the bulk stream carries no frame counter
            onFrame(f);
        }
    });
    return true;
}

void P3LibusbBackend::stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();  // a bulk read times out within 500 ms
    if (device_) {
        std::lock_guard lock(controlMutex_);
        device_->stopStream();
    }
}

ControlResult P3LibusbBackend::calibrate() {
    if (!device_) return ControlResult::NotSupported;
    std::lock_guard lock(controlMutex_);
    return device_->triggerShutterCalibration() ? ControlResult::Ok : ControlResult::Failed;
}

ControlResult P3LibusbBackend::setRange(bool high) {
    if (!device_) return ControlResult::NotSupported;
    std::lock_guard lock(controlMutex_);
    return device_->setTemperatureRange(high) ? ControlResult::Ok : ControlResult::Failed;
}

}  // namespace ircam::cam
