// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// RAW recordings (RAWRecording_*.avi) for Recording Analysis mode, without OpenCV (docs/DEFECTS.md D9).
//
// The legacy app (RMH_AnalysisMode_Routines.cpp) records through cv::VideoWriter (FFmpeg back end, FOURCC 'RGBA',
// size FrameWidth x (FrameHeight + 1)): every frame is the camera's raw frame buffer viewed as 3 bytes per pixel,
// with the "IRCAM.RAM" metadata row at row FrameHeight - 1. OpenCV's FFmpeg writer rounds odd sizes down to even,
// so for the usual even FrameHeight the extra row is dropped and FrameHeight rows are stored; FFmpeg stores them
// top-down as R,G,B,A = buffer bytes 0,1,2 and alpha 255. The reader takes the frame height from the file and the
// metadata from its last row. Files stay interchangeable in both directions with the legacy Windows app.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <RMH_AnalysisMode_Core.h>

#include "ircam/avi.h"
#include "ircam/snapshot.h"
#include "ircam/status.h"
#include "ircam/text_format.h"

namespace ircam {

// Frame size the legacy writer stores for a camera frame of frameWidth x frameHeight: OpenCV's FFmpeg writer
// keeps (width & ~1) x (height & ~1) of the frameWidth x (frameHeight + 1) image.
struct RecordingGeometry {
    std::uint32_t storedWidth = 0;
    std::uint32_t storedHeight = 0;
};
RecordingGeometry rawRecordingGeometry(std::uint32_t frameWidth, std::uint32_t frameHeight);

// "RAWRecording_HHmmssddMMyyyy.avi" (no milliseconds), as RMH_VideoFileRecording_SetupRecordingAnalysisModeVideoFile.
std::string rawRecordingFileName(const LocalTime& t);

// The legacy reader only accepts the extension "avi" exactly (lower case): the text after the last '.'.
bool hasLegacyRecordingExtension(const std::string& path);

class RawRecordingWriter {
public:
    // fps: the legacy Recording Frame Rate control, an integer 1-25.
    bool open(const std::filesystem::path& path, std::uint32_t frameWidth, std::uint32_t frameHeight, std::uint32_t fps,
              std::string* error = nullptr);
    // frameBuffer: the camera frame buffer (IRCameraFrameData). The legacy writer reads frameWidth * (frameHeight + 1)
    // * 3 bytes of it; a shorter span is treated as zero-padded.
    bool write(std::span<const std::uint8_t> frameBuffer);
    bool close();
    bool isOpen() const { return avi_.isOpen(); }
    std::uint64_t framesWritten() const { return avi_.framesWritten(); }
    RecordingGeometry geometry() const { return geometry_; }

    // Tests only: start OpenDML RIFF extensions after this many bytes instead of 1 GiB.
    void setRiffLimitForTesting(std::uint64_t bytes) { riffLimit_ = bytes; }

private:
    avi::Writer avi_;
    std::uint32_t frameWidth_ = 0;
    std::uint32_t frameHeight_ = 0;
    RecordingGeometry geometry_;
    std::vector<std::uint8_t> rgba_;
    std::uint64_t riffLimit_ = std::uint64_t(1) << 30;
};

class RawRecordingReader {
public:
    // RMH_VideoFileReading_SetupRecordingAnalysisModeVideoFileReader: "None" or a failed open give all-zero info;
    // a path whose extension is not "avi" gives IsAVIFileFlag = false without opening anything.
    RAWVideoFileInfo open(const std::string& path);
    void close();
    bool isOpen() const { return avi_.isOpen(); }

    // RMH_VideoFileReading_ReadVideoFileFrame: copies frame `index` as storedWidth * storedHeight * 3 bytes (the
    // camera frame buffer) and returns a _ReadAVIFile_StatusCode_* value. A frame that is not the RGBA layout the
    // app records is a read error.
    unsigned readFrame(std::uint64_t index, std::span<std::uint8_t> out);

    const avi::VideoFormat& format() const { return avi_.format(); }

private:
    avi::Reader avi_;
    std::vector<std::uint8_t> chunk_;
};

// Replays RMH_IRThermalCamera_ConnectToThermalCameraOrAnalysisMode()'s Recording Analysis branch on an open
// recording: the file checks, frame 1 as the setup frame, metadata, InitIRCameraConstants, ConvertYUY2To14Bit...,
// ReadCalFrameMetaData, ReadCalibrationParameters, GenerateThermoGrapicLookUpTable.
// Differences from the legacy app, each only where the legacy app refuses the file:
//   D22: if the last row holds no metadata but the row above does (a file stored with FrameHeight + 1 rows: an odd
//        FrameHeight, or a writer that keeps odd sizes), that row is used and FrameHeight is one less.
//   D23: a one-frame recording is set up from frame 0 (the legacy app reads frame 1 and refuses it).
// On success camera->FrameHeight is the camera frame height (the rows the frame decoder uses).
struct RecordingAnalysis {
    SnapshotAnalysis analysis;  // frame = the setup frame's buffer
    RAWVideoFileInfo info;
    std::uint64_t setupFrame = 0;
};
// Status messages: the legacy text and types, written to `log` if given; `error` gets the first error line.
std::optional<RecordingAnalysis> openRecordingAnalysis(RawRecordingReader& reader, const RAWVideoFileInfo& info,
                                                       std::string* error = nullptr, unsigned char rangeFlag = 1,
                                                       ILogSink* log = nullptr);

// The whole "open a RAW recording" action: RawRecordingReader::open, then openRecordingAnalysis.
std::optional<RecordingAnalysis> openRecordingFile(RawRecordingReader& reader, const std::string& path, ILogSink* log = nullptr,
                                                   std::string* error = nullptr, unsigned char rangeFlag = 1);

}  // namespace ircam
