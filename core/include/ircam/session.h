// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The saved-session file "IRCAMApplicationPreset.txt" (src/RMH_Application_SaveSession.cpp): 81 lines, a header,
// 79 values in a fixed order, a footer. A session written by the Windows app loads here and vice versa.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ircam {

inline constexpr std::string_view kSessionFileName = "IRCAMApplicationPreset.txt";  // Application_PresetFileName
inline constexpr std::size_t kSessionLineCount = 81;                               // _SavedSessionCSVFileLineLength
inline constexpr std::size_t kPlotDataSets = 10;                                   // _2DPlotMaxNumberOfDataSets

struct Rgb8 {
    std::uint8_t r = 0, g = 0, b = 0;
    friend bool operator==(const Rgb8&, const Rgb8&) = default;
};

// Field types and defaults are those of the legacy globals (GlobalObjectsAndVariables.cpp).
struct Session {
    std::uint8_t cameraIndex = 5;                 // [1]  SelectedThermalCameraIndex
    unsigned int paletteIndex = 44;               // [2]  SelectedColorPaletteIndex (IsoRainBow2)
    float tempCorrection = 0.0f;                  // [3]  SavedTempCorrectionSetting, written with 5 decimals
    bool fixedAspectRatio = true;                 // [4]  FixedLiveViewAspectRatio
    unsigned int dualPaletteIndex = 10;           // [5]  SelectedDualColorPaletteIndex (Gray)
    bool enhancedResolution = true;               // [6]  EnhancedResEnableFlag
    std::string snapshotPath;                     // [7]  SnapShotDefaultPath (legacy default: the Desktop folder)
    std::string loggingPath;                      // [8]  LoggingCSVDefaultPath
    std::array<Rgb8, kPlotDataSets> plotLineColors = {{{255, 0, 0}, {0, 0, 255}, {50, 205, 50}, {255, 255, 0},
                                                       {255, 128, 0}, {255, 0, 255}, {0, 255, 255}, {255, 255, 255},
                                                       {128, 128, 128}, {128, 255, 128}}};  // [9]-[38]
    bool labelBackground = true;                  // [39]
    Rgb8 labelColor{255, 255, 255};               // [40]-[42]
    Rgb8 labelBackgroundColor{35, 35, 35};        // [43]-[45]
    Rgb8 maxCrosshairColor{255, 0, 0};            // [46]-[48]
    Rgb8 minCrosshairColor{0, 127, 255};          // [49]-[51]
    Rgb8 centerCrosshairColor{255, 255, 255};     // [52]-[54]
    Rgb8 roiSelectedColor{0, 255, 0};             // [55]-[57]
    Rgb8 roiPassiveColor{255, 255, 255};          // [58]-[60]
    Rgb8 spotSelectedColor{0, 255, 0};            // [61]-[63] TempMeasCrosshairSelectedColor
    Rgb8 spotPassiveColor{255, 255, 255};         // [64]-[66]
    Rgb8 lineSelectedColor{0, 255, 0};            // [67]-[69] TempLinesSelectedColor
    Rgb8 linePassiveColor{255, 255, 255};         // [70]-[72]
    bool adaptFullColorBarPaletteRange = true;    // [73]
    std::string recordingPath;                    // [74] RecordingDefaultPath
    std::uint8_t fullFrameCsvDelimiter = 0;       // [75] SelectedFullFrameTempCSVDataDelimiterIndex
    bool popUpDontShow = false;                   // [76] PopUpDialogDontShowFlag
    std::uint8_t dataLoggingCsvDelimiter = 0;     // [77] SelectedDataLoggingCSVDataDelimiterIndex
    bool ultraResolution = true;                  // [78] UltraResolutionEnableFlag
    unsigned int recordingFrameRate = 25;         // [79] recording frame-rate up/down value

    friend bool operator==(const Session&, const Session&) = default;
};

// The 81 lines RMH_Application_SaveLastSessionConfigToFile writes.
std::vector<std::string> sessionLines(const Session& s);
// sessionLines joined, each line followed by '\n' (write it through a text-mode stream, as the legacy app did).
std::string serializeSession(const Session& s);

enum class SessionLoadStatus {
    Ok,           // "Session Configuration Set."
    LengthError,  // "Session Configuration File Is Empty Or Length Error!"  (nothing applied)
    FormatError,  // "Session Configuration File Format Error! " (fields before the bad line were applied)
};

struct SessionLoadResult {
    SessionLoadStatus status = SessionLoadStatus::LengthError;
    Session session;      // `base` with every field up to the first unreadable one replaced, as the legacy app did
    std::size_t badLine = 0;  // FormatError: index of the line that could not be read
};

// RMH_Application_SetSavedSessionConfigToApplication on the file text. Accepts "\n" and "\r\n" line ends.
SessionLoadResult loadSession(std::string_view fileText, const Session& base = Session{});

}  // namespace ircam
