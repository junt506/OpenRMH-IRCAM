// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/camera/v4l2_backend.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <map>

#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "ircam/camera_profile.h"

namespace ircam::cam {

namespace fs = std::filesystem;

namespace {

void setError(std::string* error, const std::string& text) {
    if (error) *error = text;
}

std::string errnoText(const char* what) { return std::string(what) + ": " + std::strerror(errno); }

int xioctl(int fd, unsigned long request, void* arg) {
    int r;
    do r = ioctl(fd, request, arg);
    while (r == -1 && errno == EINTR);
    return r;
}

std::string readLine(const fs::path& p) {
    std::ifstream in(p);
    std::string s;
    std::getline(in, s);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

std::optional<std::uint16_t> readHex16(const fs::path& p) {
    const std::string s = readLine(p);
    if (s.empty() || s.size() > 4) return std::nullopt;
    std::uint32_t v = 0;
    for (char c : s) {
        v <<= 4;
        if (c >= '0' && c <= '9') v |= std::uint32_t(c - '0');
        else if (c >= 'a' && c <= 'f') v |= std::uint32_t(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= std::uint32_t(c - 'A' + 10);
        else return std::nullopt;
    }
    return static_cast<std::uint16_t>(v);
}

// The USB device directory above a video4linux node: the first ancestor with idVendor and idProduct.
std::optional<fs::path> usbDeviceOf(const fs::path& node) {
    fs::path p = node;
    for (int i = 0; i < 8 && p.has_parent_path() && p != p.parent_path(); i++) {
        p = p.parent_path();
        std::error_code ec;
        if (fs::exists(p / "idVendor", ec) && fs::exists(p / "idProduct", ec)) return p;
    }
    return std::nullopt;
}

std::int64_t timevalNs(const timeval& tv) { return std::int64_t(tv.tv_sec) * 1000000000 + std::int64_t(tv.tv_usec) * 1000; }

}  // namespace

std::vector<DeviceInfo> enumerateV4l2(const fs::path& sysRoot, const fs::path& devRoot, bool allDevices) {
    std::map<std::string, DeviceInfo> found;  // sorted by node name
    std::error_code ec;
    const fs::path classDir = sysRoot / "class" / "video4linux";
    for (const auto& entry : fs::directory_iterator(classDir, ec)) {
        const std::string node = entry.path().filename().string();
        if (node.rfind("video", 0) != 0) continue;
        const fs::path real = fs::canonical(entry.path(), ec);
        if (ec) continue;
        // Index 0 is the capture node; UVC adds a metadata node (index 1) for the same camera.
        const std::string index = readLine(real / "index");
        if (!index.empty() && index != "0") continue;
        const auto usb = usbDeviceOf(real);
        if (!usb) continue;
        const auto vid = readHex16(*usb / "idVendor"), pid = readHex16(*usb / "idProduct");
        if (!vid || !pid) continue;
        DeviceInfo d;
        d.backend = "v4l2";
        d.id = real.string();
        d.node = (devRoot / node).string();
        d.usb = {*vid, *pid};
        std::string product = readLine(*usb / "product");
        d.models = ircam::identifyCamera(d.usb, product);  // VID:PID first, then the USB product name
        if (d.models.empty() && !allDevices) continue;
        d.name = !product.empty() ? product : readLine(real / "name");
        if (!d.models.empty()) {
            if (const auto model = camera(d.models.front())) d.name = std::string(model->name) + " (" + d.name + ")";
        }
        found.emplace(node, std::move(d));
    }
    std::vector<DeviceInfo> out;
    for (auto& [node, d] : found) out.push_back(std::move(d));
    return out;
}

std::optional<FrameFormat> preferredFormat(const DeviceInfo& device) {
    // The camera profile (core/cameras/*.json, ADR-012) says what to ask for; pools 1/3 have no fixed stream and
    // keep the node's current format, and the P3 (pool 5) is not a V4L2 camera.
    if (device.models.empty()) return std::nullopt;
    const ircam::CameraProfile* profile = ircam::cameraProfile(device.models.front());
    if (!profile || !profile->stream || profile->transport != ircam::CameraProfile::Transport::Uvc) return std::nullopt;
    const auto& s = profile->stream->pixelFormat;
    return FrameFormat{profile->stream->width, profile->stream->height, fourcc(s[0], s[1], s[2], s[3]), profile->fps};
}

V4l2Backend::~V4l2Backend() {
    setHotplugCallback({});
    close();
}

void V4l2Backend::emitHotplug(const HotplugEvent& event) {
    HotplugCallback cb;
    {
        std::lock_guard lock(hotplugMutex_);
        cb = hotplug_;
    }
    if (cb) cb(event);
}

void V4l2Backend::setHotplugCallback(HotplugCallback callback) {
    monitor_.stop();
    {
        std::lock_guard lock(hotplugMutex_);
        hotplug_ = std::move(callback);
        if (!hotplug_) return;
        known_ = enumerate();
    }
    std::string error;
    (void)monitor_.start([this](const Uevent& e) {
        if (e.subsystem != "video4linux" || (e.action != "add" && e.action != "remove")) return;
        std::vector<HotplugEvent> events;
        {
            std::lock_guard lock(hotplugMutex_);
            auto now = enumerate();
            events = diffDevices(known_, now);
            known_ = std::move(now);
        }
        for (const HotplugEvent& ev : events) emitHotplug(ev);
    }, &error);
}

bool V4l2Backend::open(const DeviceInfo& device, std::string* error) {
    close();
    fd_ = ::open(device.node.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) {
        setError(error, errnoText(("open " + device.node).c_str()));
        return false;
    }
    v4l2_capability cap{};
    if (xioctl(fd_, VIDIOC_QUERYCAP, &cap) < 0) {
        setError(error, errnoText("VIDIOC_QUERYCAP"));
        close();
        return false;
    }
    const std::uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
    if (!(caps & V4L2_CAP_VIDEO_CAPTURE) || !(caps & V4L2_CAP_STREAMING)) {
        setError(error, device.node + " is not a streaming capture node");
        close();
        return false;
    }

    v4l2_format fmt{};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (const auto want = preferredFormat(device)) {
        if (want->pixelFormat != kFourccYUYV) {
            // THOR001 (pool 6): raw sensor data behind an H264 label, interleaved with a real H.264 preview. The
            // DirectShow path picks the raw samples by size; doing that on V4L2 needs the camera to test against.
            setError(error, device.node + ": this camera's " + fourccText(want->pixelFormat) +
                                "-labelled raw stream is not supported by the V4L2 backend yet");
            close();
            return false;
        }
        fmt.fmt.pix.width = want->width;
        fmt.fmt.pix.height = want->height;
        fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        fmt.fmt.pix.field = V4L2_FIELD_NONE;
        if (xioctl(fd_, VIDIOC_S_FMT, &fmt) < 0) {
            setError(error, errnoText("VIDIOC_S_FMT"));
            close();
            return false;
        }
        if (fmt.fmt.pix.width != want->width || fmt.fmt.pix.height != want->height ||
            fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV) {
            setError(error, device.node + " refused YUYV " + std::to_string(want->width) + "x" + std::to_string(want->height));
            close();
            return false;
        }
        v4l2_streamparm parm{};
        parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        parm.parm.capture.timeperframe = {1, static_cast<std::uint32_t>(want->fps + 0.5)};
        (void)xioctl(fd_, VIDIOC_S_PARM, &parm);  // a camera with one fixed rate may refuse; G_PARM reports it
    } else if (xioctl(fd_, VIDIOC_G_FMT, &fmt) < 0) {
        setError(error, errnoText("VIDIOC_G_FMT"));
        close();
        return false;
    }
    if (fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV) {
        setError(error, device.node + " does not deliver YUYV (the radiometric data would be lost in a conversion)");
        close();
        return false;
    }
    if (fmt.fmt.pix.bytesperline != 0 && fmt.fmt.pix.bytesperline != fmt.fmt.pix.width * 2) {
        setError(error, device.node + " pads its lines (bytesperline " + std::to_string(fmt.fmt.pix.bytesperline) + ")");
        close();
        return false;
    }
    double fps = 0.0;
    v4l2_streamparm parm{};
    parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(fd_, VIDIOC_G_PARM, &parm) == 0 && parm.parm.capture.timeperframe.numerator > 0)
        fps = double(parm.parm.capture.timeperframe.denominator) / parm.parm.capture.timeperframe.numerator;
    format_ = {fmt.fmt.pix.width, fmt.fmt.pix.height, kFourccYUYV, fps};
    device_ = device;

    wakeFd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (wakeFd_ < 0) {
        setError(error, errnoText("eventfd"));
        close();
        return false;
    }
    return true;
}

void V4l2Backend::close() {
    stop();
    releaseBuffers();
    if (wakeFd_ >= 0) ::close(wakeFd_);
    if (fd_ >= 0) ::close(fd_);
    wakeFd_ = fd_ = -1;
    format_ = {};
}

bool V4l2Backend::setupBuffers(std::string* error) {
    v4l2_requestbuffers req{};
    req.count = std::clamp(options_.buffers, 2u, 16u);
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(fd_, VIDIOC_REQBUFS, &req) < 0 || req.count < 2) {
        setError(error, errnoText("VIDIOC_REQBUFS"));
        return false;
    }
    buffers_.assign(req.count, {});
    for (std::uint32_t i = 0; i < req.count; i++) {
        v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (xioctl(fd_, VIDIOC_QUERYBUF, &buf) < 0) {
            setError(error, errnoText("VIDIOC_QUERYBUF"));
            return false;
        }
        void* p = mmap(nullptr, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, buf.m.offset);
        if (p == MAP_FAILED) {
            setError(error, errnoText("mmap"));
            return false;
        }
        buffers_[i] = {p, buf.length};
        if (xioctl(fd_, VIDIOC_QBUF, &buf) < 0) {
            setError(error, errnoText("VIDIOC_QBUF"));
            return false;
        }
    }
    return true;
}

void V4l2Backend::releaseBuffers() {
    for (const Buffer& b : buffers_)
        if (b.start) munmap(b.start, b.length);
    buffers_.clear();
    if (fd_ >= 0) {
        v4l2_requestbuffers req{};
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        (void)xioctl(fd_, VIDIOC_REQBUFS, &req);  // count 0 frees the driver's buffers
    }
}

bool V4l2Backend::start(FrameCallback onFrame, std::string* error) {
    if (fd_ < 0) {
        setError(error, "not open");
        return false;
    }
    if (thread_.joinable()) {
        setError(error, "already started");
        return false;
    }
    if (!setupBuffers(error)) {
        releaseBuffers();
        return false;
    }
    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(fd_, VIDIOC_STREAMON, &type) < 0) {
        setError(error, errnoText("VIDIOC_STREAMON"));
        releaseBuffers();
        return false;
    }
    std::uint64_t drain = 0;
    while (read(wakeFd_, &drain, sizeof drain) > 0) {
    }
    streaming_ = true;
    thread_ = std::thread([this, cb = std::move(onFrame)] { run(cb); });
    return true;
}

void V4l2Backend::stop() {
    if (thread_.joinable()) {
        streaming_ = false;
        const std::uint64_t one = 1;
        (void)!write(wakeFd_, &one, sizeof one);
        thread_.join();
    }
    if (fd_ >= 0 && !buffers_.empty()) {
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        (void)xioctl(fd_, VIDIOC_STREAMOFF, &type);
        releaseBuffers();
    }
}

void V4l2Backend::run(FrameCallback onFrame) {
    Frame frame;
    frame.format = format_;
    const std::size_t frameBytes = format_.frameBytes();
    std::optional<std::uint32_t> lastSequence;
    bool failed = false;
    while (streaming_) {
        pollfd fds[2] = {{fd_, POLLIN, 0}, {wakeFd_, POLLIN, 0}};
        const int r = poll(fds, 2, 1000);
        if (r < 0 && errno == EINTR) continue;
        if (r < 0 || (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))) {  // unplugged or failed
            failed = streaming_;
            break;
        }
        if (fds[1].revents & POLLIN) break;
        if (!(fds[0].revents & POLLIN)) continue;  // timeout: keep waiting

        v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd_, VIDIOC_DQBUF, &buf) < 0) {
            if (errno == EAGAIN) continue;
            failed = streaming_;
            break;
        }
        const bool complete = !(buf.flags & V4L2_BUF_FLAG_ERROR) && buf.bytesused >= frameBytes && buf.index < buffers_.size();
        const std::uint32_t lost = lastSequence ? buf.sequence - *lastSequence - 1 : 0;
        if (complete) {
            const auto* p = static_cast<const std::uint8_t*>(buffers_[buf.index].start);
            frame.data.assign(p, p + frameBytes);
            frame.sequence = buf.sequence;
            frame.timestampNs = timevalNs(buf.timestamp);  // CLOCK_MONOTONIC for uvcvideo
            frame.lost = lost;
            lastSequence = buf.sequence;
        }
        (void)xioctl(fd_, VIDIOC_QBUF, &buf);
        if (complete) onFrame(frame);
        // An incomplete frame is not delivered; the next good frame's sequence gap counts it as lost.
    }
    streaming_ = false;
    if (failed) emitHotplug({HotplugEvent::Kind::Removed, device_});
}

std::vector<V4l2FormatOffer> V4l2Backend::listFormats(const std::string& node, std::string* error) {
    std::vector<V4l2FormatOffer> out;
    const int fd = ::open(node.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        setError(error, errnoText(("open " + node).c_str()));
        return out;
    }
    for (std::uint32_t i = 0;; i++) {
        v4l2_fmtdesc desc{};
        desc.index = i;
        desc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_ENUM_FMT, &desc) < 0) break;
        for (std::uint32_t j = 0;; j++) {
            v4l2_frmsizeenum size{};
            size.index = j;
            size.pixel_format = desc.pixelformat;
            if (xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &size) < 0 || size.type != V4L2_FRMSIZE_TYPE_DISCRETE) break;
            V4l2FormatOffer offer;
            offer.pixelFormat = desc.pixelformat;
            offer.description = reinterpret_cast<const char*>(desc.description);
            offer.width = size.discrete.width;
            offer.height = size.discrete.height;
            for (std::uint32_t k = 0;; k++) {
                v4l2_frmivalenum ival{};
                ival.index = k;
                ival.pixel_format = desc.pixelformat;
                ival.width = offer.width;
                ival.height = offer.height;
                if (xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &ival) < 0 || ival.type != V4L2_FRMIVAL_TYPE_DISCRETE) break;
                if (ival.discrete.numerator > 0) offer.fps.push_back(double(ival.discrete.denominator) / ival.discrete.numerator);
            }
            out.push_back(std::move(offer));
        }
    }
    ::close(fd);
    return out;
}

}  // namespace ircam::cam
