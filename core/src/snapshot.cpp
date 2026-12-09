// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/snapshot.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>

#include <RMH_FrameBufferLimits.h>
#include <RMH_SupportedIRCameras_Resources.h>

#include "stb_image.h"
#include "stb_image_write.h"

namespace ircam {
namespace {

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

std::uint32_t readBE32(const std::uint8_t* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]);
}

void appendBytes(void* context, void* data, int size) {
    auto* out = static_cast<std::vector<std::uint8_t>*>(context);
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    out->insert(out->end(), bytes, bytes + size);
}

std::size_t ceil4(std::size_t n) { return (n + 3) / 4 * 4; }

}  // namespace

std::optional<RgbImage> decodeRgbPng(std::span<const std::uint8_t> png, std::string* error) {
    static const std::uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    // Signature + IHDR chunk header + 13-byte IHDR body.
    if (png.size() < 8 + 8 + 13 || std::memcmp(png.data(), kSignature, 8) != 0 || std::memcmp(png.data() + 12, "IHDR", 4) != 0) {
        setError(error, "not a PNG file");
        return std::nullopt;
    }
    const std::uint8_t* ihdr = png.data() + 16;
    const std::uint32_t width = readBE32(ihdr), height = readBE32(ihdr + 4);
    const int bitDepth = ihdr[8], colourType = ihdr[9];
    // The legacy loader requires GUID_WICPixelFormat24bppBGR: 8-bit RGB, no alpha, no palette.
    if (bitDepth != 8 || colourType != 2) {
        setError(error, "PNG is not 24-bit RGB (bit depth " + std::to_string(bitDepth) + ", colour type " + std::to_string(colourType) + ")");
        return std::nullopt;
    }
    if (!RMH_FrameBuffer_IsFrameSizeSupported(width, height)) {
        setError(error, "frame " + std::to_string(width) + "x" + std::to_string(height) + " does not fit the frame buffers");
        return std::nullopt;
    }
    int w = 0, h = 0, comp = 0;
    stbi_uc* pixels = stbi_load_from_memory(png.data(), static_cast<int>(png.size()), &w, &h, &comp, 3);
    if (!pixels) {
        setError(error, std::string("PNG decode failed: ") + stbi_failure_reason());
        return std::nullopt;
    }
    RgbImage image;
    image.width = static_cast<std::uint32_t>(w);
    image.height = static_cast<std::uint32_t>(h);
    image.rgb.assign(pixels, pixels + std::size_t(w) * std::size_t(h) * 3);
    stbi_image_free(pixels);
    if (image.width != width || image.height != height) {
        setError(error, "PNG header and image data disagree on the size");
        return std::nullopt;
    }
    return image;
}

std::vector<std::uint8_t> encodeRgbPng(const RgbImage& image) {
    std::vector<std::uint8_t> out;
    if (image.rgb.size() != std::size_t(image.width) * image.height * 3) return out;
    stbi_write_png_to_func(appendBytes, &out, static_cast<int>(image.width), static_cast<int>(image.height), 3,
                           image.rgb.data(), static_cast<int>(image.width * 3));
    return out;
}

std::string rawSnapshotFileName(const std::tm& t, int milliseconds) {
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "SnapShotRAW_%02d%02d%02d%03d%02d%02d%04d.png", t.tm_hour, t.tm_min, t.tm_sec,
                  std::clamp(milliseconds, 0, 999), t.tm_mday, t.tm_mon + 1, t.tm_year + 1900);
    return buffer;
}

bool hasLegacySnapshotExtension(const std::string& path) {
    const auto dot = path.find_last_of('.');
    return dot != std::string::npos && path.substr(dot + 1) == "png";
}

RAWFileIDFormat readRawMetadata(std::span<const std::uint8_t> frame, std::uint32_t width, std::uint32_t height) {
    const std::size_t line = std::size_t(width) * 3;
    std::vector<std::uint8_t> row(line + 4, 0);  // the reader reads at most 3 bytes past the row
    if (height > 0 && frame.size() >= line * height)
        std::copy_n(frame.begin() + std::ptrdiff_t(line * (height - 1)), line, row.begin());
    return RMH_AnalysisMode_ReadRAWMetaData(width, 1, row.data());
}

std::optional<SnapshotAnalysis> openSnapshotAnalysis(const RgbImage& image, std::string* error, unsigned char rangeFlag) {
    if (image.width == 0 || image.height == 0 || image.rgb.size() != std::size_t(image.width) * image.height * 3) {
        setError(error, "empty or inconsistent image");
        return std::nullopt;
    }
    return openRawAnalysis(std::vector<std::uint8_t>(image.rgb.begin(), image.rgb.end()), image.width, image.height,
                           1.0,  // Frame Rate Er 1 i SnapShot Analysis Mode
                           RawAnalysisSource::Snapshot, error, rangeFlag);
}

std::optional<SnapshotAnalysis> openRawAnalysis(std::vector<std::uint8_t> frame, std::uint32_t width, std::uint32_t height,
                                                double frameRate, RawAnalysisSource source, std::string* error,
                                                unsigned char rangeFlag) {
    if (width == 0 || height == 0 || frame.size() < std::size_t(width) * height * 3) {
        setError(error, "empty or inconsistent frame");
        return std::nullopt;
    }
    SnapshotAnalysis s;
    s.camera = std::make_unique<ThermalCameraDevice::IRCameraDeviceFormat>();
    ThermalCameraDevice::IRCameraDeviceFormat& cam = *s.camera;
    cam.CurrentIRTempRangeFlag = rangeFlag;

    // The legacy frame buffer holds MaximumFrameDataArraySize bytes and is zero past the file: give the decoder a
    // zero-padded copy large enough for every read it makes (checked again below once the geometry is known).
    s.frame = std::move(frame);

    cam.FrameWidth = width;
    cam.FrameHeight = height;
    cam.FrameRate = frameRate;

    s.metadata = readRawMetadata(s.frame, cam.FrameWidth, cam.FrameHeight);

    bool idMatch = false;
    for (unsigned int i = 0; i < _RAWRecordingFileMetaDataIndex_IDStringStop; i++) {
        if (s.metadata.RAWIDCharData[i] == static_cast<unsigned char>(_RAWFileIDData_FileIDString[i])) {
            idMatch = true;
        } else {
            idMatch = false;
            break;
        }
    }
    const bool snapshot = source == RawAnalysisSource::Snapshot;
    if (!idMatch) {
        setError(error, snapshot ? "identification string is not IRCAM.RAM (not a RAW snapshot)"
                                 : "identification string is not IRCAM.RAM (not a RAW recording)");
        return std::nullopt;
    }
    if (!RMH_AnalysisMode_IsRAWMetaDataValid(&s.metadata, cam.FrameWidth, cam.FrameHeight)) {
        setError(error, snapshot ? "The Snapshot File Metadata Is Invalid Or Corrupt."
                                 : "Error: The Video File Frame Or Metadata Is Invalid Or Corrupt.");
        return std::nullopt;
    }

    cam.FrameMetadataSize = s.metadata.FileMetaDataSizeID;
    cam.FrameWidthPixelOffset = s.metadata.FileFrameWidthPixelOffsetID;
    cam.FrameHeightPixelOffset = s.metadata.FileFrameHeightPixelOffsetID;
    cam.ThermalCameraSupportPool = s.metadata.CameraPoolID;
    cam.TemperatureCorrectionSetting = s.metadata.RecordingTempCorrectionSetting;
    cam.AmbientTemperatureSetting = s.metadata.RecordingAmbientTempSetting;
    cam.ReflectedTemperatureSetting = s.metadata.RecordingReflectedTempSetting;
    cam.HumiditySetting = s.metadata.RecordingHumiditySetting;
    cam.EmissivitySetting = s.metadata.RecordingEmissivitySetting;
    cam.DistanceSetting = static_cast<float>(s.metadata.RecordingDistanceSetting);

    const std::size_t pixels = std::size_t(cam.FrameWidth) * cam.FrameHeight;
    const std::size_t offsetPixels = std::size_t(cam.FrameHeightPixelOffset) * cam.FrameWidth + cam.FrameWidthPixelOffset;
    const std::size_t needBytes = (offsetPixels + ceil4(pixels)) * 2;
    if (s.frame.size() < needBytes) s.frame.resize(needBytes, 0);

    // Pool 5 snapshots are 3 bytes/pixel (R = low, G = high byte): de-interleave in place as the legacy app does.
    // Recordings store the camera buffer as it is, for every pool.
    if (snapshot && cam.ThermalCameraSupportPool == _SupportedThermalCameras_Pool_5) {
        for (std::size_t i = 0; i < pixels; i++) {
            s.frame[i * 2 + 0] = s.frame[i * 3 + 0];
            s.frame[i * 2 + 1] = s.frame[i * 3 + 1];
        }
    }

    RMH_IRThermalCamera_InitIRCameraConstants(&cam, cam.ThermalCameraSupportPool);

    // Thermal buffer: every pixel group the decoder writes, plus room for every metadata index the readers touch
    // (the legacy global buffer is MaximumFrameDataArraySize long and zero past the frame).
    // The readers add their offsets (at most +140) to the index in unsigned int arithmetic, as here. D24: a pool 1/3
    // frame width the legacy table does not list leaves MetaData2Index at 0 - 1 = UINT_MAX, every read on it has an
    // offset of at least +1, so the reads wrap to the start of the buffer (the legacy app reads the same values).
    std::size_t thermalSize = std::max<std::size_t>(ceil4(pixels), 160);
    for (unsigned int idx : {cam.MetaData1Index, cam.MetaData2Index, cam.MetaData3Index})
        if (idx <= std::numeric_limits<unsigned int>::max() - 160u)
            thermalSize = std::max<std::size_t>(thermalSize, std::size_t(idx) + 160);
    s.thermal.assign(thermalSize, 0);

    s.averageRaw = RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray(&cam, s.frame.data(), s.thermal.data(), nullptr);
    RMH_IRThermalCamera_ReadCalFrameMetaData(s.thermal.data(), &cam, cam.ThermalCameraSupportPool);
    cam.NumbOfCapturedFrames = 0;
    RMH_IRThermalCamera_ReadCalibrationParameters(s.thermal.data(), &cam, cam.ThermalCameraSupportPool);
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(&cam, cam.ThermalCameraSupportPool);
    return s;
}

RgbImage makeRawSnapshot(const ThermalCameraDevice::IRCameraDeviceFormat& camera, std::span<const std::uint8_t> frameBuffer) {
    RgbImage image;
    image.width = camera.FrameWidth;
    image.height = camera.FrameHeight;
    image.rgb.assign(std::size_t(image.width) * image.height * 3, 0);
    std::copy_n(frameBuffer.begin(), std::min(frameBuffer.size(), image.rgb.size()), image.rgb.begin());
    RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(camera.FrameWidth, camera.FrameHeight, image.rgb.data(), camera.ThermalCameraSupportPool,
                                                  camera.FrameMetadataSize, camera.FrameWidthPixelOffset, camera.FrameHeightPixelOffset,
                                                  camera.TemperatureCorrectionSetting, camera.AmbientTemperatureSetting,
                                                  camera.ReflectedTemperatureSetting, camera.HumiditySetting, camera.EmissivitySetting,
                                                  static_cast<unsigned int>(camera.DistanceSetting));
    return image;
}

}  // namespace ircam
