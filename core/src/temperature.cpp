// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/temperature.h"

#include <array>
#include <bit>
#include <cstdint>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include <RMH_SupportedIRCameras_Resources.h>

#include "ircam/radiometry.h"

namespace ircam {

namespace {

std::atomic<TemperatureModel> g_model{TemperatureModel::Original};  // the library default; the app selects Radiometric

using Camera = ThermalCameraDevice::IRCameraDeviceFormat;
using Table = std::vector<double>;

std::atomic<double> g_gain{1.0}, g_offset{0.0};

struct Key {
    float emissivity = 0, reflected = 0, ambient = 0, humidity = 0, distance = 0;
    radiometry::ApparentCorrection correction;
    // Bit for bit: a NaN setting (a damaged RAW file) must still find its table (NaN != NaN).
    bool operator==(const Key& o) const {
        const auto bits = [](float f) { return std::bit_cast<std::uint32_t>(f); };
        return bits(emissivity) == bits(o.emissivity) && bits(reflected) == bits(o.reflected) && bits(ambient) == bits(o.ambient) &&
               bits(humidity) == bits(o.humidity) && bits(distance) == bits(o.distance) && correction == o.correction;
    }
};

std::atomic<std::uint64_t> g_built{0};

Key keyOf(const Camera& c) {
    return {c.EmissivitySetting, c.ReflectedTemperatureSetting, c.AmbientTemperatureSetting, c.HumiditySetting, c.DistanceSetting,
            apparentCorrection()};
}

std::shared_ptr<const Table> build(const Key& k) {
    radiometry::Scene scene;
    scene.emissivity = k.emissivity;
    scene.reflectedC = k.reflected;
    scene.ambientC = k.ambient;
    scene.humidity = k.humidity;
    scene.distanceMetres = k.distance;
    const radiometry::BandRadiance& band = radiometry::defaultBand();
    g_built++;
    auto table = std::make_shared<Table>(65536);
    // Pools 2, 4 and 5 send kelvin x 64 (RMH_IRThermalCamera_ReadPixelTemperature: raw * 0.015625 - 273.15).
    for (std::size_t raw = 0; raw < table->size(); raw++)
        (*table)[raw] = radiometry::objectKelvin(band, scene, k.correction.kelvin(double(raw) * 0.015625)) - 273.15;
    return table;
}

// The table for a camera's settings: the last one this thread used, else one of the few most recent, else a new one.
const Table& tableFor(const Camera& c) {
    struct Last {
        Key key;
        std::shared_ptr<const Table> table;
    };
    thread_local Last last;
    const Key key = keyOf(c);
    if (last.table && last.key == key) return *last.table;

    static std::mutex mutex;
    static std::array<Last, 4> recent;
    static std::size_t next = 0;
    std::lock_guard lock(mutex);
    for (const Last& r : recent)
        if (r.table && r.key == key) {
            last = r;
            return *last.table;
        }
    recent[next] = Last{key, build(key)};
    last = recent[next];
    next = (next + 1) % recent.size();
    return *last.table;
}

bool radiometricPool(unsigned short pool) {
    return pool == _SupportedThermalCameras_Pool_2 || pool == _SupportedThermalCameras_Pool_4 ||
           pool == _SupportedThermalCameras_Pool_5;
}

Camera* mut(const Camera& c) { return const_cast<Camera*>(&c); }  // the author's routines take non-const pointers

}  // namespace

void setTemperatureModel(TemperatureModel model) { g_model.store(model); }
TemperatureModel temperatureModel() { return g_model.load(); }
void setApparentCorrection(const radiometry::ApparentCorrection& c) {
    g_gain.store(c.gain);
    g_offset.store(c.offset);
}
radiometry::ApparentCorrection apparentCorrection() { return {g_gain.load(), g_offset.load()}; }
std::uint64_t temperatureTablesBuilt() { return g_built.load(); }

bool isRadiometric(const Camera& c) {
    return temperatureModel() == TemperatureModel::Radiometric && radiometricPool(c.ThermalCameraSupportPool);
}

double pixelTemperature(const Camera& c, unsigned short raw) {
    if (!isRadiometric(c)) return RMH_IRThermalCamera_ReadPixelTemperature(mut(c), raw, c.ThermalCameraSupportPool);
    return tableFor(c)[raw] + c.TemperatureCorrectionSetting;
}

double framePixelTemperature(const Camera& c, const unsigned short* thermal, unsigned short x, unsigned short y) {
    if (!isRadiometric(c))
        return RMH_IRThermalCamera_ReadFramePixelTemperature(mut(c), const_cast<unsigned short*>(thermal), x, y, c.ThermalCameraSupportPool);
    // The author's index guard for pools 2, 4 and 5.
    unsigned int index = (unsigned(y) * c.FrameWidth) + x;
    if (index > (c.FrameWidth * (c.FrameHeight - c.FrameMetadataSize)) - 1) index = 0;
    return tableFor(c)[thermal[index]] + c.TemperatureCorrectionSetting;
}

ROIAreaPixelInfoFormat roiAreaPixelInfo(const Camera& c, const unsigned short* thermal, unsigned int frameWidth, unsigned int x0,
                                        unsigned int y0, unsigned int width, unsigned int height, bool returnPixels,
                                        unsigned short* pixels) {
    if (!isRadiometric(c))
        return RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(mut(c), const_cast<unsigned short*>(thermal), frameWidth, x0, y0,
                                                                       width, height, returnPixels, pixels, c.ThermalCameraSupportPool);
    // The author's loop (same start values, the first maximum / minimum wins), with the radiometric temperatures.
    const Table& table = tableFor(c);
    ROIAreaPixelInfoFormat r;
    r.MaxValue = -10000;
    r.MinValue = 10000;
    r.ROIAreaNmbOfPixels = width * height;
    double sum = 0.0;
    unsigned int count = 0, out = 0;
    for (unsigned int i = 0; i < height; i++) {
        const unsigned int row = (y0 + i) * frameWidth + x0;
        for (unsigned int k = 0; k < width; k++) {
            const unsigned short raw = thermal[row + k];
            if (returnPixels) pixels[out++] = raw;
            const double t = table[raw] + c.TemperatureCorrectionSetting;
            count++;
            sum += t;
            if (t > r.MaxValue) {
                r.MaxValue = t;
                r.ROIMaxPixelWidth = x0 + k;
                r.ROIMaxPixelHeight = y0 + i;
            }
            if (t < r.MinValue) {
                r.MinValue = t;
                r.ROIMinPixelWidth = x0 + k;
                r.ROIMinPixelHeight = y0 + i;
            }
        }
    }
    r.AvgValue = sum / double(count);
    return r;
}

void temperatureAgc(const Camera& c, const unsigned short* thermal, unsigned short* gray, unsigned int width, unsigned int height,
                    double maxOut, double minOut, double maxIn, double minIn, float unitScale, float unitOffset) {
    if (!isRadiometric(c)) {
        RMH_IRThermalCamera_LinearAutomaticGainControlTemp(&c, const_cast<unsigned short*>(thermal), gray, width, height, maxOut,
                                                           minOut, maxIn, minIn, unitScale, unitOffset);
        return;
    }
    // The author's arithmetic (y = a * x + b, inputs limited to the range), with the radiometric temperatures.
    const Table& table = tableFor(c);
    const double a = (minOut - maxOut) / (minIn - maxIn);
    const double b = -a * maxIn + maxOut;
    const std::size_t n = std::size_t(width) * height;
    for (std::size_t i = 0; i < n; i++) {
        double v = table[thermal[i]] + c.TemperatureCorrectionSetting;
        v = (v * unitScale) + unitOffset;
        if (v >= maxIn) v = maxIn;
        if (v <= minIn) v = minIn;
        gray[i] = static_cast<unsigned short>(a * v + b);
    }
}

}  // namespace ircam
