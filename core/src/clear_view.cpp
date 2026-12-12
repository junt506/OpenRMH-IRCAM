// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/clear_view.h"

#include <algorithm>
#include <cmath>

namespace ircam {
namespace {

constexpr double kSigmaFloor = 1.0;
constexpr double kSigmaSmoothing = 0.3;        // weight of the new frame's estimate
constexpr double kMadToSigma = 1.4826;         // median absolute deviation -> standard deviation (normal noise)
constexpr float kMinTemporalWeight = 0.1f;     // still areas: about ten frames
constexpr float kNoiseZone = 1.5f;             // changes up to this many noise levels are averaged fully
constexpr float kMotionSigmas = 4.0f;          // a change this large replaces at once
constexpr int kRadius = 2;                     // 5 x 5 windows
constexpr double kSpatialSigma = 1.2;          // pixels
constexpr double kRangeSigmas = 2.0;           // bilateral range, in noise levels
constexpr double kDetailGain = 0.6;            // extra gain of cored detail
constexpr double kCoringLow = 1.5, kCoringHigh = 3.0, kDetailCap = 3.0;  // in noise levels
constexpr int kLutSize = 1024;

// Immerkaer's Laplacian N = [1 -2 1; -2 4 -2; 1 -2 1] (1996), in the robust form: for Gaussian noise the response
// I * N has standard deviation 6 sigma, so sigma = median |I * N| / (0.6745 x 6). The median ignores the sparse
// responses of real edges, which the original mean form counts as noise. Every second row.
double estimateNoise(const std::uint16_t* f, std::uint32_t w, std::uint32_t h, std::vector<float>& scratch) {
    scratch.clear();
    for (std::uint32_t y = 1; y + 1 < h; y += 2) {
        const std::uint16_t* a = f + std::size_t(y - 1) * w;
        const std::uint16_t* b = f + std::size_t(y) * w;
        const std::uint16_t* c = f + std::size_t(y + 1) * w;
        for (std::uint32_t x = 1; x + 1 < w; x++) {
            const int v = a[x - 1] - 2 * a[x] + a[x + 1] - 2 * b[x - 1] + 4 * b[x] - 2 * b[x + 1] + c[x - 1] - 2 * c[x] + c[x + 1];
            scratch.push_back(float(std::abs(v)));
        }
    }
    if (scratch.empty()) return 0.0;
    std::nth_element(scratch.begin(), scratch.begin() + std::ptrdiff_t(scratch.size() / 2), scratch.end());
    return double(scratch[scratch.size() / 2]) / (0.6745 * 6.0);
}

// The values' quantisation step (the P2's raw values move in steps of 4): the gcd of the differences between a
// sample of values and the smallest one, capped at 8 (larger "steps" are the scene's own levels). 1 for continuous
// data.
int quantisationStep(const std::uint16_t* f, std::size_t n) {
    std::uint16_t lo = 65535;
    for (std::size_t i = 0; i < n; i += 5) lo = std::min(lo, f[i]);
    int g = 0;
    for (std::size_t i = 0; i < n && g != 1; i += 5) {
        int a = f[i] - lo, b = g;
        while (b) { const int t = a % b; a = b; b = t; }
        g = a;
    }
    return std::clamp(g, 1, 8);
}

double smoothstep(double e0, double e1, double x) {
    const double t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

}  // namespace

void ClearView::reset() {
    have_ = false;
    sigma_ = 0.0;
}

void ClearView::apply(std::span<std::uint16_t> field, std::uint32_t width, std::uint32_t height, std::uint16_t maxValue) {
    if (width < 3 || height < 3 || field.size() < std::size_t(width) * height) return;
    const std::size_t n = std::size_t(width) * height;
    const int W = int(width), H = int(height);

    // 1. Noise level.
    const double frameSigma = estimateNoise(field.data(), width, height, sample_);
    if (!have_ || width != w_ || height != h_) {
        w_ = width;
        h_ = height;
        acc_.assign(n, 0.0f);
        for (std::size_t i = 0; i < n; i++) acc_[i] = float(field[i]);
        sigma_ = std::max(frameSigma, kSigmaFloor);
        have_ = true;
    } else {
        // Frame-to-frame noise: the median |new - average| over every 7th pixel (moving pixels are a minority).
        sample_.clear();
        for (std::size_t i = 0; i < n; i += 7) sample_.push_back(std::fabs(float(field[i]) - acc_[i]));
        std::nth_element(sample_.begin(), sample_.begin() + std::ptrdiff_t(sample_.size() / 2), sample_.end());
        const double step0 = quantisationStep(field.data(), n);
        // Capped, so a moving camera (every pixel changing) does not read as noise and smear the picture.
        const double temporalSigma = std::min(kMadToSigma * double(sample_[sample_.size() / 2]), 2.0 * std::max(frameSigma, step0));
        const double now = std::max(frameSigma, temporalSigma);
        sigma_ = std::max((1.0 - kSigmaSmoothing) * sigma_ + kSigmaSmoothing * now, kSigmaFloor);
        // 2. Motion-adaptive temporal average. Changes within the noise (at least a quantisation step: the P2's raw
        // values toggle by 4) are averaged fully; the weight then ramps to replacing the pixel at kMotionSigmas, so a
        // moving thing leaves no trail.
        const float scale = float(std::max(sigma_, step0));
        const float zone = kNoiseZone * scale, ramp = (kMotionSigmas - kNoiseZone) * scale;
        for (std::size_t i = 0; i < n; i++) {
            const float d = float(field[i]) - acc_[i];
            const float t = std::clamp((std::fabs(d) - zone) / ramp, 0.0f, 1.0f);
            const float a = kMinTemporalWeight + (1.0f - kMinTemporalWeight) * t;
            acc_[i] += a * d;
        }
    }

    // 3. Bilateral 5 x 5: spatial Gaussian, range Gaussian from a table over 0 .. 4 range sigmas.
    const double rangeSigma = kRangeSigmas * sigma_;
    const double lutSpan = 4.0 * rangeSigma;
    rangeLut_.resize(kLutSize + 1);
    for (int i = 0; i <= kLutSize; i++) {
        const double d = lutSpan * i / kLutSize;
        rangeLut_[std::size_t(i)] = float(std::exp(-(d * d) / (2.0 * rangeSigma * rangeSigma)));
    }
    float spatial[2 * kRadius + 1][2 * kRadius + 1];
    for (int dy = -kRadius; dy <= kRadius; dy++)
        for (int dx = -kRadius; dx <= kRadius; dx++)
            spatial[dy + kRadius][dx + kRadius] = float(std::exp(-(dx * dx + dy * dy) / (2.0 * kSpatialSigma * kSpatialSigma)));
    const float lutScale = float(kLutSize / lutSpan);
    filtered_.resize(n);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const float c = acc_[std::size_t(y) * width + x];
            float sum = 0.0f, wsum = 0.0f;
            for (int dy = -kRadius; dy <= kRadius; dy++) {
                const int yy = std::clamp(y + dy, 0, H - 1);
                const float* row = acc_.data() + std::size_t(yy) * width;
                for (int dx = -kRadius; dx <= kRadius; dx++) {
                    const float v = row[std::clamp(x + dx, 0, W - 1)];
                    const int bin = std::min(int(std::fabs(v - c) * lutScale), kLutSize);
                    const float wgt = spatial[dy + kRadius][dx + kRadius] * rangeLut_[std::size_t(bin)];
                    sum += wgt * v;
                    wsum += wgt;
                }
            }
            filtered_[std::size_t(y) * width + x] = sum / wsum;
        }
    }

    // 4. Detail: base = 5 x 5 box mean (separable), detail = filtered - base, lifted above the noise floor.
    rows_.resize(n);
    base_.resize(n);
    const float boxArea = float((2 * kRadius + 1) * (2 * kRadius + 1));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float s = 0.0f;
            for (int dx = -kRadius; dx <= kRadius; dx++) s += filtered_[std::size_t(y) * width + std::clamp(x + dx, 0, W - 1)];
            rows_[std::size_t(y) * width + x] = s;
        }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float s = 0.0f;
            for (int dy = -kRadius; dy <= kRadius; dy++) s += rows_[std::size_t(std::clamp(y + dy, 0, H - 1)) * width + x];
            base_[std::size_t(y) * width + x] = s / boxArea;
        }
    const double low = kCoringLow * sigma_, high = kCoringHigh * sigma_, cap = kDetailCap * sigma_;
    for (std::size_t i = 0; i < n; i++) {
        const double detail = double(filtered_[i]) - double(base_[i]);
        const double extra = std::clamp(kDetailGain * smoothstep(low, high, std::fabs(detail)) * detail, -cap, cap);
        const double out = double(filtered_[i]) + extra;
        field[i] = static_cast<std::uint16_t>(std::lround(std::clamp(out, 0.0, double(maxValue))));
    }
}

}  // namespace ircam
