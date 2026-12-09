/*
 *  RMH_AnalysisMode_Core.h
 *
 *  Author: Rune Mark Hansen
 *  Date: July 2023
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20: Copyright (c) 2026 qewave and contributors.
// From src/RMH_AnalysisMode_Routines.h (upstream 1557ef9), macros and the RAW identification structures. No code changes.

#pragma once

#ifndef RMH_AnalysisMode_Core_H
#define RMH_AnalysisMode_Core_H

#include <RMH_FrameBufferLimits.h>

// RAW recording/snapshot identification data reference macros
#define _RAWFileIDData_FileIDString                                      "IRCAM.RAM"

// RAW recording metadata index reference macros
#define _RAWRecordingFileMetaDataIndex_IDStringStop                      8
#define _RAWRecordingFileMetaDataIndex_CameraPool                        9
#define _RAWRecordingFileMetaDataIndex_MetaDataSizeMSB                   10
#define _RAWRecordingFileMetaDataIndex_MetaDataSizeLSB                   11
#define _RAWRecordingFileMetaDataIndex_FrameWidthPixelOffsetMSB          12
#define _RAWRecordingFileMetaDataIndex_FrameWidthPixelOffsetLSB          13
#define _RAWRecordingFileMetaDataIndex_FrameHeightPixelOffsetMSB         14
#define _RAWRecordingFileMetaDataIndex_FrameHeightPixelOffsetLSB         15 
#define _RAWRecordingFileMetaDataIndex_CameraTempCorrectionMSB           16         
#define _RAWRecordingFileMetaDataIndex_CameraTempCorrectionLSB1          17         
#define _RAWRecordingFileMetaDataIndex_CameraTempCorrectionLSB2          18          
#define _RAWRecordingFileMetaDataIndex_CameraTempCorrectionLSB3          19 
#define _RAWRecordingFileMetaDataIndex_CameraAmbientTempMSB              20             
#define _RAWRecordingFileMetaDataIndex_CameraAmbientTempLSB1             21              
#define _RAWRecordingFileMetaDataIndex_CameraAmbientTempLSB2             22        
#define _RAWRecordingFileMetaDataIndex_CameraAmbientTempLSB3             23
#define _RAWRecordingFileMetaDataIndex_CameraReflectedTempMSB            24           
#define _RAWRecordingFileMetaDataIndex_CameraReflectedTempLSB1           25            
#define _RAWRecordingFileMetaDataIndex_CameraReflectedTempLSB2           26           
#define _RAWRecordingFileMetaDataIndex_CameraReflectedTempLSB3           27 
#define _RAWRecordingFileMetaDataIndex_CameraHumidityMSB                 28           
#define _RAWRecordingFileMetaDataIndex_CameraHumidityLSB1                29         
#define _RAWRecordingFileMetaDataIndex_CameraHumidityLSB2                30          
#define _RAWRecordingFileMetaDataIndex_CameraHumidityLSB3                31
#define _RAWRecordingFileMetaDataIndex_CameraEmissivityMSB               32              
#define _RAWRecordingFileMetaDataIndex_CameraEmissivityLSB1              33              
#define _RAWRecordingFileMetaDataIndex_CameraEmissivityLSB2              34             
#define _RAWRecordingFileMetaDataIndex_CameraEmissivityLSB3              35
#define _RAWRecordingFileMetaDataIndex_CameraDistanceMSB                 36           
#define _RAWRecordingFileMetaDataIndex_CameraDistanceLSB                 37      
#define _RAWRecordingFileMetaDataIndex_DataEndChar                       38

// Video file writing index reference macros
#define _VideoFileWriteObject_RecordingAnalysisModeFile                  1
#define _VideoFileWriteObject_LiveViewStreamFile                         2

// Video file read error codes reference macros
#define _ReadAVIFile_StatusCode_FrameReadOK                              1
#define _ReadAVIFile_StatusCode_FileIsNotOpen                            2
#define _ReadAVIFile_StatusCode_FrameNumberOutOfRange                    3
#define _ReadAVIFile_StatusCode_FrameReadError                           4
#define _ReadAVIFile_StatusCode_FrameTooLarge                            5

// --------------------------------------------------- Library Reference Classes --------------------------------------------------- //

// Read RAW video file information class structure
struct RAWVideoFileInfo {

    // RAW video file variables and objects
    bool IsFileOpenFlag = false;
    bool IsAVIFileFlag = false;
    unsigned int FrameWidth = 0;
    unsigned int FrameHeight = 0;
    double FrameRate = 0.0;
    unsigned long NumberOfFrames = 0;
    double DurationTime = 0.0;

};

// Read RAW snapshot file information class structure
struct RAWSnapShotFileInfo {

    // RAW snapshot file variables and objects
    bool FileErrorFlag = false;
    bool IsFileReady = false;
    bool IsPNGFileFlag = false;
    unsigned int FrameWidth = 0;
    unsigned int FrameHeight = 0;

};

// RAW video file identification class structure
struct RAWFileIDFormat {

    // RAW video file ID variables and objects
    unsigned char RAWIDCharData[200] = { 0 };
    unsigned short CameraPoolID = 0;
    unsigned int FileMetaDataSizeID = 0;
    unsigned int FileFrameWidthPixelOffsetID = 0;
    unsigned int FileFrameHeightPixelOffsetID = 0;
    float RecordingTempCorrectionSetting = 0;
    float RecordingAmbientTempSetting = 0;
    float RecordingReflectedTempSetting = 0;
    float RecordingHumiditySetting = 0;
    float RecordingEmissivitySetting = 0;
    unsigned int RecordingDistanceSetting = 0;

};

// -------------------------------- Common Video File Recording And Analysis Mode Handling Routines -------------------------------- //

void RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(unsigned int FrameWidth, unsigned int FrameHeight, unsigned char* RAWFrameDataArray,
    unsigned short CameraPoolID, unsigned int MetaDataSizeID, unsigned int FrameWidthPixelOffsetID, unsigned int FrameHeightPixelOffsetID,
    float CameraTempCorrectionSetting, float CameraAmbientTempSetting, float CameraReflectedTempSetting, float CameraHumiditySetting, float CameraEmissivitySetting, unsigned int CameraDistanceSetting);
RAWFileIDFormat RMH_AnalysisMode_ReadRAWMetaData(unsigned int FrameWidth, unsigned int FrameHeight, unsigned char* RAWFrameDataArray);
bool RMH_AnalysisMode_IsRAWMetaDataValid(RAWFileIDFormat* MetaData, unsigned int FrameWidth, unsigned int FrameHeight);

#endif /* RMH_AnalysisMode_Core_H */
