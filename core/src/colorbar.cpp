// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/colorbar.h"

#include "ircam/text_format.h"

namespace ircam {
namespace {

// (unsigned int)(x * 1000.0) for the "MAX"/"MIN" tag comparison. A negative value makes the legacy cast undefined
// behaviour; MSVC x64 converts through a 64-bit integer and keeps the low 32 bits, which this reproduces (D27).
unsigned int legacyMilliUnits(float x) {
    return static_cast<unsigned int>(static_cast<long long>(static_cast<double>(x) * 1000.0));
}

}  // namespace

ColorBarModel::ColorBarModel() {
    tagY_[kMaxTag] = kPadding;
    tagY_[kMinTag] = kPixelHeight + kPadding;
}

void ColorBarModel::setRange(float maxTemperature, float minTemperature) {
    const RangeFlags f = flags_;
    if (f.manual && !f.manualHigh && !f.manualLow) {
        maxRange_ = maxTemperature + maxOffset_;
        minRange_ = minTemperature + minOffset_;
    } else if (!f.manual && f.manualHigh && !f.manualLow) {
        maxRange_ = maxTemperature + maxOffset_;
        minRange_ = minTemperature;
    } else if (!f.manual && !f.manualHigh && f.manualLow) {
        maxRange_ = maxTemperature;
        minRange_ = minTemperature + minOffset_;
    } else {
        maxRange_ = maxTemperature;
        minRange_ = minTemperature;
    }
    if (maxRange_ <= minRange_) maxRange_ = minRange_;
    if (minRange_ >= maxRange_) minRange_ = maxRange_;
}

void ColorBarModel::resetOffsets() {
    maxOffset_ = 0.0f;
    minOffset_ = 0.0f;
}

void ColorBarModel::wheel(int delta, double textureY) {
    const float panelHeight = kPixelHeight + (kPadding * 2.0f);
    const float middle = panelHeight / 2.0f;
    const bool negative = !(delta > 0);
    const float polarity = negative ? -wheelStep_ : wheelStep_;
    if (textureY > middle) {
        if (!negative) {
            if (minRange_ < maxRange_) minOffset_ = minOffset_ + polarity;
            else minRange_ = maxRange_;
        } else {
            minOffset_ = minOffset_ + polarity;
        }
    } else {
        if (negative) {
            if (maxRange_ > minRange_) maxOffset_ = maxOffset_ + polarity;
            else maxRange_ = minRange_;
        } else {
            maxOffset_ = maxOffset_ + polarity;
        }
    }
}

void ColorBarModel::mouseDown(double textureX, double textureY) {
    clicked_ = true;
    if (!tagMoveEnabled_) return;
    selectedTag_ = 0;
    const double x0 = kTagX0 - kTagX0Offset;
    for (int i = 0; i < 3; i++) {  // includes the undrawn index 0, as the legacy loop does
        const bool inside = textureX >= x0 - kTagArrowLength - kTagLength && textureX <= x0 &&
                            textureY >= tagY_[static_cast<std::size_t>(i)] - (kTagHeight / 2.0) &&
                            textureY <= tagY_[static_cast<std::size_t>(i)] + (kTagHeight / 2.0);
        if (inside) {
            tagMoving_ = true;
            selectedTag_ = i;
            break;
        }
    }
    clickOffset_ = textureY - tagY_[static_cast<std::size_t>(selectedTag_)];
}

void ColorBarModel::mouseMove(double /*textureX*/, double textureY) {
    textureY = textureY - clickOffset_;
    if (!clicked_ || !tagMoveEnabled_) return;
    double& sel = tagY_[static_cast<std::size_t>(selectedTag_)];
    if (tagMoving_) sel = textureY;
    if (sel <= kPadding) sel = kPadding;
    if (sel >= kPixelHeight + kPadding) sel = kPixelHeight + kPadding;
    double& mx = tagY_[kMaxTag];
    double& mn = tagY_[kMinTag];
    if ((mx + (kTagHeight / 2) >= mn - (kTagHeight / 2)) && selectedTag_ == kMinTag) {
        mx = mn - kTagHeight;
        if (mx <= kPadding) {
            mx = kPadding;
            mn = kPadding + kTagHeight;
        }
    }
    if ((mn - (kTagHeight / 2) <= mx + (kTagHeight / 2)) && selectedTag_ == kMaxTag) {
        mn = mx + kTagHeight;
        if (mn >= kPixelHeight + kPadding) {
            mn = kPixelHeight + kPadding;
            mx = (kPixelHeight + kPadding) - kTagHeight;
        }
    }
}

void ColorBarModel::mouseUp() {
    clicked_ = false;
    tagMoving_ = false;
}

ColorBarModel::TagPositions ColorBarModel::tagPositions() const {
    // GLfloat = (GLdouble - GLfloat) * (GLfloat / GLfloat): computed in double, stored as float.
    TagPositions t;
    t.maximum = static_cast<float>((tagY_[kMaxTag] - kPadding) * (kPaletteResolution / kPixelHeight));
    t.minimum = static_cast<float>((tagY_[kMinTag] - kPadding) * (kPaletteResolution / kPixelHeight));
    return t;
}

ColorBarModel::Labels ColorBarModel::labels(unsigned minorTicks, std::string_view unit) const {
    Labels out;
    const unsigned char ticks = static_cast<unsigned char>(minorTicks + 2);  // NmbOfColorBarTicks (unsigned char)
    const TagPositions tags = tagPositions();
    const float difference = maxRange_ - minRange_;
    const float step = difference / static_cast<float>(ticks - 1);
    const float maxTag = maxRange_ - ((difference / kPaletteResolution) * tags.maximum);
    const float minTag = maxRange_ - ((difference / kPaletteResolution) * tags.minimum);
    const std::string u(unit);
    out.ticks.push_back(formatDotNetSingleFixed(maxRange_, 2) + " " + u);
    float tick = maxRange_;
    for (unsigned char i = 0; i < ticks - 2; i++) {
        tick = tick - step;
        out.ticks.push_back(formatDotNetSingleFixed(tick, 1) + " " + u);
    }
    out.ticks.push_back(formatDotNetSingleFixed(minRange_, 2) + " " + u);
    out.maxTag = legacyMilliUnits(maxTag) == legacyMilliUnits(maxRange_) ? "MAX" : formatDotNetSingleFixed(maxTag, 1) + u;
    out.minTag = legacyMilliUnits(minTag) == legacyMilliUnits(minRange_) ? "MIN" : formatDotNetSingleFixed(minTag, 1) + u;
    return out;
}

float ColorBarModel::arrowY(float temperature) const {
    const float scale = ((kPixelHeight + kPadding) - kPadding) / (minRange_ - maxRange_);
    const float offset = -maxRange_ * scale + kPadding;
    return scale * temperature + offset;
}

}  // namespace ircam
