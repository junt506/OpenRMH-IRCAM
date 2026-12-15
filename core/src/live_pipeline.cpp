// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/live_pipeline.h"

#include "ircam/clear_view.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <RMH_ImageProcessing_Core.h>

#include "ircam/palettes.h"
#include "ircam/temperature.h"

namespace ircam {
namespace {

// A float passed to an `unsigned short` parameter. Negative values (the dual palette's zero tag positions minus one)
// make that undefined behaviour; MSVC x64 truncates through a 32-bit integer and keeps the low 16 bits (D30).
unsigned short legacyUShort(float v) { return static_cast<unsigned short>(static_cast<int>(v)); }

}  // namespace

std::unique_ptr<PaletteTable> paletteTable(int index) {
    const PaletteView p = palette(index);
    if (!p.r) return nullptr;
    auto t = std::make_unique<PaletteTable>();
    std::copy_n(p.r, kPaletteEntries, t->rgb[0]);
    std::copy_n(p.g, kPaletteEntries, t->rgb[1]);
    std::copy_n(p.b, kPaletteEntries, t->rgb[2]);
    return t;
}

struct LivePipeline::Impl {
    std::vector<std::uint8_t> frameBuffer;  // IRCameraFrameData (writable copy: the legacy routines take non-const)
    std::vector<std::uint16_t> agcSharp;    // AGCSharpFrameDataArray
    ClearView clear;                        // display-only clean-up (LiveViewSettings::clearView)
    std::vector<std::uint16_t> cleanRaw;    // the cleaned copy of the raw frame the AGC reads with Clear view
    std::vector<std::uint16_t> sorted;      // scratch for its robust extremes
    std::vector<float> celsius;             // temperatureFieldCelsius() for frame `celsiusFrame`
    std::uint64_t frames = 0, celsiusFrame = ~std::uint64_t(0);
    float kernel[_ImageKernelMaskFilter_Size3x3] = {1, 2, 1, 2, 4, 2, 1, 2, 1};  // GlobalGaussian3x3KernelMask
    bool newKernel = false;                 // NewGaussianKernelMaskGenerateFlag
    float sigma = 2.0f;                     // ImageUnSharpeningSigma
    ColorBarModel::TagPositions liveTags{}, dualTags{};  // LiveViewPaletteTagPositions / Dual... (static, zeroed)
    int livePaletteIndex = -1, dualPaletteIndex = -1, backPaletteIndex = -1;
    std::unique_ptr<PaletteTable> livePalette, dualPalette, backPalette;  // the selected palettes
    PaletteTable formattedLive{}, formattedDual{};
};

LivePipeline::LivePipeline(ThermalCameraDevice::IRCameraDeviceFormat& camera) : d_(std::make_unique<Impl>()), camera_(camera) {}
LivePipeline::~LivePipeline() = default;

void LivePipeline::setSharpeningSigma(float sigma) {
    d_->sigma = sigma;
    d_->newKernel = true;
}

float LivePipeline::sharpeningSigma() const { return d_->sigma; }

void LivePipeline::loadFrame(std::span<const std::uint8_t> cameraFrame) {
    // The legacy frame buffer is larger than any frame (3 bytes per pixel plus a row); unused bytes are zero.
    const std::size_t size = std::size_t(camera_.FrameWidth) * (camera_.FrameHeight + 1) * 3;
    d_->frameBuffer.assign(size, 0);
    std::copy_n(cameraFrame.begin(), std::min(cameraFrame.size(), size), d_->frameBuffer.begin());
}

void LivePipeline::regenerateLookUpTable(std::span<const std::uint8_t> cameraFrame) {
    const std::size_t pixels = std::size_t(camera_.FrameWidth) * camera_.FrameHeight;
    loadFrame(cameraFrame);
    std::vector<std::uint16_t> thermal(pixels + 16);
    RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray(&camera_, d_->frameBuffer.data(), thermal.data(), nullptr);
    RMH_IRThermalCamera_ReadCalFrameMetaData(thermal.data(), &camera_, camera_.ThermalCameraSupportPool);
    RMH_IRThermalCamera_ReadCalibrationParameters(thermal.data(), &camera_, camera_.ThermalCameraSupportPool);
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(&camera_, camera_.ThermalCameraSupportPool);
}

void LivePipeline::readTemperatures(float unitScale, float unitOffset) {
    if (!haveFrame_) return;
    unitScale_ = unitScale;
    unitOffset_ = unitOffset;
    const auto temperature = [&](double raw) {
        return (ircam::pixelTemperature(camera_, static_cast<unsigned short>(raw)) *
                unitScale) + unitOffset;
    };
    frame_.maximum = temperature(camera_.Tmax_Tmp_Raw);
    frame_.minimum = temperature(camera_.Tmin_Tmp_Raw);
    frame_.centre = temperature(camera_.Center_Tmp_Raw);
    frame_.average = temperature(camera_.Tavg_Tmp_Raw);
}

void LivePipeline::resetClearView() { d_->clear.reset(); }

std::span<const float> LivePipeline::temperatureFieldCelsius() {
    Impl& d = *d_;
    if (!haveFrame_) return {};
    if (d.celsiusFrame != d.frames) {
        const std::size_t n = std::size_t(frame_.width) * frame_.height;
        d.celsius.resize(n);
        for (std::size_t i = 0; i < n; i++)
            d.celsius[i] = float(ircam::pixelTemperature(camera_, frame_.thermal[i]));
        d.celsiusFrame = d.frames;
    }
    return d.celsius;
}

double LivePipeline::temperatureAt(std::uint32_t x, std::uint32_t y) const {
    if (!haveFrame_ || x >= frame_.width || y >= frame_.height) return std::numeric_limits<double>::quiet_NaN();
    const unsigned short raw = frame_.thermal[std::size_t(y) * frame_.width + x];
    return (ircam::pixelTemperature(camera_, raw) * unitScale_) + unitOffset_;
}

const LiveFrame& LivePipeline::process(std::span<const std::uint8_t> cameraFrame, const LiveViewSettings& s) {
    Impl& d = *d_;
    const unsigned w = camera_.FrameWidth, h = camera_.FrameHeight - camera_.FrameMetadataSize;
    const std::size_t pixels = std::size_t(camera_.FrameWidth) * camera_.FrameHeight;
    frame_.width = w;
    frame_.height = h;

    // Palettes (ColorPalettePtr / DualColorPalettePtr / ColorBarBackPalettePtr).
    if (s.livePalette != d.livePaletteIndex) {
        d.livePalette = paletteTable(s.livePalette);
        d.livePaletteIndex = s.livePalette;
    }
    if (s.dualPalette != d.dualPaletteIndex) {
        d.dualPalette = paletteTable(s.dualPalette);
        d.dualPaletteIndex = s.dualPalette;
    }
    if (s.backgroundPalette != d.backPaletteIndex) {
        d.backPalette = paletteTable(s.backgroundPalette);
        d.backPaletteIndex = s.backgroundPalette;
    }

    // Kernel mask generation.
    if (d.newKernel) {
        d.newKernel = false;
        RMH_ImageProcessing_GenerateUnsharpKernelMask(_ImageKernelMaskFilter_Size3x3, d.sigma, d.kernel);
    }

    d.frames++;
    // Frame -> thermal data -> metadata -> max/min/centre/average (RMH_ThermalViewer_ReadMaxMinCentTemperatures).
    loadFrame(cameraFrame);
    frame_.thermal.assign(pixels + 16, 0);
    camera_.Tavg_Tmp_Raw = RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray(&camera_, d.frameBuffer.data(), frame_.thermal.data(), nullptr);
    RMH_IRThermalCamera_ReadCalFrameMetaData(frame_.thermal.data(), &camera_, camera_.ThermalCameraSupportPool);
    haveFrame_ = true;
    readTemperatures(s.unitScale, s.unitOffset);
    frame_.maxX = camera_.Tmax_X;
    frame_.maxY = camera_.Tmax_Y;
    frame_.minX = camera_.Tmin_X;
    frame_.minY = camera_.Tmin_Y;

    // Colour bar range and AGC, per range mode.
    frame_.agc.assign(std::size_t(w) * h, 0);
    d.agcSharp.assign(std::size_t(w) * h, 0);
    std::uint16_t* agcTarget = s.sharpening ? d.agcSharp.data() : frame_.agc.data();
    // Clear view: the AGC reads a cleaned copy of the raw frame (the readings above came from the frame itself). In
    // the automatic range the AGC and the colour bar take the cleaned frame's extremes, so one noisy hottest pixel no
    // longer pulses the whole picture; the bar's ends are the readings shifted by the cleaning.
    std::uint16_t* agcSource = frame_.thermal.data();
    std::uint16_t rawMax = camera_.Tmax_Tmp_Raw, rawMin = camera_.Tmin_Tmp_Raw;
    double barMax = frame_.maximum, barMin = frame_.minimum;
    if (s.clearView) {
        d.cleanRaw.assign(frame_.thermal.begin(), frame_.thermal.end());
        d.clear.apply(std::span<std::uint16_t>(d.cleanRaw.data(), std::size_t(w) * h), w, h, 65535);
        // The AGC range: the cleaned frame's extremes, leaving out its 0.02 % outermost pixels at each end (about ten
        // on the P2), which otherwise creep a count per frame and re-stretch the whole low-contrast picture.
        const std::size_t count = std::size_t(w) * h, skip = count / 5000;
        d.sorted.assign(d.cleanRaw.begin(), d.cleanRaw.begin() + std::ptrdiff_t(count));
        std::nth_element(d.sorted.begin(), d.sorted.begin() + std::ptrdiff_t(skip), d.sorted.end());
        const std::uint16_t robustMin = d.sorted[skip];
        std::nth_element(d.sorted.begin(), d.sorted.end() - 1 - std::ptrdiff_t(skip), d.sorted.end());
        const std::uint16_t robustMax = std::max<std::uint16_t>(d.sorted[count - 1 - skip], std::uint16_t(robustMin + 1));
        const std::uint16_t* lo = &robustMin;
        const std::uint16_t* hi = &robustMax;
        // The few pixels beyond them take the range's ends (the palette's ends): the legacy AGC does not clamp, and a
        // value outside its range would convert out of range.
        for (std::size_t i = 0; i < count; i++) d.cleanRaw[i] = std::clamp(d.cleanRaw[i], robustMin, robustMax);
        auto t = [&](std::uint16_t raw) {
            return ircam::pixelTemperature(camera_, raw) * s.unitScale;
        };
        barMax = frame_.maximum + (t(*hi) - t(camera_.Tmax_Tmp_Raw));
        barMin = frame_.minimum + (t(*lo) - t(camera_.Tmin_Tmp_Raw));
        rawMax = *hi;
        rawMin = *lo;
        agcSource = d.cleanRaw.data();
    } else {
        d.clear.reset();
    }
    colorBar_.setRangeFlags(s.range);
    const ColorBarModel::RangeFlags f = s.range;
    const bool manual = f.manual && !f.manualHigh && !f.manualLow;
    const bool high = !f.manual && f.manualHigh && !f.manualLow;
    const bool low = !f.manual && !f.manualHigh && f.manualLow;
    if (manual || high || low) {
        const float maxIn = static_cast<float>(manual || high ? s.manualMax : barMax);
        const float minIn = static_cast<float>(manual || low ? s.manualMin : barMin);
        colorBar_.setRange(maxIn, minIn);
        // The AGC takes the bar's end only for the manual ends: manual high passes MinimumTemperature, manual low
        // MaximumTemperature (the frame's own values, in double), as the legacy calls do.
        const double maxAgc = manual || high ? static_cast<double>(colorBar_.maxRange()) : barMax;
        const double minAgc = manual || low ? static_cast<double>(colorBar_.minRange()) : barMin;
        ircam::temperatureAgc(camera_, agcSource, agcTarget, w, h, _ImageProcessing_ImageResolution_14Bit, 0, maxAgc, minAgc,
                              s.unitScale, s.unitOffset);
    } else {
        colorBar_.setRange(static_cast<float>(barMax), static_cast<float>(barMin));
        if (ircam::isRadiometric(camera_))  // raw is not linear in temperature here: colour by the bar's temperatures
            ircam::temperatureAgc(camera_, agcSource, agcTarget, w, h, _ImageProcessing_ImageResolution_14Bit, 0, barMax, barMin,
                                  s.unitScale, s.unitOffset);
        else
            RMH_ImageProcessing_LinearAutomaticGainControlRaw(agcSource, agcTarget, w, h, _ImageProcessing_ImageResolution_14Bit, 0, rawMax,
                                                              rawMin);
    }
    if (s.sharpening) {
        RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening(d.agcSharp.data(), _ImageProcessing_ImageResolution_14Bit, w, h,
                                                               _ImageKernelMaskFilter_Size3x3, d.kernel, s.sharpeningStrength,
                                                               s.showUnsharpMask, frame_.agc.data());
    }

    // Colour bar tags -> formatted palettes (FormatColorPaletteRangeInsideBackgroundPalette).
    const ColorBarModel::TagPositions tags = colorBar_.tagPositions();
    if (s.livePaletteRangeScaling) d.liveTags = tags;
    const auto format = [&](PaletteTable& out, const PaletteTable& main, bool invert, const ColorBarModel::TagPositions& t) {
        unsigned short hi, lo;
        if (invert) {
            hi = legacyUShort(static_cast<float>(_ImageProcessing_ImageResolution_14Bit) - t.maximum);
            lo = legacyUShort(static_cast<float>(_ImageProcessing_ImageResolution_14Bit) - (t.minimum - 1));
        } else {
            hi = legacyUShort(t.minimum - 1);
            lo = legacyUShort(t.maximum);
        }
        RMH_ImageProcessing_FormatColorPaletteRangeInsideBackgroundPalette(
            const_cast<unsigned short(*)[16384]>(main.rgb), invert, s.adaptFullPaletteRange, d.backPalette->rgb, s.invertBackground,
            hi, lo, out.rgb);
    };
    frame_.livePalette = nullptr;
    frame_.dualPalette = nullptr;
    if (d.livePalette && d.backPalette) {
        format(d.formattedLive, *d.livePalette, s.invertLive, d.liveTags);
        frame_.livePalette = &d.formattedLive;
    }
    if (s.dualPaletteEnabled && d.dualPalette && d.backPalette) {
        if (s.dualPaletteRangeScaling) d.dualTags = tags;
        format(d.formattedDual, *d.dualPalette, s.invertDual, d.dualTags);
        frame_.dualPalette = &d.formattedDual;
    }
    frame_.invertLive = s.invertLive;
    frame_.invertDual = s.invertDual;
    return frame_;
}

std::vector<std::uint16_t> ultraResolutionGray(std::span<const std::uint16_t> agc, std::uint32_t width, std::uint32_t height) {
    if (width == 0 || height == 0 || agc.size() < std::size_t(width) * height) return {};
    std::vector<std::uint16_t> in(agc.begin(), agc.begin() + std::ptrdiff_t(std::size_t(width) * height));  // non-const API
    std::vector<std::uint16_t> out(std::size_t(width) * kUltraResolutionScale * height * kUltraResolutionScale);
    RMH_ImageProcessing_2DBilinearInterpolation(in.data(), width, height, width * kUltraResolutionScale, height * kUltraResolutionScale,
                                                out.data());
    return out;
}

std::vector<std::uint16_t> LivePipeline::mapCpu(unsigned dualX, unsigned dualY, unsigned dualW, unsigned dualH, bool ultra) const {
    if (!frame_.livePalette || frame_.agc.empty()) return {};
    const std::uint32_t k = ultra ? kUltraResolutionScale : 1;
    const std::uint32_t w = frame_.width * k, h = frame_.height * k;
    std::vector<std::uint16_t> out(std::size_t(w) * h * 3);
    auto agc = ultra ? ultraResolutionGray(frame_.agc, frame_.width, frame_.height) : frame_.agc;  // non-const API
    if (frame_.dualPalette) {
        RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData(
            agc.data(), out.data(), w, h, const_cast<unsigned short(*)[16384]>(frame_.livePalette->rgb),
            const_cast<unsigned short(*)[16384]>(frame_.dualPalette->rgb), frame_.invertLive, frame_.invertDual, dualX * k, dualY * k,
            dualW * k, dualH * k);
    } else {
        RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(agc.data(), w, h,
                                                                  const_cast<unsigned short(*)[16384]>(frame_.livePalette->rgb),
                                                                  frame_.invertLive, out.data());
    }
    return out;
}

std::vector<std::uint8_t> toEightBit(std::span<const std::uint16_t> rgb16) {
    std::vector<std::uint8_t> out(rgb16.size());
    for (std::size_t i = 0; i < rgb16.size(); i++)  // cvRound: to nearest, halves to even
        out[i] = std::uint8_t(std::min(255.0, std::nearbyint(double(rgb16[i]) * 0.00390625)));
    return out;
}

}  // namespace ircam
