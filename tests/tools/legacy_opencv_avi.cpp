// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The legacy app's RAW recording calls (src/RMH_AnalysisMode_Routines.cpp), built against the OpenCV 4.9.0 the
// legacy app ships (scripts/fetch-deps.ps1: opencv_world490.dll + opencv_videoio_ffmpeg490_64.dll). Used by the
// legacy-opencv-avi CI job through opencv_avi_crosscheck.py --legacy-exe: it proves that recordings the Windows
// app writes are read correctly by the port, and that recordings the port writes open in the Windows app.
//
//   legacy_opencv_avi write  <out.avi> <frameWidth> <frameHeight> <fps> <frames>
//   legacy_opencv_avi verify <in.avi>  <frameWidth> <frameHeight> <fps> <frames> [frame order...]
//
// Not part of the CMake build: the CI job compiles it with cl against deps/opencv.

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <opencv2/opencv.hpp>

#include "avi_pattern.h"

static std::vector<unsigned char> patternBuffer(unsigned w, unsigned h, unsigned long long frame) {
    std::vector<unsigned char> b(std::size_t(w) * (h + 1) * 3);
    for (std::size_t k = 0; k < b.size(); k++) b[k] = ircam_avi_pattern_byte(k, frame);
    return b;
}

int main(int argc, char** argv) {
    if (argc < 7) {
        std::fprintf(stderr, "usage: legacy_opencv_avi write|verify <file> <w> <h> <fps> <frames> [order...]\n");
        return 2;
    }
    const std::string mode = argv[1];
    const std::string path = argv[2];
    const unsigned w = unsigned(std::strtoul(argv[3], nullptr, 10));
    const unsigned h = unsigned(std::strtoul(argv[4], nullptr, 10));
    const double fps = std::strtod(argv[5], nullptr);
    const unsigned long frames = std::strtoul(argv[6], nullptr, 10);

    if (mode == "write") {
        // RMH_VideoFileRecording_SetupRecordingAnalysisModeVideoFile
        cv::VideoWriter RECAnalysisModeFileWriterRAW;
        RECAnalysisModeFileWriterRAW.open(path, cv::VideoWriter::fourcc('R', 'G', 'B', 'A'), fps, cv::Size(w, h + 1));
        if (!RECAnalysisModeFileWriterRAW.isOpened()) {
            std::fprintf(stderr, "VideoWriter.open failed\n");
            return 1;
        }
        std::printf("writer backend: %s\n", RECAnalysisModeFileWriterRAW.getBackendName().c_str());
        cv::Mat FrameFormatRGB;
        for (unsigned long f = 0; f < frames; f++) {
            // RMH_VideoFileRecording_WriteDataToFile(_VideoFileWriteObject_RecordingAnalysisModeFile, ...)
            std::vector<unsigned char> CapturedFrameData = patternBuffer(w, h, f);
            cv::Mat MatFrame(h + 1, w, CV_8UC3, CapturedFrameData.data());
            cv::cvtColor(MatFrame, FrameFormatRGB, cv::COLOR_BGR2RGB);
            RECAnalysisModeFileWriterRAW.write(FrameFormatRGB);
        }
        RECAnalysisModeFileWriterRAW.release();
        return 0;
    }

    if (mode == "verify") {
        // RMH_VideoFileReading_SetupRecordingAnalysisModeVideoFileReader
        cv::VideoCapture RECAnalysisModeFileReader;
        RECAnalysisModeFileReader.open(path);
        if (!RECAnalysisModeFileReader.isOpened()) {
            std::fprintf(stderr, "MISMATCH: VideoCapture cannot open %s\n", path.c_str());
            return 1;
        }
        const unsigned FrameWidth = unsigned(RECAnalysisModeFileReader.get(cv::CAP_PROP_FRAME_WIDTH));
        const unsigned FrameHeight = unsigned(RECAnalysisModeFileReader.get(cv::CAP_PROP_FRAME_HEIGHT));
        const double FrameRate = RECAnalysisModeFileReader.get(cv::CAP_PROP_FPS);
        const unsigned long NumberOfFrames = (unsigned long)RECAnalysisModeFileReader.get(cv::CAP_PROP_FRAME_COUNT);
        std::printf("reader backend: %s width=%u height=%u fps=%.6f frames=%lu\n",
                    RECAnalysisModeFileReader.getBackendName().c_str(), FrameWidth, FrameHeight, FrameRate, NumberOfFrames);
        const unsigned sw = w & ~1u, sh = (h + 1) & ~1u;
        if (FrameWidth != sw || FrameHeight != sh || FrameRate != fps || NumberOfFrames != frames) {
            std::fprintf(stderr, "MISMATCH: properties (expected %u x %u, %.6f fps, %lu frames)\n", sw, sh, fps, frames);
            return 1;
        }
        std::vector<unsigned long> order;
        for (int i = 7; i < argc; i++) order.push_back(std::strtoul(argv[i], nullptr, 10));
        if (order.empty())
            for (unsigned long f = 0; f < frames; f++) order.push_back(f);
        for (unsigned long TargetFrameNumber : order) {
            // RMH_VideoFileReading_ReadVideoFileFrame
            cv::Mat ReadFrame, ReadFrameRGB;
            RECAnalysisModeFileReader.set(cv::CAP_PROP_POS_FRAMES, double(TargetFrameNumber));
            if (!RECAnalysisModeFileReader.read(ReadFrame)) {
                std::fprintf(stderr, "MISMATCH: frame %lu read failed\n", TargetFrameNumber);
                return 1;
            }
            cv::cvtColor(ReadFrame, ReadFrameRGB, cv::COLOR_BGR2RGB);
            if (ReadFrameRGB.cols != int(sw) || ReadFrameRGB.rows != int(sh) || !ReadFrameRGB.isContinuous()) {
                std::fprintf(stderr, "MISMATCH: frame %lu is %d x %d\n", TargetFrameNumber, ReadFrameRGB.cols, ReadFrameRGB.rows);
                return 1;
            }
            const std::vector<unsigned char> src = patternBuffer(w, h, TargetFrameNumber);
            for (unsigned y = 0; y < sh; y++)
                for (unsigned x = 0; x < sw * 3; x++)
                    if (ReadFrameRGB.data[std::size_t(y) * sw * 3 + x] != src[std::size_t(y) * w * 3 + x]) {
                        std::fprintf(stderr, "MISMATCH: frame %lu row %u byte %u\n", TargetFrameNumber, y, x);
                        return 1;
                    }
        }
        std::printf("verified %zu frames of %s\n", order.size(), path.c_str());
        return 0;
    }
    return 2;
}
