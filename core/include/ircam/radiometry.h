// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The radiometric temperature model (handover §6.1-6.5, ADR-045): the standard thermography measurement equation in
// the radiance domain, with in-band radiance from Planck's law integrated over the camera's band (8-14 um by default)
// and the FLIR two-term atmosphere with the distance as a float (fixes docs/DEFECTS.md D1, D2 and D10 for the cameras
// that send firmware temperatures: pools 2, 4 and 5, the P2 among them).
//
//   W_tot = e*tau*W(T_obj) + (1-e)*tau*W(T_refl) + (1-tau)*W(T_atm)
//   T_obj = W^-1( [W_tot - (1-e)*tau*W(T_refl) - (1-tau)*W(T_atm)] / (e*tau) )
//
// The firmware's own temperature is taken as an apparent temperature for e = 1, tau = 1 (handover §6.3, to verify at
// HC-3); a firmware that assumed its own emissivity e0 and reflected temperature is undone first.
#pragma once

#include <optional>
#include <vector>

namespace ircam::radiometry {

// In-band radiance W(T) in W / (m^2 sr), tabulated every 0.05 K from 100 K to 1600 K and linearly interpolated; the
// inverse interpolates the same table, so W -> T -> W round trips exactly. Outside the table both clamp to its ends.
class BandRadiance {
public:
    explicit BandRadiance(double lowMicrometres = 8.0, double highMicrometres = 14.0);
    double radiance(double kelvin) const;
    double kelvin(double radiance) const;
    static constexpr double kMinKelvin = 100.0, kMaxKelvin = 1600.0, kStepKelvin = 0.05;

private:
    std::vector<double> w_;
};
const BandRadiance& defaultBand();  // 8-14 um, built once (thread-safe)

// Planck's spectral radiance L(lambda, T) integrated over [low, high] micrometres (composite Simpson, 240 panels).
double integratedPlanck(double kelvin, double lowMicrometres, double highMicrometres);

// The FLIR atmosphere (handover §6.5): water vapour content from relative humidity (0..1) and the air temperature,
// and the transmission over distanceMetres, clamped to (0, 1].
double waterVapour(double humidity, double airCelsius);
double transmission(double humidity, double airCelsius, double distanceMetres);

struct Scene {
    double emissivity = 0.98;
    double reflectedC = 25.1;
    double ambientC = 25.1;   // the air (atmosphere) temperature
    double humidity = 0.45;   // 0..1
    double distanceMetres = 1.0;
    double firmwareEmissivity = 1.0;  // what the camera's firmware assumed (1: apparent temperatures)
    double firmwareReflectedC = 25.1;
};

// The object temperature for a firmware (apparent) temperature, both in kelvin.
double objectKelvin(const BandRadiance& band, const Scene& scene, double firmwareKelvin);
// The inverse: the firmware temperature a camera would report for an object at objectKelvin (for tests and synthetic
// scenes).
double firmwareKelvin(const BandRadiance& band, const Scene& scene, double objectKelvin);

// The camera checked against a thermometer (ADR-051): what its own (apparent, firmware) temperature is corrected by
// before the emissivity and the air are, in deg C: corrected = gain * apparent + offset. A property of the camera, not of
// what was looked at: a check on a mug also corrects a wall of another emissivity.
struct ApparentCorrection {
    double gain = 1.0, offset = 0.0;
    double kelvin(double apparentKelvin) const { return gain * (apparentKelvin - 273.15) + offset + 273.15; }
    bool none() const { return gain == 1.0 && offset == 0.0; }
    bool operator==(const ApparentCorrection&) const = default;
};

struct ReferencePoint {
    double apparentC = 0;  // what the camera gave
    double shouldBeC = 0;  // what it would have given without an error (firmwareKelvin of the thermometer's temperature)
};

// One point, or several within kGainSpread: the mean difference as an offset. Further apart: the least-squares line. The
// limits are far beyond a working camera's error; past them something else is wrong (the emissivity, the aim), and
// there is none.
constexpr double kGainSpread = 15.0, kLargestError = 15.0, kLargestGain = 0.10;
std::optional<ApparentCorrection> fitCorrection(const std::vector<ReferencePoint>& points);

}  // namespace ircam::radiometry
