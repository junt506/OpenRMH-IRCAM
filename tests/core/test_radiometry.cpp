// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The radiometric temperature model (ADR-045, handover §6.1-6.5, §6.11): band radiance, atmosphere, the measurement
// equation, and the readings of a P2 under each temperature model. The reference values for the Python cross-check
// live in tests/port/test_radiometry_reference.py.

#include <cmath>
#include <limits>
#include <memory>
#include <vector>

#include "doctest.h"
#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/radiometry.h"
#include "ircam/temperature.h"

using ThermalCameraDevice::IRCameraDeviceFormat;
namespace rad = ircam::radiometry;

namespace {

unsigned short kelvin64(double c) { return static_cast<unsigned short>(std::lround((c + 273.15) * 64.0)); }

std::unique_ptr<IRCameraDeviceFormat> makeP2() {
    auto cam = std::make_unique<IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 4;
    cam->FrameWidth = 256;
    cam->FrameHeight = 386;
    cam->FrameMetadataSize = 194;
    RMH_IRThermalCamera_InitIRCameraConstants(cam.get(), 4);
    RMH_IRThermalCamera_ReadCameraConfigParameters(nullptr, cam.get(), 4);  // GUI defaults: e 0.98, 25.1 C, RH 0.45, 1 m
    cam->temp_shutter = cam->temp_core = 1.0;  // as ReadCalFrameMetaData sets them for pool 4
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 4);
    return cam;
}

struct ModelScope {  // the model is process-wide: every test leaves it as it found it
    ircam::TemperatureModel saved = ircam::temperatureModel();
    explicit ModelScope(ircam::TemperatureModel m) { ircam::setTemperatureModel(m); }
    ~ModelScope() { ircam::setTemperatureModel(saved); }
};

}  // namespace

TEST_CASE("band radiance rises with temperature and inverts to under 1 mK from -40 to 700 C") {
    const rad::BandRadiance& band = rad::defaultBand();
    double previous = 0.0;
    for (double c = -40.0; c <= 700.0; c += 0.37) {
        const double k = c + 273.15, w = band.radiance(k);
        CHECK(w > previous);
        previous = w;
        CHECK(std::abs(band.kelvin(w) - k) < 1e-3);
    }
}

TEST_CASE("band radiance matches Planck's law integrated directly") {
    const rad::BandRadiance& band = rad::defaultBand();
    for (double k : {233.15, 300.0, 310.15, 373.15, 873.15})
        CHECK(band.radiance(k) == doctest::Approx(rad::integratedPlanck(k, 8.0, 14.0)).epsilon(1e-6));
    // Independent value (tests/port/test_radiometry_reference.py, series form): 8-14 um at 300 K, W / (m^2 sr).
    CHECK(rad::integratedPlanck(300.0, 8.0, 14.0) == doctest::Approx(54.9334613768).epsilon(1e-9));
    CHECK(rad::integratedPlanck(873.15, 8.0, 14.0) == doctest::Approx(1472.12451270).epsilon(1e-9));
}

TEST_CASE("atmosphere: the FLIR constants, a float distance, transmission in (0, 1]") {
    CHECK(rad::transmission(0.45, 25.1, 0.0) == doctest::Approx(1.0));
    const double t03 = rad::transmission(0.45, 25.1, 0.3), t1 = rad::transmission(0.45, 25.1, 1.0);
    CHECK(t03 < 1.0);  // D2: the original turned 0.3 m into 0 m
    CHECK(t1 < t03);
    CHECK(rad::transmission(1.0, 40.0, 1000.0) > 0.0);
    CHECK(rad::transmission(0.45, 25.1, 100.0) <= 1.0);
    // D10: a1 0.006569 (not 0.0066) etc. At RH 0, tau = 1.9 exp(-a1 sqrt d) - 0.9 exp(-a2 sqrt d).
    CHECK(rad::transmission(0.0, 20.0, 4.0) == doctest::Approx(1.9 * std::exp(-2 * 0.006569) - 0.9 * std::exp(-2 * 0.01262)));
}

TEST_CASE("emissivity 1 at distance 0 gives back the firmware temperature") {
    rad::Scene s;
    s.emissivity = 1.0;
    s.distanceMetres = 0.0;
    for (double c : {-20.0, 0.0, 36.6, 85.0, 400.0})
        CHECK(rad::objectKelvin(rad::defaultBand(), s, c + 273.15) == doctest::Approx(c + 273.15).epsilon(1e-7));
}

TEST_CASE("a synthetic scene is recovered to 0.01 K") {
    const rad::BandRadiance& band = rad::defaultBand();
    for (double e : {0.95, 0.5, 0.1})
        for (double object : {-10.0, 30.0, 85.0, 250.0}) {
            rad::Scene s;
            s.emissivity = e;
            s.reflectedC = 21.0;
            s.ambientC = 24.0;
            s.humidity = 0.6;
            s.distanceMetres = 2.5;
            const double fw = rad::firmwareKelvin(band, s, object + 273.15);
            CHECK(std::abs(rad::objectKelvin(band, s, fw) - (object + 273.15)) < 0.01);
        }
}

TEST_CASE("physics: a lower emissivity reads a warm object hotter and a cold one colder") {
    const rad::BandRadiance& band = rad::defaultBand();
    rad::Scene shiny;
    shiny.emissivity = 0.5;
    shiny.reflectedC = 25.0;
    shiny.distanceMetres = 0.0;
    CHECK(rad::objectKelvin(band, shiny, 60.0 + 273.15) > 60.0 + 273.15);
    CHECK(rad::objectKelvin(band, shiny, 5.0 + 273.15) < 5.0 + 273.15);
    // The hotter the object, the bigger the correction (radiance, not degrees: D1).
    const double dWarm = rad::objectKelvin(band, shiny, 40.0 + 273.15) - (40.0 + 273.15);
    const double dHot = rad::objectKelvin(band, shiny, 300.0 + 273.15) - (300.0 + 273.15);
    CHECK(dHot > 5 * dWarm);
}

TEST_CASE("a firmware emissivity is undone first") {
    const rad::BandRadiance& band = rad::defaultBand();
    rad::Scene s;
    s.distanceMetres = 0.0;
    s.emissivity = 0.95;
    s.firmwareEmissivity = 0.95;  // the firmware already corrected for the same emissivity
    s.firmwareReflectedC = s.reflectedC;
    CHECK(rad::objectKelvin(band, s, 330.0) == doctest::Approx(330.0).epsilon(1e-7));
}

TEST_CASE("Original model: the P2 reads exactly as the author's routines") {
    ModelScope scope(ircam::TemperatureModel::Original);
    auto cam = makeP2();
    CHECK_FALSE(ircam::isRadiometric(*cam));
    for (double c : {-5.0, 25.0, 36.6, 120.0}) {
        const unsigned short raw = kelvin64(c);
        CHECK(ircam::pixelTemperature(*cam, raw) == RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), raw, 4));
    }
}

TEST_CASE("Radiometric model: the P2 reading follows the physics, with the correction added after") {
    ModelScope scope(ircam::TemperatureModel::Radiometric);
    auto cam = makeP2();
    REQUIRE(ircam::isRadiometric(*cam));
    rad::Scene s;
    s.emissivity = cam->EmissivitySetting;
    s.reflectedC = cam->ReflectedTemperatureSetting;
    s.ambientC = cam->AmbientTemperatureSetting;
    s.humidity = cam->HumiditySetting;
    s.distanceMetres = cam->DistanceSetting;
    const unsigned short raw = kelvin64(85.0);
    const double expected = rad::objectKelvin(rad::defaultBand(), s, raw / 64.0) - 273.15;
    CHECK(ircam::pixelTemperature(*cam, raw) == doctest::Approx(expected).epsilon(1e-12));
    // D1: at the defaults (e 0.98, 1 m) a warm target now reads a little above the firmware value, not below it.
    CHECK(ircam::pixelTemperature(*cam, raw) > raw / 64.0 - 273.15);
    cam->TemperatureCorrectionSetting = 1.5f;
    CHECK(ircam::pixelTemperature(*cam, raw) == doctest::Approx(expected + 1.5).epsilon(1e-12));
    // A new emissivity takes effect at the next reading.
    cam->TemperatureCorrectionSetting = 0.0f;
    cam->EmissivitySetting = 0.5f;
    CHECK(ircam::pixelTemperature(*cam, raw) > expected + 20.0);
}

TEST_CASE("Radiometric model leaves pools with their own physics alone") {
    ModelScope scope(ircam::TemperatureModel::Radiometric);
    IRCameraDeviceFormat cam;
    cam.ThermalCameraSupportPool = 6;
    CHECK_FALSE(ircam::isRadiometric(cam));
    CHECK(ircam::pixelTemperature(cam, 3000) == RMH_IRThermalCamera_ReadPixelTemperature(&cam, 3000, 6));
}

TEST_CASE("frame pixel, ROI and AGC agree with the pixel reading in both models") {
    for (auto model : {ircam::TemperatureModel::Original, ircam::TemperatureModel::Radiometric}) {
        ModelScope scope(model);
        auto cam = makeP2();
        cam->EmissivitySetting = 0.7f;
        if (model == ircam::TemperatureModel::Original) RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 4);
        std::vector<unsigned short> thermal(256 * 192, kelvin64(25.0));
        thermal[10 * 256 + 12] = kelvin64(90.0);
        thermal[11 * 256 + 13] = kelvin64(5.0);

        CHECK(ircam::framePixelTemperature(*cam, thermal.data(), 12, 10) == ircam::pixelTemperature(*cam, kelvin64(90.0)));

        std::vector<unsigned short> pixels(8 * 8);
        const ROIAreaPixelInfoFormat r = ircam::roiAreaPixelInfo(*cam, thermal.data(), 256, 8, 8, 8, 8, true, pixels.data());
        CHECK(r.MaxValue == ircam::pixelTemperature(*cam, kelvin64(90.0)));
        CHECK(r.MinValue == ircam::pixelTemperature(*cam, kelvin64(5.0)));
        CHECK(r.ROIMaxPixelWidth == 12);
        CHECK(r.ROIMaxPixelHeight == 10);
        CHECK(r.ROIMinPixelWidth == 13);
        CHECK(r.ROIMinPixelHeight == 11);
        CHECK(r.ROIAreaNmbOfPixels == 64);
        CHECK(pixels[2 * 8 + 4] == kelvin64(90.0));
        const double avg = (62 * ircam::pixelTemperature(*cam, kelvin64(25.0)) + ircam::pixelTemperature(*cam, kelvin64(90.0)) +
                            ircam::pixelTemperature(*cam, kelvin64(5.0))) / 64.0;
        CHECK(r.AvgValue == doctest::Approx(avg).epsilon(1e-12));
        if (model == ircam::TemperatureModel::Original) {
            const ROIAreaPixelInfoFormat legacy =
                RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(cam.get(), thermal.data(), 256, 8, 8, 8, 8, false, nullptr, 4);
            CHECK(legacy.AvgValue == r.AvgValue);
        }

        // AGC: 0..16383 over [0, 200] C; the hot pixel maps where its reading says.
        std::vector<unsigned short> gray(thermal.size());
        ircam::temperatureAgc(*cam, thermal.data(), gray.data(), 256, 192, 16383, 0, 200.0, 0.0, 1.0f, 0.0f);
        const double t = ircam::pixelTemperature(*cam, kelvin64(90.0));
        CHECK(gray[10 * 256 + 12] == static_cast<unsigned short>(16383.0 / 200.0 * t));
    }
}

// Review of ADR-045: a NaN setting (from a damaged RAW file) must not rebuild the table at every reading.
TEST_CASE("a NaN setting builds its table once") {
    ModelScope scope(ircam::TemperatureModel::Radiometric);
    auto cam = makeP2();
    cam->ReflectedTemperatureSetting = std::numeric_limits<float>::quiet_NaN();
    (void)ircam::pixelTemperature(*cam, kelvin64(30.0));
    const auto built = ircam::temperatureTablesBuilt();
    for (int i = 0; i < 5; i++) (void)ircam::pixelTemperature(*cam, kelvin64(30.0 + i));
    CHECK(ircam::temperatureTablesBuilt() == built);
}


// Checked against a thermometer (ADR-051).
TEST_CASE("radiometry: a thermometer check corrects the camera, for every emissivity") {
    using namespace ircam::radiometry;
    const BandRadiance& band = defaultBand();
    // A camera that reads 3 % and 1.2 degC low in its own temperature, checked on tape (0.95) at 22 and 75 degC.
    const auto wrong = [](double trueApparentC) { return trueApparentC * 0.97 - 1.2; };
    Scene tape;
    tape.emissivity = 0.95;
    tape.distanceMetres = 0.3;
    std::vector<ReferencePoint> points;
    for (double c : {22.0, 75.0}) {
        const double should = firmwareKelvin(band, tape, c + 273.15) - 273.15;
        points.push_back({wrong(should), should});
    }
    const auto fitted = fitCorrection(points);
    REQUIRE(fitted.has_value());
    Scene skin;  // then something else is looked at
    skin.emissivity = 0.80;
    skin.distanceMetres = 2.0;
    for (double c : {5.0, 36.6, 90.0}) {
        const double seen = wrong(firmwareKelvin(band, skin, c + 273.15) - 273.15);
        CHECK(objectKelvin(band, skin, fitted->kelvin(seen + 273.15)) - 273.15 == doctest::Approx(c).epsilon(0.001));
    }
}

TEST_CASE("radiometry: fitting the correction") {
    using namespace ircam::radiometry;
    CHECK(fitCorrection({})->none());
    const auto one = fitCorrection({{80.0, 81.5}});
    REQUIRE(one);
    CHECK(one->gain == 1.0);
    CHECK(one->offset == doctest::Approx(1.5));
    const auto near = fitCorrection({{80.0, 81.5}, {84.0, 84.5}});  // too close together for a slope: their mean
    REQUIRE(near);
    CHECK(near->gain == 1.0);
    CHECK(near->offset == doctest::Approx(1.0));
    const auto two = fitCorrection({{10.0, 10.0}, {90.0, 92.0}});
    REQUIRE(two);
    CHECK(two->gain == doctest::Approx(1.025));
    CHECK(two->kelvin(90.0 + 273.15) == doctest::Approx(92.0 + 273.15));
    CHECK_FALSE(fitCorrection({{40.0, 60.0}}));                // 20 degC off is not the camera
    CHECK_FALSE(fitCorrection({{20.0, 12.0}, {60.0, 66.0}}));  // nor is a third more per degree
    CHECK_FALSE(fitCorrection({{std::nan(""), 20.0}}));
}

TEST_CASE("radiometry: the correction moves the radiometric readings only, and at once") {
    const ModelScope scope(ircam::TemperatureModel::Original);
    const auto camera = makeP2();
    const unsigned short raw = (unsigned short)((60.0 + 273.15) * 64.0);
    ircam::setTemperatureModel(ircam::TemperatureModel::Original);
    const double original = ircam::pixelTemperature(*camera, raw);
    ircam::setTemperatureModel(ircam::TemperatureModel::Radiometric);
    const double before = ircam::pixelTemperature(*camera, raw);
    ircam::setApparentCorrection({1.0, 2.0});
    CHECK(ircam::pixelTemperature(*camera, raw) - before == doctest::Approx(2.0).epsilon(0.05));
    ircam::setTemperatureModel(ircam::TemperatureModel::Original);
    CHECK(ircam::pixelTemperature(*camera, raw) == original);
    ircam::setTemperatureModel(ircam::TemperatureModel::Radiometric);
    ircam::setApparentCorrection({});
    CHECK(ircam::pixelTemperature(*camera, raw) == before);
}
