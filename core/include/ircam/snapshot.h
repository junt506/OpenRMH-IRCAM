// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// RAW snapshots (SnapShotRAW_*.png): the camera's raw frame buffer stored byte for byte in a 24-bit RGB PNG,
// with the "IRCAM.RA" identification/metadata row as the last pixel row. Files must stay readable and writable
// in both directions between this port and the legacy Windows app (handover §4 AN-03).
#pragma once

#include <cstdint>
#include <ctime>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <RMH_AnalysisMode_Core.h>
#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/status.h"

namespace ircam {

struct RgbImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgb;  // width*height*3 bytes, the PNG's RGB byte stream
};

// Decode a PNG the way the legacy loader (RMH_AnalysisMode_ReadAndLoadPNGImage) accepts it: 8-bit RGB without
// alpha (WIC 24bppBGR), frame size within RMH_FrameBuffer_IsFrameSizeSupported. Returns nullopt + error otherwise.
std::optional<RgbImage> decodeRgbPng(std::span<const std::uint8_t> png, std::string* error = nullptr);

// Encode an 8-bit RGB PNG. Pixel-exact; the compressed bytes differ from GDI+'s, which no reader depends on.
std::vector<std::uint8_t> encodeRgbPng(const RgbImage& image);

// "SnapShotRAW_HHmmssfffddMMyyyy.png", as RMH_Winforms_SaveRawImageDataAsSnapShotPNG names it.
std::string rawSnapshotFileName(const std::tm& localTime, int milliseconds);

// The legacy loader only accepts the extension "png" exactly (lower case).
bool hasLegacySnapshotExtension(const std::string& path);

// The legacy ID check: every character of "IRCAM.RA" (_RAWFileIDData_FileIDString up to IDStringStop) matches.
bool hasRawIdString(const RAWFileIDFormat& metadata);

// RMH_AnalysisMode_ReadRAWMetaData on row height - 1 of a width x height x 3 frame. D25: for a row shorter than
// the metadata, the legacy reader reads up to 3 bytes past the row; the legacy buffer is zero there, so it reads
// from a zero-padded copy of the row.
RAWFileIDFormat readRawMetadata(std::span<const std::uint8_t> frame, std::uint32_t width, std::uint32_t height);

// Everything Snapshot Analysis mode holds after opening a RAW snapshot.
struct SnapshotAnalysis {
    std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> camera;  // large (holds the 16384-entry LUT)
    RAWFileIDFormat metadata{};
    std::vector<std::uint16_t> thermal;   // decoded raw values incl. the appended max/min/centre block
    std::vector<std::uint8_t> frame;      // the zero-padded frame buffer the decoder read
    double averageRaw = 0.0;
};

// Replays RMH_IRThermalCamera_ConnectToThermalCameraOrAnalysisMode()'s Snapshot Analysis branch: read metadata,
// check the ID string and metadata, pool 5 de-interleave, InitIRCameraConstants, ConvertYUY2To14Bit...,
// ReadCalFrameMetaData, ReadCalibrationParameters, GenerateThermoGrapicLookUpTable.
// rangeFlag is IRCamera.CurrentIRTempRangeFlag carried over from the session (1 = low range, the default).
std::optional<SnapshotAnalysis> openSnapshotAnalysis(const RgbImage& image, std::string* error = nullptr,
                                                     unsigned char rangeFlag = 1);

// The whole "open a RAW snapshot" action of the legacy app: load the file (extension "png", 24-bit RGB, supported
// size), then openSnapshotAnalysis, writing the legacy status messages (text and type) to `log` if given.
// `error` gets the first error line.
std::optional<SnapshotAnalysis> openSnapshotFile(const std::string& path, ILogSink* log = nullptr,
                                                 std::string* error = nullptr, unsigned char rangeFlag = 1);

// The analysis-mode setup shared by Snapshot and Recording Analysis, on a frame buffer (at least width*height*3
// bytes) whose metadata row is row height - 1. Snapshots de-interleave pool 5; recordings never do.
enum class RawAnalysisSource { Snapshot, Recording };
std::optional<SnapshotAnalysis> openRawAnalysis(std::vector<std::uint8_t> frame, std::uint32_t width, std::uint32_t height,
                                                double frameRate, RawAnalysisSource source, std::string* error = nullptr,
                                                unsigned char rangeFlag = 1);

// Build the RAW snapshot image the legacy app saves for pools 1/2/4/6: the frame buffer (3 bytes per pixel,
// width*height*3) with the metadata row written into its last row.
RgbImage makeRawSnapshot(const ThermalCameraDevice::IRCameraDeviceFormat& camera, std::span<const std::uint8_t> frameBuffer);

}  // namespace ircam
