// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/live_camera.h"

#include <cmath>

#include <RMH_FrameBufferLimits.h>
#include <RMH_SupportedIRCameras_Resources.h>

#include "ircam/cameras.h"

namespace ircam {

namespace {

unsigned int legacyMetadataSize(std::uint32_t width, std::uint32_t height) {
    // round((float)FrameHeight - (float)FrameWidth / (float)_FixedThermalCameraFrame_AspectRatio_Pool_N), the same
    // ratio for every pool
    return static_cast<unsigned int>(std::round(static_cast<float>(height) - static_cast<float>(width) /
                                                static_cast<float>(_FixedThermalCameraFrame_AspectRatio_Pool_4)));
}

}  // namespace

std::optional<std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat>> setupLiveCamera(int cameraIndex, std::uint32_t frameWidth,
                                                                                          std::uint32_t frameHeight,
                                                                                          std::string* error) {
    const auto model = camera(cameraIndex);
    if (!model || model->isAnalysisMode()) {
        if (error) *error = "Error: Could Not Connect To The Selected Thermal Camera!";
        return std::nullopt;
    }
    auto cam = std::make_unique<ThermalCameraDevice::IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = static_cast<unsigned short>(model->pool);
    cam->SellectedCameraIndex = static_cast<unsigned int>(cameraIndex);
    cam->FrameRate = model->frameRate;
    cam->FrameWidth = frameWidth;
    cam->FrameHeight = frameHeight;
    if (model->pool == _SupportedThermalCameras_Pool_6) {
        cam->FrameWidth = _SupporteredeThermalCameraPool6_SensorWidthWithThermalData;
        cam->FrameHeight = _SupporteredeThermalCameraPool6_SensorHeightWithThermalData;
    }
    if (!RMH_FrameBuffer_IsFrameSizeSupported(cam->FrameWidth, cam->FrameHeight)) {
        if (error)
            *error = "Error: The Selected Camera's Video Format Is Not Supported (" + std::to_string(cam->FrameWidth) + " x " +
                     std::to_string(cam->FrameHeight) + ")!";
        return std::nullopt;
    }
    cam->FrameMetadataSize = legacyMetadataSize(cam->FrameWidth, cam->FrameHeight);
    RMH_IRThermalCamera_InitIRCameraConstants(cam.get(), cam->ThermalCameraSupportPool);

    switch (model->pool) {
        case _SupportedThermalCameras_Pool_1:
            cam->FrameWidthPixelOffset = _SupporteredeThermalCameraPool1_FrameWidthPixelOffset;
            cam->FrameHeightPixelOffset = _SupporteredeThermalCameraPool1_FrameHeightPixelOffset;
            break;
        case _SupportedThermalCameras_Pool_2:
            cam->FrameWidthPixelOffset = _SupporteredeThermalCameraPool2_FrameWidthPixelOffset;
            cam->FrameHeightPixelOffset = _SupporteredeThermalCameraPool2_FrameHeightPixelOffset;
            break;
        case _SupportedThermalCameras_Pool_3:
            cam->FrameWidthPixelOffset = _SupporteredeThermalCameraPool3_FrameWidthPixelOffset;
            cam->FrameHeightPixelOffset = _SupporteredeThermalCameraPool3_FrameHeightPixelOffset;
            break;
        case _SupportedThermalCameras_Pool_4:
        case _SupportedThermalCameras_Pool_5:  // the P3 goes through the pool 4 connection events
            cam->FrameWidthPixelOffset = _SupporteredeThermalCameraPool4_FrameWidthPixelOffset;
            cam->FrameHeightPixelOffset = _SupporteredeThermalCameraPool4_FrameHeightPixelOffset;
            if (model->pool == _SupportedThermalCameras_Pool_5) cam->FrameWidthPixelOffset = 6;
            break;
        case _SupportedThermalCameras_Pool_6:
            cam->FrameWidthPixelOffset = _SupporteredeThermalCameraPool6_FrameWidthPixelOffset;
            cam->FrameHeightPixelOffset = _SupporteredeThermalCameraPool6_FrameHeightPixelOffset;
            break;
        default:
            break;
    }

    cam->TemperatureCorrectionSetting = static_cast<float>(_IRThermalCameraDefault_TemperatureCorrectionValue);
    cam->AmbientTemperatureSetting = static_cast<float>(_IRThermalCameraDefault_AmbientTemperatureValue);
    cam->ReflectedTemperatureSetting = static_cast<float>(_IRThermalCameraDefault_ReflectedTemperatureValue);
    cam->HumiditySetting = static_cast<float>(_IRThermalCameraDefault_SurroundingHumidityValue);
    cam->EmissivitySetting = static_cast<float>(_IRThermalCameraDefault_ObjectEmissivityValue);
    cam->DistanceSetting = static_cast<float>(_IRThermalCameraDefault_ObjectDistanceValue);
    return cam;
}

}  // namespace ircam
