// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/raw_recording.h"

#include <algorithm>
#include <cstdio>

#include <RMH_FrameBufferLimits.h>

namespace ircam {
namespace {

constexpr std::uint32_t kRGBA = avi::fourcc('R', 'G', 'B', 'A');

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

bool idStringMatches(const RAWFileIDFormat& m) {
    // The legacy loop: every character of the ID string must match.
    for (unsigned int i = 0; i < _RAWRecordingFileMetaDataIndex_IDStringStop; i++)
        if (m.RAWIDCharData[i] != static_cast<unsigned char>(_RAWFileIDData_FileIDString[i])) return false;
    return true;
}

}  // namespace

RecordingGeometry rawRecordingGeometry(std::uint32_t frameWidth, std::uint32_t frameHeight) {
    // cap_ffmpeg_impl.hpp, CvVideoWriter_FFMPEG::open: "width &= -2; height &= -2;"
    return {frameWidth & ~1u, (frameHeight + 1) & ~1u};
}

std::string rawRecordingFileName(const LocalTime& t) {
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "RAWRecording_%02d%02d%02d%02d%02d%04d.avi", t.hour, t.minute, t.second, t.day,
                  t.month, t.year);
    return buffer;
}

bool hasLegacyRecordingExtension(const std::string& path) {
    // AVIFilePath->Substring(AVIFilePath->LastIndexOf(".") + 1) != "avi": with no '.', the whole path is compared.
    const auto dot = path.find_last_of('.');
    return (dot == std::string::npos ? path : path.substr(dot + 1)) == "avi";
}

// ------------------------------------------------------------------------------------------------ writer

bool RawRecordingWriter::open(const std::filesystem::path& path, std::uint32_t frameWidth, std::uint32_t frameHeight,
                              std::uint32_t fps, std::string* error) {
    close();
    geometry_ = rawRecordingGeometry(frameWidth, frameHeight);
    if (geometry_.storedWidth == 0 || geometry_.storedHeight == 0 || !RMH_FrameBuffer_IsFrameSizeSupported(frameWidth, frameHeight)) {
        setError(error, "unsupported frame size");
        return false;
    }
    if (fps == 0) {
        setError(error, "frame rate must be at least 1");
        return false;
    }
    frameWidth_ = frameWidth;
    frameHeight_ = frameHeight;
    avi::VideoFormat f;
    f.width = geometry_.storedWidth;
    f.height = geometry_.storedHeight;
    f.bitmapHeight = std::int32_t(geometry_.storedHeight);  // positive, as FFmpeg writes it
    f.rate = fps;
    f.scale = 1;
    f.handler = kRGBA;
    f.compression = kRGBA;
    f.bitCount = 32;
    f.frameBytes = geometry_.storedWidth * geometry_.storedHeight * 4;
    rgba_.assign(f.frameBytes, 0);
    avi::Writer::Options options;
    options.riffLimit = riffLimit_;
    options.software = "OpenRMH-IRCAM";
    return avi_.open(path, f, options, error);
}

bool RawRecordingWriter::write(std::span<const std::uint8_t> frameBuffer) {
    if (!avi_.isOpen()) return false;
    // The image the legacy app hands to OpenCV is frameWidth x (frameHeight + 1) pixels of 3 bytes; OpenCV keeps the
    // top-left storedWidth x storedHeight. The BGR2RGB swap before writing and FFmpeg's BGR24 -> RGBA conversion
    // cancel out: the stored R,G,B are buffer bytes 0,1,2.
    const std::size_t srcRow = std::size_t(frameWidth_) * 3;
    std::uint8_t* out = rgba_.data();
    for (std::uint32_t y = 0; y < geometry_.storedHeight; y++) {
        const std::size_t rowStart = y * srcRow;
        for (std::uint32_t x = 0; x < geometry_.storedWidth; x++) {
            const std::size_t i = rowStart + std::size_t(x) * 3;
            for (int c = 0; c < 3; c++) *out++ = i + c < frameBuffer.size() ? frameBuffer[i + c] : 0;
            *out++ = 0xFF;
        }
    }
    return avi_.writeFrame(rgba_);
}

bool RawRecordingWriter::close() { return avi_.close(); }

// ------------------------------------------------------------------------------------------------ reader

RAWVideoFileInfo RawRecordingReader::open(const std::string& path) {
    RAWVideoFileInfo info;  // all-zero: "no file"
    if (path == "None") return info;
    close();
    if (!hasLegacyRecordingExtension(path)) return info;
    if (!avi_.open(std::filesystem::path(std::u8string(path.begin(), path.end())))) return info;  // UTF-8 path
    const avi::VideoFormat& f = avi_.format();
    info.IsAVIFileFlag = true;
    info.IsFileOpenFlag = true;
    info.FrameWidth = f.width;
    info.FrameHeight = f.height;
    info.FrameRate = f.fps();
    // unsigned long is 32 bits on Windows; no recording comes near 2^32 frames.
    info.NumberOfFrames = static_cast<unsigned long>(avi_.frameCount());
    info.DurationTime = double(info.NumberOfFrames) / info.FrameRate;
    return info;
}

void RawRecordingReader::close() {
    avi_.close();
    chunk_.clear();
}

unsigned RawRecordingReader::readFrame(std::uint64_t index, std::span<std::uint8_t> out) {
    if (!avi_.isOpen()) return _ReadAVIFile_StatusCode_FileIsNotOpen;
    if (index >= avi_.frameCount()) return _ReadAVIFile_StatusCode_FrameNumberOutOfRange;
    const avi::VideoFormat& f = avi_.format();
    const std::size_t pixels = std::size_t(f.width) * f.height;
    if (f.compression != kRGBA || f.bitCount != 32 || !avi_.readFrame(index, chunk_) || chunk_.size() != pixels * 4)
        return _ReadAVIFile_StatusCode_FrameReadError;
    if (pixels * 3 > out.size()) return _ReadAVIFile_StatusCode_FrameTooLarge;
    for (std::size_t i = 0; i < pixels; i++) {
        out[i * 3 + 0] = chunk_[i * 4 + 0];
        out[i * 3 + 1] = chunk_[i * 4 + 1];
        out[i * 3 + 2] = chunk_[i * 4 + 2];
    }
    return _ReadAVIFile_StatusCode_FrameReadOK;
}

// ------------------------------------------------------------------------------------------------ analysis setup

std::optional<RecordingAnalysis> openRecordingAnalysis(RawRecordingReader& reader, const RAWVideoFileInfo& info,
                                                       std::string* error, unsigned char rangeFlag) {
    // The checks of RMH_IRThermalCamera_ConnectToThermalCameraOrAnalysisMode(), in its order.
    if (!info.IsFileOpenFlag) {
        setError(error, "Error: The Selected Video File Could Not Be Opened.");
        return std::nullopt;
    }
    if (!info.IsAVIFileFlag) {
        setError(error, "Error: The Selected File Is Not An .avi File.");
        return std::nullopt;
    }
    if (!(info.FrameWidth > 0 && info.FrameWidth <= _MaximumSupportedFrameDimension) ||
        !RMH_FrameBuffer_IsFrameSizeSupported(info.FrameWidth, info.FrameHeight)) {
        setError(error, "Error: The Video File Frame Size Is Not Supported.");
        return std::nullopt;
    }
    if (!(info.NumberOfFrames > 0) || !(info.FrameRate > 0) || !(info.DurationTime > 0.0)) {
        setError(error, "Error: The Video File Has No Frames, Frame Rate Or Duration.");
        return std::nullopt;
    }

    // The legacy app reads frame 1 (the second frame) to set up; D23: frame 0 when it is the only one.
    const std::uint64_t setupFrame = info.NumberOfFrames >= 2 ? 1 : 0;
    std::vector<std::uint8_t> frame(std::size_t(info.FrameWidth) * info.FrameHeight * 3, 0);
    if (reader.readFrame(setupFrame, frame) != _ReadAVIFile_StatusCode_FrameReadOK) {
        setError(error, "Error: The Video File Frame Or Metadata Is Invalid Or Corrupt.");
        return std::nullopt;
    }

    // Metadata in the last stored row (the legacy reader's only choice); D22: else the row above it.
    std::uint32_t frameHeight = info.FrameHeight;
    if (!idStringMatches(RMH_AnalysisMode_ReadRAWMetaData(info.FrameWidth, frameHeight, frame.data())) && frameHeight >= 2 &&
        idStringMatches(RMH_AnalysisMode_ReadRAWMetaData(info.FrameWidth, frameHeight - 1, frame.data())))
        frameHeight--;

    auto analysis = openRawAnalysis(std::move(frame), info.FrameWidth, frameHeight, info.FrameRate,
                                    RawAnalysisSource::Recording, error, rangeFlag);
    if (!analysis) return std::nullopt;
    RecordingAnalysis r{std::move(*analysis), info, setupFrame};
    return r;
}

}  // namespace ircam
