// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/radiometry.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace ircam::radiometry {

namespace {
constexpr double kH = 6.62607015e-34;   // Planck constant, J s
constexpr double kC = 299792458.0;      // speed of light, m / s
constexpr double kK = 1.380649e-23;     // Boltzmann constant, J / K
constexpr double kC1 = 2.0 * kH * kC * kC;  // W m^2 / sr
constexpr double kC2 = kH * kC / kK;        // m K

double planck(double metres, double kelvin) {
    const double x = kC2 / (metres * kelvin);
    const double m2 = metres * metres;
    return kC1 / (m2 * m2 * metres * std::expm1(x));
}
}  // namespace

double integratedPlanck(double kelvin, double lowMicrometres, double highMicrometres) {
    constexpr int kPanels = 240;  // even; the integrand is smooth, so this is exact to about 1e-10 relative
    const double a = lowMicrometres * 1e-6, b = highMicrometres * 1e-6, h = (b - a) / kPanels;
    double sum = planck(a, kelvin) + planck(b, kelvin);
    for (int i = 1; i < kPanels; i++) sum += planck(a + i * h, kelvin) * (i % 2 ? 4.0 : 2.0);
    return sum * h / 3.0;
}

BandRadiance::BandRadiance(double low, double high) {
    const auto n = static_cast<std::size_t>(std::lround((kMaxKelvin - kMinKelvin) / kStepKelvin)) + 1;
    w_.resize(n);
    for (std::size_t i = 0; i < n; i++) w_[i] = integratedPlanck(kMinKelvin + double(i) * kStepKelvin, low, high);
}

double BandRadiance::radiance(double kelvin) const {
    if (!(kelvin > kMinKelvin)) return w_.front();
    if (kelvin >= kMaxKelvin) return w_.back();
    const double x = (kelvin - kMinKelvin) / kStepKelvin;
    const auto i = std::min(static_cast<std::size_t>(x), w_.size() - 2);
    const double f = x - double(i);
    return w_[i] + (w_[i + 1] - w_[i]) * f;
}

double BandRadiance::kelvin(double radiance) const {
    if (!(radiance > w_.front())) return kMinKelvin;
    if (radiance >= w_.back()) return kMaxKelvin;
    const auto hi = static_cast<std::size_t>(std::upper_bound(w_.begin(), w_.end(), radiance) - w_.begin());
    const std::size_t i = hi - 1;
    const double f = (radiance - w_[i]) / (w_[hi] - w_[i]);
    return kMinKelvin + (double(i) + f) * kStepKelvin;
}

const BandRadiance& defaultBand() {
    static const BandRadiance band;
    return band;
}

double waterVapour(double humidity, double t) {
    return humidity * std::exp(1.5587 + 0.06939 * t - 0.00027816 * t * t + 0.00000068455 * t * t * t);
}

double transmission(double humidity, double airCelsius, double distanceMetres) {
    constexpr double X = 1.9, a1 = 0.006569, a2 = 0.01262, b1 = -0.002276, b2 = -0.00667;
    const double d = std::sqrt(std::max(0.0, distanceMetres));
    const double h = std::sqrt(std::max(0.0, waterVapour(humidity, airCelsius)));
    const double tau = X * std::exp(-d * (a1 + b1 * h)) + (1.0 - X) * std::exp(-d * (a2 + b2 * h));
    if (!(tau > 1e-6)) return 1e-6;
    return std::min(tau, 1.0);
}

namespace {
double clampUnit(double e) { return std::clamp(std::isfinite(e) ? e : 1.0, 1e-3, 1.0); }
}  // namespace

double objectKelvin(const BandRadiance& band, const Scene& s, double firmwareK) {
    const double e0 = clampUnit(s.firmwareEmissivity), e = clampUnit(s.emissivity);
    const double tau = transmission(s.humidity, s.ambientC, s.distanceMetres);
    const double measured = e0 * band.radiance(firmwareK) + (1.0 - e0) * band.radiance(s.firmwareReflectedC + 273.15);
    const double object = (measured - (1.0 - e) * tau * band.radiance(s.reflectedC + 273.15) -
                           (1.0 - tau) * band.radiance(s.ambientC + 273.15)) / (e * tau);
    return band.kelvin(object);
}

double firmwareKelvin(const BandRadiance& band, const Scene& s, double objectK) {
    const double e0 = clampUnit(s.firmwareEmissivity), e = clampUnit(s.emissivity);
    const double tau = transmission(s.humidity, s.ambientC, s.distanceMetres);
    const double total = e * tau * band.radiance(objectK) + (1.0 - e) * tau * band.radiance(s.reflectedC + 273.15) +
                         (1.0 - tau) * band.radiance(s.ambientC + 273.15);
    return band.kelvin((total - (1.0 - e0) * band.radiance(s.firmwareReflectedC + 273.15)) / e0);
}

std::optional<ApparentCorrection> fitCorrection(const std::vector<ReferencePoint>& points) {
    if (points.empty()) return ApparentCorrection{};
    double mx = 0, my = 0, low = points.front().apparentC, high = low;
    for (const ReferencePoint& p : points) {
        if (!std::isfinite(p.apparentC) || !std::isfinite(p.shouldBeC) || std::fabs(p.shouldBeC - p.apparentC) > kLargestError) return std::nullopt;
        mx += p.apparentC;
        my += p.shouldBeC;
        low = std::min(low, p.apparentC);
        high = std::max(high, p.apparentC);
    }
    mx /= double(points.size());
    my /= double(points.size());
    ApparentCorrection c;
    if (high - low >= kGainSpread) {
        double xx = 0, xy = 0;
        for (const ReferencePoint& p : points) {
            xx += (p.apparentC - mx) * (p.apparentC - mx);
            xy += (p.apparentC - mx) * (p.shouldBeC - my);
        }
        c.gain = xy / xx;
        if (std::fabs(c.gain - 1.0) > kLargestGain) return std::nullopt;
    }
    c.offset = my - c.gain * mx;
    return c;
}

}  // namespace ircam::radiometry
