# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Reference implementation of the physical temperature model (ADR-045, handover §6.1-6.5), independent of the C++.

Band radiance comes from the series form of Planck's integral (sum over n of e^-nx (x^3/n + 3x^2/n^2 + 6x/n^3 + 6/n^4)),
not from numerical integration, and its inverse from bisection on that function, not from a table: a mistake in either
implementation shows up as a disagreement (tests/port/test_radiometry_reference.py). Standard library only.
"""
import math

H = 6.62607015e-34
C = 299792458.0
K = 1.380649e-23
C1 = 2.0 * H * C * C
C2 = H * C / K


def _below(wavelength_m, kelvin):
    """Radiance (W / m^2 sr) at wavelengths from 0 to wavelength_m."""
    x = C2 / (wavelength_m * kelvin)
    total = 0.0
    for n in range(1, 400):
        term = math.exp(-n * x) * (x ** 3 / n + 3 * x * x / n ** 2 + 6 * x / n ** 3 + 6 / n ** 4)
        total += term
        if term < 1e-18 * total:
            break
    return C1 * (kelvin / C2) ** 4 * total


def band_radiance(kelvin, low_um=8.0, high_um=14.0):
    return _below(high_um * 1e-6, kelvin) - _below(low_um * 1e-6, kelvin)


def band_kelvin(radiance, low_um=8.0, high_um=14.0):
    lo, hi = 100.0, 1600.0
    if radiance <= band_radiance(lo, low_um, high_um):
        return lo
    if radiance >= band_radiance(hi, low_um, high_um):
        return hi
    for _ in range(80):
        mid = 0.5 * (lo + hi)
        if band_radiance(mid, low_um, high_um) < radiance:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def transmission(humidity, air_c, distance_m):
    h2o = humidity * math.exp(1.5587 + 0.06939 * air_c - 0.00027816 * air_c ** 2 + 0.00000068455 * air_c ** 3)
    d = math.sqrt(max(0.0, distance_m))
    tau = 1.9 * math.exp(-d * (0.006569 - 0.002276 * math.sqrt(h2o))) - 0.9 * math.exp(-d * (0.01262 - 0.00667 * math.sqrt(h2o)))
    return min(max(tau, 1e-6), 1.0)


def object_celsius(raw, emissivity, reflected_c, ambient_c, humidity, distance_m):
    """A P2 raw value (kelvin x 64, the firmware's apparent temperature) to the object temperature in degC."""
    tau = transmission(humidity, ambient_c, distance_m)
    measured = band_radiance(raw / 64.0)
    obj = (measured - (1 - emissivity) * tau * band_radiance(reflected_c + 273.15)
           - (1 - tau) * band_radiance(ambient_c + 273.15)) / (emissivity * tau)
    return band_kelvin(obj) - 273.15
