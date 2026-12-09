// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/camera_profile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <span>
#include <stdexcept>

#include <json.hpp>

namespace ircam {

namespace detail {
std::span<const std::string_view> builtinCameraProfileTexts();  // generated from core/cameras/*.json
}

namespace {

using nlohmann::json;

struct Fail : std::runtime_error {
    using std::runtime_error::runtime_error;
};

void onlyKeys(const json& o, const char* where, std::initializer_list<const char*> keys) {
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (std::find_if(keys.begin(), keys.end(), [&](const char* k) { return it.key() == k; }) == keys.end())
            throw Fail(std::string(where) + ": unknown key \"" + it.key() + "\"");
    }
}

const json& member(const json& o, const char* where, const char* key) {
    const auto it = o.find(key);
    if (it == o.end()) throw Fail(std::string(where) + ": missing \"" + key + "\"");
    return *it;
}

const json& object(const json& o, const char* where, const char* key) {
    const json& v = member(o, where, key);
    if (!v.is_object()) throw Fail(std::string(where) + "." + key + ": expected an object");
    return v;
}

std::uint32_t uinteger(const json& o, const char* where, const char* key, std::uint32_t max) {
    const json& v = member(o, where, key);
    if (!v.is_number_integer() || v.get<std::int64_t>() < 0 || v.get<std::int64_t>() > max)
        throw Fail(std::string(where) + "." + key + ": expected an integer 0.." + std::to_string(max));
    return static_cast<std::uint32_t>(v.get<std::int64_t>());
}

double number(const json& o, const char* where, const char* key) {
    const json& v = member(o, where, key);
    if (!v.is_number() || !std::isfinite(v.get<double>())) throw Fail(std::string(where) + "." + key + ": expected a number");
    return v.get<double>();
}

std::optional<double> optionalNumber(const json& o, const char* where, const char* key) {
    if (member(o, where, key).is_null()) return std::nullopt;
    return number(o, where, key);
}

bool boolean(const json& o, const char* where, const char* key) {
    const json& v = member(o, where, key);
    if (!v.is_boolean()) throw Fail(std::string(where) + "." + key + ": expected true or false");
    return v.get<bool>();
}

std::string text(const json& o, const char* where, const char* key) {
    const json& v = member(o, where, key);
    if (!v.is_string()) throw Fail(std::string(where) + "." + key + ": expected a string");
    return v.get<std::string>();
}

// Commands are written as "0x8020" so they read like the author's macros.
std::uint16_t command(const json& o, const char* where, const char* key) {
    const std::string s = text(o, where, key);
    const bool ok = s.size() >= 3 && s.size() <= 6 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') &&
                    std::all_of(s.begin() + 2, s.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
    if (!ok) throw Fail(std::string(where) + "." + key + ": expected a hex command like \"0x8000\"");
    return static_cast<std::uint16_t>(std::stoul(s.substr(2), nullptr, 16));
}

ControlPath controlPath(const json& o, const char* where) {
    const std::string s = text(o, where, "control");
    if (s == "none") return ControlPath::None;
    if (s == "uvc-zoom") return ControlPath::UvcZoom;
    if (s == "vendor-usb") return ControlPath::VendorUsb;
    throw Fail(std::string(where) + ".control: expected \"none\", \"uvc-zoom\" or \"vendor-usb\"");
}

CameraProfile parse(const json& j) {
    if (!j.is_object()) throw Fail("profile: expected an object");
    onlyKeys(j, "profile", {"schema", "camera", "name", "pool", "fps", "transport", "stream", "pixelOffset", "range", "nuc",
                            "config", "firmware"});
    if (uinteger(j, "profile", "schema", 1000) != 1) throw Fail("profile.schema: only schema 1 is known");

    CameraProfile p;
    p.camera = static_cast<int>(uinteger(j, "profile", "camera", 1000));
    p.name = text(j, "profile", "name");
    p.pool = static_cast<int>(uinteger(j, "profile", "pool", 6));
    if (p.pool < 1) throw Fail("profile.pool: expected 1..6");
    p.fps = number(j, "profile", "fps");
    if (p.fps <= 0.0) throw Fail("profile.fps: expected a positive number");

    const std::string transport = text(j, "profile", "transport");
    if (transport == "uvc") p.transport = CameraProfile::Transport::Uvc;
    else if (transport == "vendor-usb") p.transport = CameraProfile::Transport::VendorUsb;
    else throw Fail("profile.transport: expected \"uvc\" or \"vendor-usb\"");

    const json& stream = member(j, "profile", "stream");
    if (!stream.is_null()) {
        if (!stream.is_object()) throw Fail("profile.stream: expected an object or null");
        onlyKeys(stream, "stream", {"width", "height", "pixelFormat", "rawBytes"});
        CameraProfile::Stream s;
        s.width = uinteger(stream, "stream", "width", 65535);
        s.height = uinteger(stream, "stream", "height", 65535);
        if (s.width == 0 || s.height == 0) throw Fail("stream: width and height must be positive");
        s.pixelFormat = text(stream, "stream", "pixelFormat");
        if (s.pixelFormat.size() != 4) throw Fail("stream.pixelFormat: expected a four-character code");
        if (stream.contains("rawBytes")) s.rawBytes = uinteger(stream, "stream", "rawBytes", 1u << 28);
        p.stream = s;
    }

    const json& offset = object(j, "profile", "pixelOffset");
    onlyKeys(offset, "pixelOffset", {"x", "y"});
    p.pixelOffsetX = uinteger(offset, "pixelOffset", "x", 65535);
    p.pixelOffsetY = uinteger(offset, "pixelOffset", "y", 65535);
    if (p.stream && (p.pixelOffsetX >= p.stream->width || p.pixelOffsetY >= p.stream->height))
        throw Fail("pixelOffset: outside the stream");

    const json& range = object(j, "profile", "range");
    p.supportsHighRange = boolean(range, "range", "high");
    p.rangeControl = controlPath(range, "range");
    if (p.rangeControl == ControlPath::UvcZoom) {
        onlyKeys(range, "range", {"high", "control", "lowCommand", "highCommand"});
        p.rangeLowCommand = command(range, "range", "lowCommand");
        p.rangeHighCommand = command(range, "range", "highCommand");
    } else {
        onlyKeys(range, "range", {"high", "control"});
    }

    const json& nuc = object(j, "profile", "nuc");
    p.nucControl = controlPath(nuc, "nuc");
    if (p.nucControl == ControlPath::UvcZoom) {
        onlyKeys(nuc, "nuc", {"control", "command"});
        p.nucCommand = command(nuc, "nuc", "command");
    } else {
        onlyKeys(nuc, "nuc", {"control"});
    }

    const json& config = object(j, "profile", "config");
    onlyKeys(config, "config", {"control"});
    p.configControl = controlPath(config, "config");

    const bool vendor = p.transport == CameraProfile::Transport::VendorUsb;
    for (ControlPath c : {p.rangeControl, p.nucControl, p.configControl}) {
        if (c == ControlPath::UvcZoom && vendor) throw Fail("profile: a vendor-usb camera has no UVC zoom control");
        if (c == ControlPath::VendorUsb && !vendor) throw Fail("profile: vendor-usb control on a uvc camera");
    }

    const json& firmware = object(j, "profile", "firmware");
    onlyKeys(firmware, "firmware", {"emissivity", "reflectedC"});
    p.firmwareEmissivity = optionalNumber(firmware, "firmware", "emissivity");
    p.firmwareReflectedC = optionalNumber(firmware, "firmware", "reflectedC");
    if (p.firmwareEmissivity && (*p.firmwareEmissivity <= 0.0 || *p.firmwareEmissivity > 1.0))
        throw Fail("firmware.emissivity: expected 0 < e <= 1");
    return p;
}

std::vector<CameraProfile> loadBuiltins() {
    std::vector<CameraProfile> out;
    for (std::string_view text : detail::builtinCameraProfileTexts()) {
        std::string error;
        auto p = parseCameraProfile(text, &error);
        if (!p) throw std::logic_error("built-in camera profile: " + error);  // a test parses them all first
        out.push_back(std::move(*p));
    }
    std::sort(out.begin(), out.end(), [](const CameraProfile& a, const CameraProfile& b) { return a.camera < b.camera; });
    return out;
}

}  // namespace

std::optional<CameraProfile> parseCameraProfile(std::string_view text, std::string* error) {
    const json j = json::parse(text.begin(), text.end(), nullptr, /*allow_exceptions=*/false);
    if (j.is_discarded()) {
        if (error) *error = "not valid JSON";
        return std::nullopt;
    }
    try {
        return parse(j);
    } catch (const Fail& e) {
        if (error) *error = e.what();
    } catch (const json::exception& e) {
        if (error) *error = e.what();
    }
    return std::nullopt;
}

const std::vector<CameraProfile>& cameraProfiles() {
    static const std::vector<CameraProfile> profiles = loadBuiltins();
    return profiles;
}

const CameraProfile* cameraProfile(int cameraIndex) {
    const auto& all = cameraProfiles();
    const auto it = std::find_if(all.begin(), all.end(), [&](const CameraProfile& p) { return p.camera == cameraIndex; });
    return it == all.end() ? nullptr : &*it;
}

std::vector<int> identifyCamera(UsbId usb, std::string_view deviceName) {
    if (auto byId = camerasForUsbId(usb); !byId.empty()) return byId;
    std::vector<int> byName;
    if (deviceName.empty()) return byName;
    for (int i = 0; i < cameraCount(); i++) {
        const auto m = camera(i);
        if (!m || m->isAnalysisMode()) continue;
        if (std::any_of(m->deviceNames.begin(), m->deviceNames.end(), [&](const std::string& n) { return n == deviceName; }))
            byName.push_back(i);
    }
    return byName;
}

}  // namespace ircam
