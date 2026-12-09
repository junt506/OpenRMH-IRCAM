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
                                                       std::string* error, unsigned char rangeFlag, ILogSink* log) {
    // RMH_IRThermalCamera_ConnectToThermalCameraOrAnalysisMode(), Recording Analysis branch: its checks in its order,
    // with its status messages.
    bool failed = false;
    auto say = [&](const std::string& text, StatusType type) {
        if (log) log->writeLine(text, type);
        if (type == StatusType::Error && !failed) {
            setError(error, text);
            failed = true;
        }
    };
    auto fail = [&](const std::string& text) -> std::optional<RecordingAnalysis> {
        say(text, StatusType::Error);
        say("Selected Video File Could Not Be Opened, Please Check The Selected File.", StatusType::Error);
        return std::nullopt;
    };
    const std::string notRaw = "The Selected File Is Not A RAW.avi File. Please Select A Correct RAW.avi File!";

    if (!info.IsFileOpenFlag) return fail("Selected Video File Could Not Be Opened!");
    say("Selected Video File Is Open.", StatusType::Normal);
    if (!info.IsAVIFileFlag) return fail("Selected File Is Not An .avi File!");
    say("File Extension Is: .avi.", StatusType::Normal);
    if (!(info.FrameWidth > 0 && info.FrameWidth <= _MaximumSupportedFrameDimension))
        return fail("Selected File Error: File Has '0' Pixel Width!");
    say("File Frame Width: " + std::to_string(info.FrameWidth) + " Pixels", StatusType::Normal);
    if (!RMH_FrameBuffer_IsFrameSizeSupported(info.FrameWidth, info.FrameHeight))
        return fail("Selected File Error: File Has '0' Pixel Height!");
    say("File Frame Height: " + std::to_string(info.FrameHeight) + " Pixels", StatusType::Normal);
    if (!(info.NumberOfFrames > 0)) return fail("Selected File Error: File Has '0' Total Frames!");
    say("File Number Of Frames: " + std::to_string(static_cast<unsigned int>(info.NumberOfFrames)) + " Frames", StatusType::Normal);
    if (!(info.FrameRate > 0)) return fail("Selected File Error: Frame Rate Is '0' FPS!");
    say("File Frame Rate: " + std::to_string(static_cast<unsigned int>(info.FrameRate)) + " FPS", StatusType::Normal);
    if (!(info.DurationTime > 0.0)) return fail("Selected File Error: Duration Is 0 Sec!");
    say("File Duration: " + formatCppFixed(static_cast<float>(info.DurationTime), 5) + " Sec", StatusType::Normal);

    // The legacy app reads frame 1 (the second frame) to set up; D23: frame 0 when it is the only one.
    const std::uint64_t setupFrame = info.NumberOfFrames >= 2 ? 1 : 0;
    std::vector<std::uint8_t> frame(std::size_t(info.FrameWidth) * info.FrameHeight * 3, 0);
    if (reader.readFrame(setupFrame, frame) != _ReadAVIFile_StatusCode_FrameReadOK) {
        say("Error: The Video File Frame Or Metadata Is Invalid Or Corrupt.", StatusType::Error);
        return fail(notRaw);
    }

    // Metadata in the last stored row (the legacy reader's only choice); D22: else the row above it.
    std::uint32_t frameHeight = info.FrameHeight;
    RAWFileIDFormat metadata = readRawMetadata(frame, info.FrameWidth, frameHeight);
    if (!hasRawIdString(metadata) && frameHeight >= 2) {
        const RAWFileIDFormat above = readRawMetadata(frame, info.FrameWidth, frameHeight - 1);
        if (hasRawIdString(above)) {
            metadata = above;
            frameHeight--;
        }
    }
    if (!hasRawIdString(metadata)) return fail(notRaw);
    if (!RMH_AnalysisMode_IsRAWMetaDataValid(&metadata, info.FrameWidth, frameHeight)) {
        say("Error: The Video File Frame Or Metadata Is Invalid Or Corrupt.", StatusType::Error);
        return fail(notRaw);  // the legacy app resets the ID match flag, so the "not a RAW file" branch follows
    }

    auto analysis = openRawAnalysis(std::move(frame), info.FrameWidth, frameHeight, info.FrameRate,
                                    RawAnalysisSource::Recording, nullptr, rangeFlag);
    if (!analysis) return fail(notRaw);  // not reached: the same checks passed above
    say("Recording Analysis Is Now Ready.", StatusType::Success);
    RecordingAnalysis r{std::move(*analysis), info, setupFrame};
    return r;
}

std::optional<RecordingAnalysis> openRecordingFile(RawRecordingReader& reader, const std::string& path, ILogSink* log,
                                                   std::string* error, unsigned char rangeFlag) {
    const RAWVideoFileInfo info = reader.open(path);
    return openRecordingAnalysis(reader, info, error, rangeFlag, log);
}

}  // namespace ircam
