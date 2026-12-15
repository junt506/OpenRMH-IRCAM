// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Behaviour of the author's camera routines as ported to core/legacy. Tests named "PIN Dn" pin a defect from
// docs/DEFECTS.md exactly as the legacy app behaves: when a later phase fixes it, that test must change in the
// same commit, so the change in temperature output is visible in the diff (handover §1.4).

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "doctest.h"
#include <RMH_MathConversions_Core.h>
#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/cameras.h"
#include "ircam/live_camera.h"

using ThermalCameraDevice::IRCameraDeviceFormat;

namespace {

constexpr unsigned kW = 256, kH = 386, kMeta = 194;  // Thermal Master P2 (pool 4)

std::unique_ptr<IRCameraDeviceFormat> makeP2() {
    auto cam = std::make_unique<IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 4;
    cam->FrameWidth = kW;
    cam->FrameHeight = kH;
    cam->FrameMetadataSize = static_cast<unsigned>(std::round(float(kH) - float(kW) / float(1.33333333)));
    cam->FrameWidthPixelOffset = 0;
    cam->FrameHeightPixelOffset = 194;
    RMH_IRThermalCamera_InitIRCameraConstants(cam.get(), 4);
    RMH_IRThermalCamera_ReadCameraConfigParameters(nullptr, cam.get(), 4);  // pool 4: GUI defaults, no frame read
    return cam;
}

// A P2 frame as the camera sends it: 256 x 386 YUYV words; rows 194..385 carry the raw uint16 values.
// The buffer is zero-padded past the frame, like the legacy global frame buffer.
std::vector<unsigned char> p2Frame(const std::vector<unsigned short>& image) {
    std::vector<unsigned char> buf((194 * kW + kW * kH) * 2 + 64, 0);
    for (std::size_t i = 0; i < image.size(); ++i) {
        buf[(194 * kW + i) * 2 + 0] = static_cast<unsigned char>(image[i] & 0xFF);
        buf[(194 * kW + i) * 2 + 1] = static_cast<unsigned char>(image[i] >> 8);
    }
    return buf;
}

unsigned short kelvin64(double c) { return static_cast<unsigned short>(std::lround((c + 273.15) * 64.0)); }

}  // namespace

TEST_CASE("P2 geometry: 194 metadata rows, 256x192 image") {
    auto cam = makeP2();
    CHECK(cam->FrameMetadataSize == kMeta);
    CHECK(cam->MetaData1Index == kW * (kH - kMeta));
    CHECK(cam->MetaData2Index == kW * (kH - kMeta) + kW);
    CHECK(cam->EmissivitySetting == doctest::Approx(0.98));
    CHECK(cam->DistanceSetting == doctest::Approx(1.0));
}

TEST_CASE("P2 decode: raw values, average, appended max/min/centre") {
    auto cam = makeP2();
    std::vector<unsigned short> image(kW * 192, kelvin64(25.0));
    image[40 * kW + 30] = kelvin64(90.0);
    image[100 * kW + 7] = kelvin64(-5.0);
    auto frame = p2Frame(image);
    std::vector<unsigned short> thermal(kW * kH + 4, 0);
    const double avg = RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray(cam.get(), frame.data(), thermal.data(), nullptr);
    for (std::size_t i = 0; i < image.size(); ++i) REQUIRE(thermal[i] == image[i]);
    double sum = 0;
    for (auto v : image) sum += v;
    CHECK(avg == doctest::Approx(sum / image.size()));
    const std::size_t base = kW * 192;
    CHECK(thermal[base + 0] == 30);
    CHECK(thermal[base + 1] == 40);
    CHECK(thermal[base + 2] == kelvin64(90.0));
    CHECK(thermal[base + 3] == 7);
    CHECK(thermal[base + 4] == 100);
    CHECK(thermal[base + 5] == kelvin64(-5.0));
    CHECK(thermal[base + 6] == image[96 * kW + 128]);  // centre pixel

    RMH_IRThermalCamera_ReadCalFrameMetaData(thermal.data(), cam.get(), 4);
    CHECK(cam->Tmax_X == 30);
    CHECK(cam->Tmax_Y == 40);
    CHECK(cam->Tmin_Tmp_Raw == kelvin64(-5.0));
    CHECK(cam->temp_shutter == 1.0);
    CHECK(cam->temp_core == 1.0);
}

TEST_CASE("P2 temperature with emissivity 1 at distance 0 is exactly raw/64 - 273.15") {
    auto cam = makeP2();
    cam->EmissivitySetting = 1.0f;
    cam->DistanceSetting = 0.0f;
    cam->temp_shutter = cam->temp_core = 1.0;  // as ReadCalFrameMetaData sets them for pool 4
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 4);
    CHECK(cam->ObjectEnvirTempCorrectionFactor == doctest::Approx(1.0).epsilon(1e-12));
    CHECK(cam->ObjectEnvirTempCorrectionOffset == doctest::Approx(0.0).epsilon(1e-12));
    for (unsigned short raw : {kelvin64(-20.0), kelvin64(0.0), kelvin64(36.6), kelvin64(400.0)})
        CHECK(RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), raw, 4) == doctest::Approx(raw / 64.0 - 273.15).epsilon(1e-12));
}

TEST_CASE("PIN D1: on pool 4 emissivity only shifts a constant offset (not physical)") {
    auto cam = makeP2();
    cam->DistanceSetting = 0.0f;
    cam->temp_shutter = cam->temp_core = 1.0;
    auto tempAt = [&](float eps, double celsius) {
        cam->EmissivitySetting = eps;
        RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 4);
        return RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), kelvin64(celsius), 4);
    };
    const double shiftCold = tempAt(0.5f, 30.0) - tempAt(1.0f, 30.0);
    const double shiftHot = tempAt(0.5f, 300.0) - tempAt(1.0f, 300.0);
    // Legacy: the shift is identical for a 30 C and a 300 C target (-(1-e)/e * T_refl = -25.1 C at e = 0.5).
    // Physically (radiance domain) the hot target must move far more: the Radiometric model (ADR-045, ircam/temperature.h,
    // tests/core/test_radiometry.cpp) fixes it; these routines stay the Original model, so this pin stays.
    CHECK(shiftCold == doctest::Approx(shiftHot).epsilon(1e-9));
    CHECK(shiftCold == doctest::Approx(-25.1).epsilon(1e-6));
}

TEST_CASE("PIN D2: distance is truncated to whole metres in the atmosphere term") {
    const double omega = RMH_IRThermalCamera_CalAtmosphericWaterVaporContribution(0.45, 25.1);
    const double tau0 = RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(omega, 0);
    const float distance = 0.3f;
    // The legacy signature takes unsigned short, so 0.3 m becomes 0 m.
    const double tau03 = RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(omega, static_cast<unsigned short>(distance));
    CHECK(tau03 == tau0);
    CHECK(tau0 == doctest::Approx(1.0));
    const double tau1 = RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(omega, 1);
    CHECK(tau1 < 1.0);
}

TEST_CASE("D11 check: pool 6 shutter/core are set to 1 by ReadCalFrameMetaData, so no 0/0") {
    auto cam = std::make_unique<IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 6;
    cam->FrameWidth = 256;
    cam->FrameHeight = 192;
    cam->FrameMetadataSize = 0;
    RMH_IRThermalCamera_InitIRCameraConstants(cam.get(), 6);
    RMH_IRThermalCamera_ReadCameraConfigParameters(nullptr, cam.get(), 6);
    std::vector<unsigned short> thermal(256 * 192 + 1024, 3000);
    RMH_IRThermalCamera_ReadCalFrameMetaData(thermal.data(), cam.get(), 6);
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 6);
    CHECK(std::isfinite(cam->ObjectEnvirTempCorrectionOffset));
    // Pool 6 temperatures are deci-Kelvin and do not use the correction at all.
    CHECK(RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), 2965, 6) == doctest::Approx(23.35));
}

TEST_CASE("PIN D14: ROI statistics ignore pool 6 (every value stays 0)") {
    auto cam = std::make_unique<IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 6;
    std::vector<unsigned short> thermal(256 * 192, 3500);  // 76.85 C everywhere
    thermal[10 * 256 + 10] = 4000;
    const ROIAreaPixelInfoFormat roi = RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(cam.get(), thermal.data(), 256, 0, 0, 32, 32, false, nullptr, 6);
    // Legacy: no pool 6 branch, so PixelTempValue stays 0.0 for every pixel. Fix in the ROI port; update this test then.
    CHECK(roi.MaxValue == 0.0);
    CHECK(roi.MinValue == 0.0);
    CHECK(roi.AvgValue == 0.0);
    CHECK(roi.ROIAreaNmbOfPixels == 32 * 32);
}

TEST_CASE("ROI on pool 4: max/min/avg and their coordinates") {
    auto cam = makeP2();
    cam->EmissivitySetting = 1.0f;
    cam->DistanceSetting = 0.0f;
    cam->temp_shutter = cam->temp_core = 1.0;
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 4);
    std::vector<unsigned short> thermal(kW * 192, kelvin64(20.0));
    thermal[12 * kW + 15] = kelvin64(60.0);
    thermal[13 * kW + 11] = kelvin64(10.0);
    std::vector<unsigned short> pixels(8 * 8);
    const ROIAreaPixelInfoFormat roi = RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(cam.get(), thermal.data(), kW, 10, 10, 8, 8, true, pixels.data(), 4);
    CHECK(roi.MaxValue == doctest::Approx(kelvin64(60.0) / 64.0 - 273.15));
    CHECK(roi.ROIMaxPixelWidth == 15);
    CHECK(roi.ROIMaxPixelHeight == 12);
    CHECK(roi.ROIMinPixelWidth == 11);
    CHECK(roi.ROIMinPixelHeight == 13);
    CHECK(pixels[2 * 8 + 5] == kelvin64(60.0));
}

TEST_CASE("AGC (temperature domain): pool 4 maps the input range linearly onto the output range") {
    auto cam = makeP2();
    cam->EmissivitySetting = 1.0f;
    cam->DistanceSetting = 0.0f;
    cam->temp_shutter = cam->temp_core = 1.0;
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 4);
    std::vector<unsigned short> thermal = {kelvin64(10.0), kelvin64(20.0), kelvin64(30.0), kelvin64(50.0)};
    std::vector<unsigned short> gray(4);
    const double tMin = thermal[0] / 64.0 - 273.15, tMax = thermal[2] / 64.0 - 273.15;
    RMH_IRThermalCamera_LinearAutomaticGainControlTemp(cam.get(), thermal.data(), gray.data(), 4, 1, 16383.0, 0.0, tMax, tMin, 1.0f, 0.0f);
    const double tMid = thermal[1] / 64.0 - 273.15;
    CHECK(gray[0] == 0);
    CHECK(gray[1] == static_cast<unsigned short>(16383.0 * (tMid - tMin) / (tMax - tMin)));
    CHECK(gray[2] == 16383);
    CHECK(gray[3] == 16383);  // clipped at the input maximum
}

TEST_CASE("D8: centre-pixel index stays inside the image for every supported geometry") {
    struct Geometry { unsigned w, h, meta; unsigned short pool; };
    for (Geometry g : {Geometry{256, 386, 194, 4}, Geometry{256, 384, 192, 2}, Geometry{256, 196, 4, 3}, Geometry{384, 292, 4, 3},
                       Geometry{640, 516, 4, 3}, Geometry{240, 184, 4, 3}, Geometry{256, 192, 0, 6}}) {
        CAPTURE(g.w);
        CAPTURE(g.h);
        // Same expression as RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray
        const unsigned centre = static_cast<unsigned>(((g.h - g.meta) * 0.5) * g.w + (g.w * 0.5));
        CHECK(centre < g.w * (g.h - g.meta));
    }
}

TEST_CASE("float helpers are bit-exact") {
    CHECK(RMH_Conversion_uint16x2ToSinglePrecisionFloat(0x3F80, 0x0000) == 1.0f);
    unsigned char b[4];
    RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(-2.5f, b);
    CHECK(RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(b[0], b[1], b[2], b[3]) == -2.5f);
    CHECK(b[0] == 0xC0);
    CHECK(b[1] == 0x20);
}

TEST_CASE("setupLiveCamera: the P2 as the legacy connect sequence sets it up") {
    std::string error;
    auto cam = ircam::setupLiveCamera(ircam::kThermalMasterP2, 256, 386, &error);
    REQUIRE_MESSAGE(cam.has_value(), error);
    const auto& c = **cam;
    CHECK(c.ThermalCameraSupportPool == 4);
    CHECK(c.FrameWidth == 256);
    CHECK(c.FrameHeight == 386);
    CHECK(c.FrameMetadataSize == 194);  // round(386 - 256 / 1.33333333)
    CHECK(c.FrameWidthPixelOffset == 0);
    CHECK(c.FrameHeightPixelOffset == 194);
    CHECK(c.FrameRate == 25.0);
    CHECK(c.EmissivitySetting == 0.98f);
    CHECK(c.AmbientTemperatureSetting == 25.1f);
    // InitIRCameraConstants ran with the same geometry
    ThermalCameraDevice::IRCameraDeviceFormat reference{};
    reference.FrameWidth = 256;
    reference.FrameHeight = 386;
    reference.FrameMetadataSize = 194;
    RMH_IRThermalCamera_InitIRCameraConstants(&reference, 4);
    CHECK(c.MetaData1Index == reference.MetaData1Index);
    CHECK(c.MetaData2Index == reference.MetaData2Index);
    CHECK(c.MetaData3Index == reference.MetaData3Index);
}

TEST_CASE("setupLiveCamera: pool 6 uses its fixed 256 x 192 and the 5-pixel sync header offset") {
    int thor = -1;
    for (int i = 0; i < ircam::cameraCount(); i++)
        if (ircam::camera(i)->pool == 6) thor = i;
    REQUIRE(thor >= 0);
    auto cam = ircam::setupLiveCamera(thor, 640, 480);
    REQUIRE(cam.has_value());
    CHECK((*cam)->FrameWidth == 256);
    CHECK((*cam)->FrameHeight == 192);
    CHECK((*cam)->FrameMetadataSize == 0);
    CHECK((*cam)->FrameWidthPixelOffset == 5);
}

TEST_CASE("setupLiveCamera: the legacy refusals") {
    std::string error;
    CHECK_FALSE(ircam::setupLiveCamera(ircam::kThermalMasterP2, 10000, 10000, &error).has_value());
    CHECK(error == "Error: The Selected Camera's Video Format Is Not Supported (10000 x 10000)!");
    CHECK_FALSE(ircam::setupLiveCamera(ircam::kSnapshotAnalysisMode, 256, 386, &error).has_value());
    CHECK_FALSE(ircam::setupLiveCamera(999, 256, 386, &error).has_value());
}
