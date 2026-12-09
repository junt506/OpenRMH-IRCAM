// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Cross-check helper for RAW recordings (docs/DEFECTS.md D9): writes pattern recordings with the core writer and
// verifies recordings (from OpenCV, or from this tool) with the core reader, through the same API the app uses.
//
//   ircam_avi_tool write  <out.avi> <frameWidth> <frameHeight> <fps> <frames> [riffLimitBytes]
//   ircam_avi_tool verify <in.avi>  <frameWidth> <frameHeight> <fps> <frames>
//
// Frame buffers follow avi_pattern.h. verify checks the reader's RAWVideoFileInfo and every frame's bytes.

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <RMH_AnalysisMode_Core.h>

#include "avi_pattern.h"
#include "ircam/raw_recording.h"

namespace {

std::vector<std::uint8_t> patternBuffer(std::uint32_t w, std::uint32_t h, std::uint64_t frame) {
    std::vector<std::uint8_t> b(std::size_t(w) * (h + 1) * 3);
    for (std::size_t k = 0; k < b.size(); k++) b[k] = ircam_avi_pattern_byte(k, frame);
    return b;
}

int usage() {
    std::fprintf(stderr,
                 "usage: ircam_avi_tool write <out.avi> <w> <h> <fps> <frames> [riffLimit]\n"
                 "       ircam_avi_tool verify <in.avi> <w> <h> <fps> <frames>\n");
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 7) return usage();
    const std::string mode = argv[1];
    const std::string path = argv[2];
    const auto w = std::uint32_t(std::strtoul(argv[3], nullptr, 10));
    const auto h = std::uint32_t(std::strtoul(argv[4], nullptr, 10));
    const auto fps = std::uint32_t(std::strtoul(argv[5], nullptr, 10));
    const auto frames = std::uint64_t(std::strtoull(argv[6], nullptr, 10));

    if (mode == "write") {
        ircam::RawRecordingWriter writer;
        if (argc > 7) writer.setRiffLimitForTesting(std::strtoull(argv[7], nullptr, 10));
        std::string error;
        if (!writer.open(path, w, h, fps, &error)) {
            std::fprintf(stderr, "open failed: %s\n", error.c_str());
            return 1;
        }
        for (std::uint64_t f = 0; f < frames; f++)
            if (!writer.write(patternBuffer(w, h, f))) {
                std::fprintf(stderr, "write failed at frame %llu\n", static_cast<unsigned long long>(f));
                return 1;
            }
        if (!writer.close()) {
            std::fprintf(stderr, "close failed\n");
            return 1;
        }
        std::printf("wrote %s: %llu frames\n", path.c_str(), static_cast<unsigned long long>(frames));
        return 0;
    }

    if (mode == "verify") {
        const ircam::RecordingGeometry g = ircam::rawRecordingGeometry(w, h);
        ircam::RawRecordingReader reader;
        const RAWVideoFileInfo info = reader.open(path);
        std::printf("open=%d avi=%d width=%u height=%u fps=%.6f frames=%lu duration=%.6f\n", info.IsFileOpenFlag,
                    info.IsAVIFileFlag, info.FrameWidth, info.FrameHeight, info.FrameRate, info.NumberOfFrames, info.DurationTime);
        int failures = 0;
        auto expect = [&](bool ok, const char* what) {
            if (!ok) {
                std::fprintf(stderr, "MISMATCH: %s\n", what);
                failures++;
            }
        };
        expect(info.IsFileOpenFlag && info.IsAVIFileFlag, "file opens as .avi");
        expect(info.FrameWidth == g.storedWidth, "width");
        expect(info.FrameHeight == g.storedHeight, "height");
        expect(info.FrameRate == double(fps), "fps");
        expect(info.NumberOfFrames == frames, "frame count");
        if (failures) return 1;

        std::vector<std::uint8_t> out(std::size_t(g.storedWidth) * g.storedHeight * 3);
        for (std::uint64_t f = 0; f < frames; f++) {
            if (reader.readFrame(f, out) != _ReadAVIFile_StatusCode_FrameReadOK) {
                std::fprintf(stderr, "MISMATCH: frame %llu unreadable\n", static_cast<unsigned long long>(f));
                return 1;
            }
            const auto src = patternBuffer(w, h, f);
            for (std::uint32_t y = 0; y < g.storedHeight; y++)
                for (std::size_t x = 0; x < std::size_t(g.storedWidth) * 3; x++)
                    if (out[std::size_t(y) * g.storedWidth * 3 + x] != src[std::size_t(y) * w * 3 + x]) {
                        std::fprintf(stderr, "MISMATCH: frame %llu row %u byte %zu\n", static_cast<unsigned long long>(f), y, x);
                        return 1;
                    }
        }
        std::printf("verified %llu frames of %s\n", static_cast<unsigned long long>(frames), path.c_str());
        return 0;
    }
    return usage();
}
