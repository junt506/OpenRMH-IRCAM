// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-raw: inspect RAW snapshot files with the ported core.
//
//   ircam-raw summary <SnapShotRAW_*.png> [--range-flag N]
//       Decode as Snapshot Analysis mode does and print a JSON summary in exactly the shape of
//       tests/tools/ircam_raw.py decode_snapshot(), so the two implementations can be diffed.
//   ircam-raw radiometric <emissivity> <reflectedC> <ambientC> <humidity> <distanceM> <raw>...
//       The physical temperature model (ADR-045) for P2 raw values (kelvin x 64): a JSON list of degC, for
//       tests/port/test_radiometry_reference.py.
//
// Exit codes: 0 ok, 1 not a usable RAW snapshot, 2 usage error.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "ircam/radiometry.h"
#include "ircam/sha256.h"
#include "ircam/snapshot.h"

namespace {

std::string num(double v) {
    if (std::isnan(v)) return "NaN";
    if (std::isinf(v)) return v > 0 ? "Infinity" : "-Infinity";
    char b[40];
    std::snprintf(b, sizeof b, "%.17g", v);
    return b;
}

int summary(const std::string& path, unsigned char rangeFlag) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { std::fprintf(stderr, "cannot open %s\n", path.c_str()); return 1; }
    std::vector<std::uint8_t> png((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string error;
    auto image = ircam::decodeRgbPng(png, &error);
    if (!image) { std::fprintf(stderr, "error: %s\n", error.c_str()); return 1; }
    auto s = ircam::openSnapshotAnalysis(*image, &error, rangeFlag);
    if (!s) { std::fprintf(stderr, "error: %s\n", error.c_str()); return 1; }
    auto& cam = *s->camera;
    const unsigned pool = cam.ThermalCameraSupportPool;
    const unsigned w = cam.FrameWidth, imageH = cam.FrameHeight - cam.FrameMetadataSize;
    auto temp = [&](unsigned raw) { return RMH_IRThermalCamera_ReadPixelTemperature(&cam, static_cast<unsigned short>(raw), cam.ThermalCameraSupportPool); };

    std::vector<std::uint8_t> imageBytes;
    imageBytes.reserve(std::size_t(w) * imageH * 2);
    double tmin = 0, tmax = 0, tsum = 0;
    std::size_t finite = 0, nonFinite = 0;
    for (std::size_t i = 0; i < std::size_t(w) * imageH; ++i) {
        const std::uint16_t v = s->thermal[i];
        imageBytes.push_back(std::uint8_t(v & 0xFF));
        imageBytes.push_back(std::uint8_t(v >> 8));
        const double t = temp(v);
        if (!std::isfinite(t)) { ++nonFinite; continue; }
        if (finite == 0 || t < tmin) tmin = t;
        if (finite == 0 || t > tmax) tmax = t;
        tsum += t;
        ++finite;
    }

    std::ostringstream o;
    o << "{\"frame\": {\"width\": " << cam.FrameWidth << ", \"height\": " << cam.FrameHeight << ", \"metadata_rows\": " << cam.FrameMetadataSize
      << ", \"width_offset\": " << cam.FrameWidthPixelOffset << ", \"height_offset\": " << cam.FrameHeightPixelOffset
      << ", \"image_width\": " << w << ", \"image_height\": " << imageH << "}, ";
    o << "\"pool\": " << pool << ", \"range_flag\": " << unsigned(cam.CurrentIRTempRangeFlag) << ", ";
    const auto& md = s->metadata;
    o << "\"settings\": {\"temperature_correction\": " << num(md.RecordingTempCorrectionSetting) << ", \"ambient\": " << num(md.RecordingAmbientTempSetting)
      << ", \"reflected\": " << num(md.RecordingReflectedTempSetting) << ", \"humidity\": " << num(md.RecordingHumiditySetting)
      << ", \"emissivity\": " << num(md.RecordingEmissivitySetting) << ", \"distance\": " << md.RecordingDistanceSetting << "}, ";
    o << "\"sensor\": {\"fpa\": " << num(cam.temp_fpa) << ", \"shutter\": " << num(cam.temp_shutter) << ", \"core\": " << num(cam.temp_core) << "}, ";
    o << "\"calibration\": [" << num(cam.CalValue0) << ", " << num(cam.CalValue1) << ", " << num(cam.CalValue2) << ", " << num(cam.CalValue3) << ", "
      << num(cam.CalValue4) << ", " << num(cam.CalValue5) << "], ";
    o << "\"raw_sha256\": \"" << ircam::sha256Hex(imageBytes) << "\", \"raw_average\": " << num(s->averageRaw) << ", ";
    o << "\"maximum\": {\"x\": " << cam.Tmax_X << ", \"y\": " << cam.Tmax_Y << ", \"raw\": " << cam.Tmax_Tmp_Raw << ", \"temperature\": " << num(temp(cam.Tmax_Tmp_Raw)) << "}, ";
    o << "\"minimum\": {\"x\": " << cam.Tmin_X << ", \"y\": " << cam.Tmin_Y << ", \"raw\": " << cam.Tmin_Tmp_Raw << ", \"temperature\": " << num(temp(cam.Tmin_Tmp_Raw)) << "}, ";
    o << "\"center\": {\"raw\": " << cam.Center_Tmp_Raw << ", \"temperature\": " << num(temp(cam.Center_Tmp_Raw)) << "}, ";
    o << "\"average_temperature\": " << num(temp(static_cast<unsigned>(s->averageRaw))) << ", ";
    o << "\"image_temperature\": {\"min\": " << (finite ? num(tmin) : "null") << ", \"max\": " << (finite ? num(tmax) : "null")
      << ", \"mean\": " << (finite ? num(tsum / double(finite)) : "null") << ", \"non_finite_pixels\": " << nonFinite << "}, ";
    o << "\"grid\": [";
    const int grid = 5;
    for (int gy = 0; gy < grid; ++gy)
        for (int gx = 0; gx < grid; ++gx) {
            // Python round() = round half to even
            const unsigned x = unsigned(std::nearbyint(gx * double(w - 1) / (grid - 1)));
            const unsigned y = unsigned(std::nearbyint(gy * double(imageH - 1) / (grid - 1)));
            const unsigned raw = s->thermal[std::size_t(y) * w + x];
            if (gx || gy) o << ", ";
            o << "{\"x\": " << x << ", \"y\": " << y << ", \"raw\": " << raw << ", \"temperature\": " << num(temp(raw)) << "}";
        }
    o << "]}\n";
    std::fputs(o.str().c_str(), stdout);
    return 0;
}

int radiometric(int argc, char** argv) {  // argv[2..6] the scene, then raw values
    ircam::radiometry::Scene scene;
    scene.emissivity = std::atof(argv[2]);
    scene.reflectedC = std::atof(argv[3]);
    scene.ambientC = std::atof(argv[4]);
    scene.humidity = std::atof(argv[5]);
    scene.distanceMetres = std::atof(argv[6]);
    std::string out = "[";
    for (int i = 7; i < argc; ++i) {
        const double raw = std::atof(argv[i]);
        out += (i > 7 ? ", " : "") + num(ircam::radiometry::objectKelvin(ircam::radiometry::defaultBand(), scene, raw / 64.0) - 273.15);
    }
    std::puts((out + "]").c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 7 && std::string(argv[1]) == "radiometric") return radiometric(argc, argv);
    if (argc >= 3 && std::string(argv[1]) == "summary") {
        unsigned char rangeFlag = 1;
        for (int i = 3; i + 1 < argc; ++i)
            if (std::string(argv[i]) == "--range-flag") rangeFlag = static_cast<unsigned char>(std::atoi(argv[i + 1]));
        return summary(argv[2], rangeFlag);
    }
    std::fprintf(stderr, "usage: ircam-raw summary <SnapShotRAW_*.png> [--range-flag N]\n"
                         "       ircam-raw radiometric <emissivity> <reflectedC> <ambientC> <humidity> <distanceM> <raw>...\n");
    return 2;
}
