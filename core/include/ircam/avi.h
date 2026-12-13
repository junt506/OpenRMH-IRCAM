// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Minimal RIFF/AVI container I/O for uncompressed video: one video stream, every frame one chunk.
// Reads AVI 1.0 and OpenDML (AVI 2.0, "RIFF AVIX" extensions past 1 GiB) by walking the chunks, so it needs no
// index and keeps every complete frame of a truncated file. Writes the layout FFmpeg's AVI muxer writes (the
// legacy app records through OpenCV's FFmpeg back end), including the OpenDML super/standard indexes.
// No codecs: frame bytes are passed through untouched. Used by raw_recording.h (docs/DEFECTS.md D9). A compressed
// format (compression != 0, e.g. MJPG for the viewfinder's recordings) takes frames of any size.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

namespace ircam::avi {

constexpr std::uint32_t fourcc(char a, char b, char c, char d) {
    return std::uint32_t(std::uint8_t(a)) | std::uint32_t(std::uint8_t(b)) << 8 | std::uint32_t(std::uint8_t(c)) << 16 |
           std::uint32_t(std::uint8_t(d)) << 24;
}

struct VideoFormat {
    std::uint32_t width = 0;
    std::uint32_t height = 0;        // |biHeight|
    std::int32_t bitmapHeight = 0;   // biHeight as stored (FFmpeg writes it positive even for top-down RGBA)
    std::uint32_t rate = 0;          // frames per second = rate / scale
    std::uint32_t scale = 1;
    std::uint32_t handler = 0;       // strh.fccHandler
    std::uint32_t compression = 0;   // strf.biCompression
    std::uint16_t bitCount = 0;
    std::uint32_t frameBytes = 0;    // strf.biSizeImage
    double fps() const { return scale == 0 ? 0.0 : double(rate) / double(scale); }
};

class Reader {
public:
    // Opens the file and lists every frame chunk of the first video stream. False (with a reason) if the file is
    // not a RIFF AVI with a video stream.
    bool open(const std::filesystem::path& path, std::string* error = nullptr);
    void close();
    bool isOpen() const { return file_.is_open(); }

    const VideoFormat& format() const { return format_; }
    std::uint64_t frameCount() const { return frames_.size(); }
    std::uint32_t frameSize(std::uint64_t index) const { return index < frames_.size() ? frames_[index].size : 0; }

    // Copies frame `index`'s chunk data into out (resized to the chunk size). False if out of range or unreadable.
    bool readFrame(std::uint64_t index, std::vector<std::uint8_t>& out);

private:
    struct Entry {
        std::uint64_t offset;  // file offset of the chunk data
        std::uint32_t size;
    };
    std::ifstream file_;
    VideoFormat format_;
    std::vector<Entry> frames_;
};

class Writer {
public:
    struct Options {
        std::uint64_t riffLimit = std::uint64_t(1) << 30;  // FFmpeg's AVI_MAX_RIFF_SIZE; tests use a small value
        std::string software;                              // INFO/ISFT; omitted when empty
    };

    Writer() = default;
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    ~Writer() { close(); }

    // format.frameBytes must be set; every frame written must have exactly that many bytes.
    bool open(const std::filesystem::path& path, const VideoFormat& format, const Options& options, std::string* error = nullptr);
    bool open(const std::filesystem::path& path, const VideoFormat& format, std::string* error = nullptr) {
        return open(path, format, Options{}, error);
    }
    bool writeFrame(std::span<const std::uint8_t> frame);
    // Writes the indexes and patches the headers. Safe to call twice. False if any write failed.
    bool close();
    bool isOpen() const { return file_.is_open(); }
    std::uint64_t framesWritten() const { return totalFrames_; }

private:
    struct IndexEntry {
        std::uint64_t chunkPos;  // file offset of the chunk header
        std::uint32_t size;
    };
    struct SuperEntry {
        std::uint64_t offset;
        std::uint32_t size;
        std::uint32_t frames;
    };
    std::uint64_t tell();
    void closeRiff(bool openDml);
    void writeStdIndex();
    void writeIdx1();
    std::uint64_t beginChunk(std::uint32_t id);
    std::uint64_t beginList(std::uint32_t listType, std::uint32_t formType);
    void endChunk(std::uint64_t start);

    std::fstream file_;
    VideoFormat format_;
    Options options_;
    bool ok_ = true;
    std::uint64_t riffStart_ = 0;
    std::uint64_t moviStart_ = 0;   // file offset of the movi LIST's "movi" form type
    std::uint64_t moviList_ = 0;    // file offset of the movi LIST header
    std::uint64_t avihFramesPos_ = 0;
    std::uint64_t strhLengthPos_ = 0;
    std::uint64_t strhBufferPos_ = 0;
    std::uint64_t strfSizePos_ = 0;
    std::uint64_t largestFrame_ = 0;
    std::uint64_t superIndexPos_ = 0;
    std::uint64_t odmlPos_ = 0;
    std::uint32_t riffCount_ = 0;
    std::uint64_t totalFrames_ = 0;
    std::uint64_t firstRiffFrames_ = 0;
    std::vector<IndexEntry> riffIndex_;    // frames of the current RIFF
    std::vector<IndexEntry> firstRiffIndex_;
    std::vector<SuperEntry> superIndex_;
};

}  // namespace ircam::avi
