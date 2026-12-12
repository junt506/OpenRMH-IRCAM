// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// GPU palette mapping for the live view (handover §7, Phase 3; ADR-014). Input is the AGC'd 14-bit grayscale frame
// the legacy CPU path produces (RMH_ImageProcessing_LinearAutomaticGainControlRaw stays on the CPU: it is computed in
// double precision and truncated, which GLSL 3.3 cannot reproduce); the palette lookup, inversion and upscaling run in
// fragment shaders on integer textures, so the palette output is bit-exact to
// RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData. Display only: nothing here feeds a measurement (§8).
//
// Every call needs a current OpenGL 3.3 (core or compatibility) context: QOpenGLWidget::initializeGL/paintGL, or a
// QOffscreenSurface in tests.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ircam::render {

enum class Upscale {
    Nearest,   // pixel-peeping, and the bit-exact path
    Bilinear,  // interpolates the grayscale field, then maps the palette (no colour fringes, §8.2)
    Bicubic,   // Catmull-Rom (a = -0.5), 4x4 taps; passes through the samples, reproduces linear ramps
    Lanczos3,  // windowed sinc, 6x6 taps; sharpest, may ring at edges (clamped to 0..16383)
};

class ThermalRenderer {
public:
    ThermalRenderer();
    ~ThermalRenderer();  // call release() while the context is current first
    ThermalRenderer(const ThermalRenderer&) = delete;
    ThermalRenderer& operator=(const ThermalRenderer&) = delete;

    bool initialize(std::string* error = nullptr);
    void release();
    bool initialized() const;

    bool setPalette(int index);  // legacy palette index 0..51
    int palette() const;         // the index last set with setPalette, -1 after setPaletteTable
    // Any 16384-entry table, e.g. the live view's formatted palette (LivePipeline): rgb[0..2] point to 16384 values.
    bool setPaletteTable(const unsigned short (*rgb)[16384]);

    // The dual-palette box (RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData): pixels of the box are
    // mapped through `rgb` (inverted with `invert`), the rest through the live palette. The box is defined on the
    // flattened pixel index as the legacy routine does: `width` consecutive pixels from y*W + x per row, for `height`
    // rows, so a box past the right edge continues at the start of the next row. width is clamped to the frame width;
    // a zero-width box at (0, 0) covers the whole frame, as the legacy index arithmetic does (D31).
    bool setDualPalette(const unsigned short (*rgb)[16384]);
    void setDualBox(bool enabled, unsigned x, unsigned y, unsigned width, unsigned height, bool invert);

    // What draw() and renderGray() show: the source window (u0, v0)..(u1, v1) of the frame, normalised with row 0 at
    // the top (default the whole frame), turned by a quarter-turn rotation in the legacy sense
    // (LiveViewRotationDegrees: 90 shows the image's top edge on the left, 180 upside down, 270 the top on the right;
    // anything else is 0). The view is W x H, or H x W at 90 / 270, for the caller to fit. renderExact ignores it.
    void setView(int rotationDegrees, float u0, float v0, float u1, float v1);

    // AGC'd frame, values 0..16383 (larger values are clamped, where the legacy code would read past its table).
    void uploadGray(const std::uint16_t* gray, std::uint32_t width, std::uint32_t height);
    std::uint32_t width() const;
    std::uint32_t height() const;

    // Draws the frame over the whole viewport of the currently bound framebuffer (normalised colour output).
    void draw(int viewportWidth, int viewportHeight, bool invert, Upscale upscale = Upscale::Nearest);
    // The same into the viewport rectangle (x, y) .. (x + width, y + height), y from the bottom as glViewport.
    void draw(int x, int y, int viewportWidth, int viewportHeight, bool invert, Upscale upscale = Upscale::Nearest);

    // Verification path: renders at native size into a 16-bit integer framebuffer and reads it back as RGB16, row 0
    // first; equal to RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData's output. Empty on failure.
    std::vector<std::uint16_t> renderExact(bool invert);

    // Verification path for the upscalers: the interpolated 14-bit index the display shader would look up, for a
    // viewport of the given size, row 0 at the top. Empty on failure.
    std::vector<std::uint16_t> renderGray(int viewportWidth, int viewportHeight, Upscale upscale);

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

}  // namespace ircam::render
