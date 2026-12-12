// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/live_pipeline.h"

#include "ircam/clear_view.h"
#include "ircam/plateau_equalization.h"

#include <algorithm>
#include <limits>

#include <RMH_ImageProcessing_Core.h>

#include "ircam/palettes.h"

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
        return (RMH_IRThermalCamera_ReadPixelTemperature(&camera_, static_cast<unsigned short>(raw), camera_.ThermalCameraSupportPool) *
                unitScale) + unitOffset;
    };
    frame_.maximum = temperature(camera_.Tmax_Tmp_Raw);
    frame_.minimum = temperature(camera_.Tmin_Tmp_Raw);
    frame_.centre = temperature(camera_.Center_Tmp_Raw);
    frame_.average = temperature(camera_.Tavg_Tmp_Raw);
}

void LivePipeline::resetClearView() { d_->clear.reset(); }

double LivePipeline::temperatureAt(std::uint32_t x, std::uint32_t y) const {
    if (!haveFrame_ || x >= frame_.width || y >= frame_.height) return std::numeric_limits<double>::quiet_NaN();
    const unsigned short raw = frame_.thermal[std::size_t(y) * frame_.width + x];
    return (RMH_IRThermalCamera_ReadPixelTemperature(&camera_, raw, camera_.ThermalCameraSupportPool) * unitScale_) + unitOffset_;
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
    frame_.balancedLevels.clear();
    frame_.agc.assign(std::size_t(w) * h, 0);
    d.agcSharp.assign(std::size_t(w) * h, 0);
    std::uint16_t* agcTarget = s.sharpening ? d.agcSharp.data() : frame_.agc.data();
    colorBar_.setRangeFlags(s.range);
    const ColorBarModel::RangeFlags f = s.range;
    const bool manual = f.manual && !f.manualHigh && !f.manualLow;
    const bool high = !f.manual && f.manualHigh && !f.manualLow;
    const bool low = !f.manual && !f.manualHigh && f.manualLow;
    if (manual || high || low) {
        const float maxIn = static_cast<float>(manual || high ? s.manualMax : frame_.maximum);
        const float minIn = static_cast<float>(manual || low ? s.manualMin : frame_.minimum);
        colorBar_.setRange(maxIn, minIn);
        // The AGC takes the bar's end only for the manual ends: manual high passes MinimumTemperature, manual low
        // MaximumTemperature (the frame's own values, in double), as the legacy calls do.
        const double maxAgc = manual || high ? static_cast<double>(colorBar_.maxRange()) : frame_.maximum;
        const double minAgc = manual || low ? static_cast<double>(colorBar_.minRange()) : frame_.minimum;
        RMH_IRThermalCamera_LinearAutomaticGainControlTemp(&camera_, frame_.thermal.data(), agcTarget, w, h, _ImageProcessing_ImageResolution_14Bit, 0,
                                                           maxAgc, minAgc, s.unitScale, s.unitOffset);
    } else if (s.contrast == 1) {
        // Balanced (automatic range only): the palette spread by how common each temperature is.
        colorBar_.setRange(static_cast<float>(frame_.maximum), static_cast<float>(frame_.minimum));
        std::array<std::uint16_t, kPlateauLevels> rawLevels{};
        plateauEqualize(frame_.thermal.data(), w * h, camera_.Tmin_Tmp_Raw, camera_.Tmax_Tmp_Raw, 4.0, agcTarget, &rawLevels);
        for (std::uint16_t r : rawLevels)
            frame_.balancedLevels.push_back(
                (RMH_IRThermalCamera_ReadPixelTemperature(&camera_, r, camera_.ThermalCameraSupportPool) * s.unitScale) + s.unitOffset);
    } else {
        colorBar_.setRange(static_cast<float>(frame_.maximum), static_cast<float>(frame_.minimum));
        RMH_ImageProcessing_LinearAutomaticGainControlRaw(frame_.thermal.data(), agcTarget, w, h, _ImageProcessing_ImageResolution_14Bit, 0,
                                                          camera_.Tmax_Tmp_Raw, camera_.Tmin_Tmp_Raw);
    }
    // Clear view: cleaned before sharpening, so sharpening works on edges, not noise. Display field only.
    if (s.clearView) d.clear.apply(std::span<std::uint16_t>(agcTarget, std::size_t(w) * h), w, h);
    else d.clear.reset();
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

std::vector<std::uint16_t> LivePipeline::mapCpu(unsigned dualX, unsigned dualY, unsigned dualW, unsigned dualH) const {
    std::vector<std::uint16_t> out(std::size_t(frame_.width) * frame_.height * 3);
    if (!frame_.livePalette || frame_.agc.empty()) return {};
    auto agc = frame_.agc;  // the legacy routines take non-const pointers
    if (frame_.dualPalette) {
        RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData(
            agc.data(), out.data(), frame_.width, frame_.height, const_cast<unsigned short(*)[16384]>(frame_.livePalette->rgb),
            const_cast<unsigned short(*)[16384]>(frame_.dualPalette->rgb), frame_.invertLive, frame_.invertDual, dualX, dualY, dualW, dualH);
    } else {
        RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(agc.data(), frame_.width, frame_.height,
                                                                  const_cast<unsigned short(*)[16384]>(frame_.livePalette->rgb),
                                                                  frame_.invertLive, out.data());
    }
    return out;
}

}  // namespace ircam
