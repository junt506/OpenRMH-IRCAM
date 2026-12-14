// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The colour bar's behaviour from the author's OpenGLColorBar (src/RMH_OpenGL_ColorBar.h), without the drawing: the
// displayed temperature range (automatic or manual, with mouse-wheel offsets), the two movable max/min tags, the tick
// and tag labels, and where the frame's max/min/centre arrows sit. The range it reports is what the live view's AGC
// maps onto the palette in manual mode, so it is ported exactly: GLfloat arithmetic stays float, tag positions double
// (GLdouble), and label text uses .NET Single formatting. Coordinates are the widget's texture units: the palette spans
// y = kPadding (top, maximum) to kPadding + kPixelHeight (bottom, minimum).
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace ircam {

class ColorBarModel {
public:
    static constexpr float kPixelHeight = 256.0f;          // ColorBarPixelHeight
    static constexpr float kPadding = 8.0f;                // ColorBarPanelTexturePadding
    static constexpr float kPaletteResolution = 16384.0f;  // ColorBarPaletteResolution
    static constexpr float kTagX0 = 9.0f, kTagX0Offset = 1.0f, kTagArrowLength = 2.0f, kTagHeight = 8.0f, kTagLength = 6.0f;
    static constexpr int kMaxTag = 1, kMinTag = 2;         // MaxTagID / MinTagID; index 0 exists but is never drawn

    // BarManualRangeFlag / BarManualHighRangeFlag / BarManualLowRangeFlag, as the GUI passes them to RenderColorBar.
    // Exactly one set selects that mode; any other combination behaves as automatic.
    struct RangeFlags {
        bool manual = false, manualHigh = false, manualLow = false;
    };

    ColorBarModel();

    void setRangeFlags(RangeFlags flags) { flags_ = flags; }
    RangeFlags rangeFlags() const { return flags_; }

    // RMH_OpenGL_SetColorBarMaxMinRangeTemperature: the range shown, offsets applied per mode, max never below min.
    void setRange(float maxTemperature, float minTemperature);
    float maxRange() const { return maxRange_; }  // RMH_OpenGL_ReadColorBarRangeMaxMinValues
    float minRange() const { return minRange_; }
    void resetOffsets();                            // RMH_OpenGL_ResetColorbarMaxMinRangeOffsetValues
    float maxOffset() const { return maxOffset_; }
    float minOffset() const { return minOffset_; }

    void setWheelStep(float step) { wheelStep_ = step; }  // RMH_OpenGL_SetMouseWheelTempOffsetStepSize (default 1)
    float wheelStep() const { return wheelStep_; }
    // TexturePanel_MouseWheel: positive delta = wheel up; textureY in texture units. The upper half moves the maximum
    // offset, the lower half the minimum; the new offsets apply at the next setRange().
    void wheel(int delta, double textureY);

    // Tags (RMH_OpenGL_HandleTagMouseDownEvents / MoveEvents / TexturePanel_MouseUp).
    void setTagMoveEnabled(bool enabled) { tagMoveEnabled_ = enabled; }
    void mouseDown(double textureX, double textureY);
    void mouseMove(double textureX, double textureY);
    void mouseUp();
    double tagY(int id) const { return tagY_.at(static_cast<std::size_t>(id)); }
    bool tagBeingMoved() const { return tagMoving_; }

    // RMH_OpenGL_ReadColorBarTagsPositions: the tags as palette indices 0..16384 from the top.
    struct TagPositions {
        float maximum = 0.0f, minimum = 0.0f;
    };
    TagPositions tagPositions() const;

    // RMH_OpenGL_FormatColorBarTickAndTagLabelStrings with minorTicks + 2 ticks (top and bottom "F2", the rest "F1",
    // "<value> <unit>"), and the tag labels ("F1" + unit, or "MAX"/"MIN" when a tag sits at its end of the range).
    struct Labels {
        std::vector<std::string> ticks;
        std::string maxTag, minTag;
    };
    Labels labels(unsigned minorTicks, std::string_view unit) const;

    // RMH_OpenGL_UpdateColorBarMaxMinCenterTempArrowsPos: the y position of a temperature on the bar (may be outside it).
    float arrowY(float temperature) const;

private:
    RangeFlags flags_;
    float maxRange_ = 0.0f, minRange_ = 0.0f;
    float maxOffset_ = 0.0f, minOffset_ = 0.0f;
    float wheelStep_ = 1.0f;
    bool tagMoveEnabled_ = true;
    bool clicked_ = false, tagMoving_ = false;
    int selectedTag_ = 0;
    double clickOffset_ = 0.0;
    std::array<double, 3> tagY_{};
};

}  // namespace ircam
