// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/camera/directshow_backend.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <mutex>

#include <uvc_camera.h>  // src/ (legacy DirectShow layer); brings in ICreateDevEnum and the DirectShow CLSIDs

#include "ircam/camera_profile.h"

namespace {
// Signalled by the legacy grabber callback on every sample (see directshow_shim/rmh_frame_callback.h).
std::mutex g_sampleMutex;
std::condition_variable g_sample;
std::uint64_t g_samples = 0;
}  // namespace

// The legacy app counts frames here (RMH_Application_ThermalViewer.cpp); the backend wakes its capture thread.
void RMH_ThermalViewer_FrameCrabberCallback() {
    {
        std::lock_guard lock(g_sampleMutex);
        g_samples++;
    }
    g_sample.notify_all();
}

namespace ircam::cam {
namespace {

std::uint16_t hexAfter(const std::string& lower, const std::string& key) {
    const auto at = lower.find(key);
    if (at == std::string::npos || at + key.size() + 4 > lower.size()) return 0;
    const std::string hex = lower.substr(at + key.size(), 4);
    if (!std::all_of(hex.begin(), hex.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; })) return 0;
    return static_cast<std::uint16_t>(std::stoul(hex, nullptr, 16));
}

// ICreateDevEnum::CreateClassEnumerator returns S_FALSE and no enumerator when there is no video device at all; the
// legacy DirectShowCameraUtils::iPropertyDecorator treats S_FALSE as success and dereferences the null enumerator
// (defect D26). Ask first, and never call the legacy enumeration on an empty category.
bool anyVideoInputDevice() {
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool any = false;
    ICreateDevEnum* devEnum = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devEnum)))) {
        IEnumMoniker* monikers = nullptr;
        const HRESULT hr = devEnum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &monikers, 0);
        any = hr == S_OK && monikers != nullptr;
        if (monikers) monikers->Release();
        devEnum->Release();
    }
    if (SUCCEEDED(co)) CoUninitialize();  // not after RPC_E_CHANGED_MODE: the thread's COM belongs to someone else
    return any;
}

void setError(std::string* error, std::string text) {
    if (error) *error = std::move(text);
}

std::uint32_t fourccOf(GUID subtype) {
    if (subtype == MEDIASUBTYPE_YUY2) return kFourccYUYV;
    return static_cast<std::uint32_t>(subtype.Data1);  // FOURCC-based media subtypes carry the code in Data1
}

}  // namespace

UsbId usbIdFromDevicePath(const std::string& devicePath) {
    std::string lower = devicePath;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return {hexAfter(lower, "vid_"), hexAfter(lower, "pid_")};
}

DirectShowBackend::DirectShowBackend() : DirectShowBackend(Options{}) {}
DirectShowBackend::DirectShowBackend(Options options) : options_(options) {}
DirectShowBackend::~DirectShowBackend() { close(); }

bool DirectShowBackend::isOpen() const { return camera_ && camera_->isOpened(); }

std::vector<DeviceInfo> DirectShowBackend::enumerate() {
    std::vector<DeviceInfo> out;
    if (!anyVideoInputDevice()) return out;
    DirectShowCamera::UVCCamera probe;
    for (auto& cam : probe.getCameras()) {
        DeviceInfo d;
        d.backend = "directshow";
        d.id = cam.getDevicePath();
        d.name = cam.getFriendlyName();
        d.usb = usbIdFromDevicePath(d.id);
        d.models = identifyCamera(d.usb, d.name);  // VID:PID first, then the legacy exact friendly-name match
        if (d.models.empty() && !options_.allDevices) continue;
        out.push_back(std::move(d));
    }
    return out;
}

bool DirectShowBackend::open(const DeviceInfo& device, std::string* error) {
    close();
    if (device.models.empty()) {
        setError(error, "not a supported camera: " + device.name);
        return false;
    }
    const auto model = camera(device.models.front());
    if (!model || model->isAnalysisMode() || model->pool == 5) {  // the P3 is not a DirectShow camera
        setError(error, "camera " + std::to_string(device.models.front()) + " is not a DirectShow camera");
        return false;
    }
    if (!anyVideoInputDevice()) {
        setError(error, "Error: No Available Thermal Camera Devices Detected!");  // the legacy message for this case
        return false;
    }
    camera_ = std::make_unique<DirectShowCamera::UVCCamera>();
    auto list = camera_->getCameras();
    const auto it = std::find_if(list.begin(), list.end(), [&](DirectShowCamera::CameraDevice& c) { return c.getDevicePath() == device.id; });
    if (it == list.end()) {
        setError(error, "camera not found: " + device.name);
        camera_.reset();
        return false;
    }
    pool_ = model->pool;
    const ircam::CameraProfile* profile = cameraProfile(device.models.front());
    bool ok = false;
    // RMH_IRThermalCamera_OpenIRCameraDevice, pool by pool.
    switch (pool_) {
        case 1:
            ok = camera_->open(*it);
            if (ok) camera_->setZoom(0x8004);  // deliver raw data
            break;
        case 3:
            ok = camera_->open(*it);
            if (ok) camera_->setZoom(0x8005);  // deliver raw data
            break;
        case 2:
        case 4:
            ok = profile && profile->stream &&
                 camera_->open(*it, static_cast<int>(profile->stream->width), static_cast<int>(profile->stream->height));
            break;
        case 6:
            ok = camera_->open(*it);
            if (ok) {
                auto formats = camera_->getSupportDirectShowVideoFormats();
                for (auto& f : formats)
                    if (f.getVideoType() == MEDIASUBTYPE_H264) {
                        camera_->setDirectShowVideoFormat(&f);
                        break;
                    }
                camera_->startCapture();
                camera_->forceExpectedFrameBufferSize(profile && profile->stream ? static_cast<int>(profile->stream->rawBytes) : 98314);
            }
            break;
        default:
            break;
    }
    if (!ok) {
        setError(error, camera_->getLastError().empty() ? "DirectShow open failed" : camera_->getLastError());
        camera_.reset();
        return false;
    }
    cameraIndex_ = device.models.front();
    if (pool_ == 6 && profile && profile->stream) {
        // The format's declared size (640x480) is not the raw layout (RMH_IRThermalCamera_ConnectToThermalCamera).
        format_ = {profile->stream->width, profile->stream->height, fourcc('H', '2', '6', '4'), camera_->getFPS()};
    } else {
        format_ = {static_cast<std::uint32_t>(camera_->getWidth()), static_cast<std::uint32_t>(camera_->getHeight()),
                   fourccOf(camera_->getDirectShowVideoFormat().getVideoType()), camera_->getFPS()};
    }
    return true;
}

void DirectShowBackend::close() {
    stop();
    if (camera_) {
        camera_->stopCapture();
        camera_->close();
        camera_.reset();
    }
    pool_ = 0;
    cameraIndex_ = -1;
    format_ = {};
}

bool DirectShowBackend::start(FrameCallback onFrame, std::string* error) {
    if (!isOpen()) {
        setError(error, "not open");
        return false;
    }
    if (running_) return true;
    camera_->startCapture();
    if (pool_ == 6) {
        // startCapture resets the grabber's expected size; force it again (RMH_IRThermalCamera_StartVideoCapture).
        const ircam::CameraProfile* profile = cameraProfile(cameraIndex_);
        camera_->forceExpectedFrameBufferSize(profile && profile->stream ? static_cast<int>(profile->stream->rawBytes) : 98314);
    }
    running_ = true;
    thread_ = std::thread([this, onFrame = std::move(onFrame)] {
        const int maxBytes = std::max(camera_->getFrameSize(), 1) + 64;
        std::vector<std::uint8_t> buffer(static_cast<std::size_t>(maxBytes));
        std::uint64_t sequence = 0;
        std::uint64_t seen = 0;
        while (running_) {
            {
                std::unique_lock lock(g_sampleMutex);  // wake on the next sample, or every 50 ms to check running_
                g_sample.wait_for(lock, std::chrono::milliseconds(50), [&] { return g_samples != seen || !running_; });
                seen = g_samples;
            }
            int bytes = 0;
            if (!camera_->getFrame(buffer.data(), &bytes, true, maxBytes) || bytes <= 0) continue;
            Frame f;
            f.data.assign(buffer.begin(), buffer.begin() + std::min(bytes, maxBytes));
            f.format = format_;
            f.sequence = sequence++;
            f.timestampNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                std::chrono::steady_clock::now().time_since_epoch()).count();
            f.lost = 0;  // DirectShow's sample grabber gives no frame counter
            onFrame(f);
        }
    });
    return true;
}

void DirectShowBackend::stop() {
    running_ = false;
    g_sample.notify_all();
    if (thread_.joinable()) thread_.join();
}

ControlResult DirectShowBackend::calibrate() {
    if (!isOpen()) return ControlResult::NotSupported;
    const ircam::CameraProfile* profile = cameraProfile(cameraIndex_);
    if (!profile || profile->nucControl != ircam::ControlPath::UvcZoom) return ControlResult::NotSupported;
    std::lock_guard lock(controlMutex_);
    return camera_->setZoom(profile->nucCommand) ? ControlResult::Ok : ControlResult::Failed;
}

ControlResult DirectShowBackend::setRange(bool high) {
    if (!isOpen()) return ControlResult::NotSupported;
    const ircam::CameraProfile* profile = cameraProfile(cameraIndex_);
    if (!profile || profile->rangeControl != ircam::ControlPath::UvcZoom) return ControlResult::NotSupported;
    std::lock_guard lock(controlMutex_);
    return camera_->setZoom(high ? profile->rangeHighCommand : profile->rangeLowCommand) ? ControlResult::Ok : ControlResult::Failed;
}

}  // namespace ircam::cam
