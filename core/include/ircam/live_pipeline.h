// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The CPU half of the live view, ported from RMH_ThermalViewer_ImageProcessingSequence
// (src/RMH_Application_ThermalViewer.cpp): camera frame -> 14-bit thermal data and metadata -> max/min/centre/average
// temperatures -> colour bar range (per range mode) -> linear AGC (raw in automatic mode, temperature in the manual
// modes) -> optional unsharp mask -> the formatted live (and dual) palettes from the colour-bar tag positions. The
// palette lookup itself runs on the GPU (render/ThermalRenderer, bit-exact to the CPU routine); mapCpu() keeps the
// legacy CPU lookup for tests and for software rendering. Defaults are the legacy ones (GlobalObjectsAndVariables.cpp),
// including sharpening on with the static 3x3 kernel {1,2,1,2,4,2,1,2,1} until the sigma is changed.
#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/colorbar.h"

namespace ircam {

// A palette in the legacy [3][16384] layout (R, G, B rows), as the author's routines take it.
struct PaletteTable {
    unsigned short rgb[3][16384];
};
std::unique_ptr<PaletteTable> paletteTable(int index);  // a copy of palette `index` (0..51), nullptr if out of range

struct LiveViewSettings {
    // Temperature unit: T_unit = T_C * scale + offset (TemperatureUnitScaleFactor / OffsetFactor).
    float unitScale = 1.0f, unitOffset = 0.0f;
    ColorBarModel::RangeFlags range;                    // ColorBarManualRangeFlag / ...High... / ...Low...
    double manualMax = 0.0, manualMin = 0.0;            // ColorBarInitialManualRangeMax/MinTemp
    bool sharpening = true;                             // LiveViewImageSharpeningEnableFlag
    float sharpeningStrength = 1.5f;                    // ImageSharpeningStrength
    bool showUnsharpMask = false;                       // ShowUnsharpenMaskImageFlag
    int livePalette = 44, dualPalette = 10, backgroundPalette = 10;  // IsoRainBow2, Gray, Gray
    bool invertLive = false, invertDual = false, invertBackground = false;
    bool adaptFullPaletteRange = true;                  // AdaptFullColorBarPaletteRangeFlag
    bool livePaletteRangeScaling = true;                // LiveViewPaletteRangeScalingEnableFlag
    bool dualPaletteRangeScaling = false;               // DualPaletteRangeScalingEnableFlag
    bool dualPaletteEnabled = false;                    // DualColorPaletteEnableFlag
    // Clear view (design 2026-12-12 Part C): the display field cleaned by ircam::ClearView after the AGC and before
    // sharpening. Off by default (the legacy sequence stays bit-exact); the viewfinder's Settings switch turns it on.
    bool clearView = false;
};

struct LiveFrame {
    std::uint32_t width = 0, height = 0;   // the thermal image (FrameWidth x FrameHeight - FrameMetadataSize)
    std::vector<std::uint16_t> thermal;    // FrameThermalDataRaw (image, then the appended max/min/centre data)
    double maximum = 0.0, minimum = 0.0, centre = 0.0, average = 0.0;  // in the selected unit
    std::uint16_t maxX = 0, maxY = 0, minX = 0, minY = 0;  // IRCamera.Tmax_X/Y, Tmin_X/Y (image pixels)
    std::vector<std::uint16_t> agc;        // AGCFrameDataArray: width x height, 0..16383 (what the GPU maps)
    const PaletteTable* livePalette = nullptr;  // FormattedLiveViewPalette
    const PaletteTable* dualPalette = nullptr;  // FormattedDualLiveViewPalette (when the dual palette is on)
    bool invertLive = false, invertDual = false;
};

// 16-bit colour values (mapCpu's RGB16) to 8 bits, as the original's video writer converted ProcessedThermalImage
// (cv::Mat::convertTo with scale 1/256: cvRound(v / 256), halves to even, saturated). The clean recording's picture.
std::vector<std::uint8_t> toEightBit(std::span<const std::uint16_t> rgb16);

// Ultra Resolution (RMH_ThermalViewer_SecondaryProcessingSequence): the AGC frame at UltraResolutionScaleFactor x its
// width and height, by the original's RMH_ImageProcessing_2DBilinearInterpolation. Empty for an empty frame.
inline constexpr std::uint32_t kUltraResolutionScale = 2;  // UltraResolutionScaleFactor
std::vector<std::uint16_t> ultraResolutionGray(std::span<const std::uint16_t> agc, std::uint32_t width, std::uint32_t height);

class LivePipeline {
public:
    // The camera from setupLiveCamera(); the pipeline keeps a reference and updates its metadata fields per frame.
    explicit LivePipeline(ThermalCameraDevice::IRCameraDeviceFormat& camera);
    ~LivePipeline();

    // The legacy calibrate / range-change sequence from one camera frame: convert, frame metadata, calibration
    // parameters, then the look-up table (which also sets the environment correction pools 2/4/5 use).
    void regenerateLookUpTable(std::span<const std::uint8_t> cameraFrame);

    // RMH_ImageProcessing_GenerateUnsharpKernelMask(3x3, sigma) before the next frame (NewGaussianKernelMaskGenerateFlag).
    void setSharpeningSigma(float sigma);
    float sharpeningSigma() const;  // ImageUnSharpeningSigma (2 by default)

    // One frame: the camera's bytes (YUYV for pools 2/4, the legacy frame buffer layout otherwise), copied into a
    // zero-padded buffer of the legacy size. The colour bar keeps its state between
    // frames (tags, wheel offsets): the GUI drives it through colorBar().
    const LiveFrame& process(std::span<const std::uint8_t> cameraFrame, const LiveViewSettings& settings);

    // RMH_ThermalViewer_ReadMaxMinCentTemperatures: the last frame's max/min/centre/average again, in another unit
    // (as the unit buttons do before they reset the manual colour-bar range). No-op before the first frame.
    void readTemperatures(float unitScale, float unitOffset);

    // The last frame's temperature at image pixel (x, y), in the unit of the last process()/readTemperatures().
    // NaN outside the image or before the first frame.
    // The last frame's temperatures in deg C (not the display unit), width x height; computed once per frame, on
    // first use (smart tracking reads it). Empty before the first frame.
    std::span<const float> temperatureFieldCelsius();
    void resetClearView();  // start Clear view's history over (e.g. after comparing with the original)
    double temperatureAt(std::uint32_t x, std::uint32_t y) const;

    ColorBarModel& colorBar() { return colorBar_; }
    const LiveFrame& frame() const { return frame_; }
    // The camera the frames are decoded with (constants, LUT, correction factors) for the element readings.
    ThermalCameraDevice::IRCameraDeviceFormat* camera() const { return &camera_; }

    // The legacy CPU palette lookup of the last frame (RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData, or
    // ...ApplyOverlayedPalette... with the dual box at dualX/Y/W/H): RGB16 per pixel.
    // ultra: the Ultra Resolution image (2x, the box x2), PrecessedUltraResolutionImage.
    std::vector<std::uint16_t> mapCpu(unsigned dualX = 0, unsigned dualY = 0, unsigned dualW = 0, unsigned dualH = 0,
                                      bool ultra = false) const;

private:
    void loadFrame(std::span<const std::uint8_t> cameraFrame);

    struct Impl;
    std::unique_ptr<Impl> d_;
    ThermalCameraDevice::IRCameraDeviceFormat& camera_;
    ColorBarModel colorBar_;
    bool haveFrame_ = false;
    float unitScale_ = 1.0f, unitOffset_ = 0.0f;
    LiveFrame frame_;
};

}  // namespace ircam
