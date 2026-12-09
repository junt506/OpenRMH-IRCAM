/*
 *  RMH_AnalysisMode_Core.cpp
 *
 *  Author: Rune Mark Hansen
 *  Date: July 2023
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20: Copyright (c) 2026 qewave and contributors.
// From src/RMH_AnalysisMode_Routines.cpp (upstream 1557ef9), lines 32-197 (RAW identification/metadata row). No code changes.

#include "RMH_AnalysisMode_Core.h"

#include "RMH_MathConversions_Core.h"

void RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(unsigned int FrameWidth, unsigned int FrameHeight, unsigned char *RAWFrameDataArray,
    unsigned short CameraPoolID, unsigned int MetaDataSizeID, unsigned int FrameWidthPixelOffsetID, unsigned int FrameHeightPixelOffsetID, 
    float CameraTempCorrectionSetting, float CameraAmbientTempSetting, float CameraReflectedTempSetting, float CameraHumiditySetting, float CameraEmissivitySetting, unsigned int CameraDistanceSetting) {

    // This routine adds an extra row of data to the given frame metadata area.
    // The data is used to identify the data in a saved video or snapshot file, as well as the file itself
    // This is likewise used to add metadata to the recorded file.

    // Read the temporary array data and sort the kernel array
    const char* IdentificationDataPointer;
    unsigned int lineSize = FrameWidth * 3;
    unsigned int lineIndex = FrameHeight - 1;
    unsigned int startIndex = lineIndex * lineSize;
    unsigned char SettingsValueArray[4];

    // Write the identification data string of the file to the frame metadata area
    for (unsigned int i = 0; i < _RAWRecordingFileMetaDataIndex_IDStringStop; i++) {

        // Write characters to the frame metadata area
        RAWFrameDataArray[startIndex + i] = _RAWFileIDData_FileIDString[i];

    }

    // Write the camera pool identification data of the file to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraPool] = CameraPoolID;

    // Write the metadata size identification data of the file to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_MetaDataSizeMSB] = (MetaDataSizeID & 0xFF00) >> 8;
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_MetaDataSizeLSB] = MetaDataSizeID & 0x00FF;

    // Write the frame width pixel offsets identification data of the file to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_FrameWidthPixelOffsetMSB] = (FrameWidthPixelOffsetID & 0xFF00) >> 8;
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_FrameWidthPixelOffsetLSB] = FrameWidthPixelOffsetID & 0x00FF;

    // Write the frame height pixel offsets identification data of the file to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_FrameHeightPixelOffsetMSB] = (FrameHeightPixelOffsetID & 0xFF00) >> 8;
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_FrameHeightPixelOffsetLSB] = FrameHeightPixelOffsetID & 0x00FF;

    // Convert the temperature correction value to 4x8-bit
    RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(CameraTempCorrectionSetting, &SettingsValueArray[0]);
    // Write the temperature correction value of the thermal camera to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraTempCorrectionMSB] = SettingsValueArray[0];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraTempCorrectionLSB1] = SettingsValueArray[1];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraTempCorrectionLSB2] = SettingsValueArray[2];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraTempCorrectionLSB3] = SettingsValueArray[3];

    // Convert the ambient temperature value to 4x8-bit
    RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(CameraAmbientTempSetting, &SettingsValueArray[0]);
    // Write the ambient temperature value of the thermal camera to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraAmbientTempMSB] = SettingsValueArray[0];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraAmbientTempLSB1] = SettingsValueArray[1];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraAmbientTempLSB2] = SettingsValueArray[2];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraAmbientTempLSB3] = SettingsValueArray[3];

    // Convert the reflected temperature value to 4x8-bit
    RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(CameraReflectedTempSetting, &SettingsValueArray[0]);
    // Write the reflected temperature value of the thermal camera to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraReflectedTempMSB] = SettingsValueArray[0];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraReflectedTempLSB1] = SettingsValueArray[1];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraReflectedTempLSB2] = SettingsValueArray[2];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraReflectedTempLSB3] = SettingsValueArray[3];

    // Convert the humidity setting value to 4x8-bit
    RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(CameraHumiditySetting, &SettingsValueArray[0]);
    // Write the humidity setting value of the thermal camera to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraHumidityMSB] = SettingsValueArray[0];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraHumidityLSB1] = SettingsValueArray[1];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraHumidityLSB2] = SettingsValueArray[2];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraHumidityLSB3] = SettingsValueArray[3];

    // Convert the emissivity setting value to 4x8-bit
    RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(CameraEmissivitySetting, &SettingsValueArray[0]);
    // Write the emissivity setting value of the thermal camera to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraEmissivityMSB] = SettingsValueArray[0];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraEmissivityLSB1] = SettingsValueArray[1];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraEmissivityLSB2] = SettingsValueArray[2];
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraEmissivityLSB3] = SettingsValueArray[3];

    // Write the distance setting value of the thermal camera to the frame metadata area
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraDistanceMSB] = (CameraDistanceSetting & 0xFF00) >> 8;
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_CameraDistanceLSB] = CameraDistanceSetting & 0x00FF;

    // Write the end character of the file - indicates the end of the ID data
    RAWFrameDataArray[startIndex + _RAWRecordingFileMetaDataIndex_DataEndChar] = '!';

}

RAWFileIDFormat RMH_AnalysisMode_ReadRAWMetaData(unsigned int FrameWidth, unsigned int FrameHeight, unsigned char* RAWFrameDataArray) {

    // This routine reads the identification/metadata of the RAW file.
    // The data is used to identify the data in the file and whether the file is a RAW file for analysis in snapshot or recording "Analysis Mode"

    // Read the temporary array data and sort the kernel array
    RAWFileIDFormat FileIDData;
    unsigned int LineSize = FrameWidth * 3;
    unsigned int LineIndex = FrameHeight - 1;
    unsigned int StartIndex = LineIndex * LineSize;
    unsigned char SettingsValueArray[4];

    // Loop from the start index of the added metadata row
    for (unsigned int i = StartIndex, j = 0; i < StartIndex + LineSize; i++, j++) {

        // Read the identification characters of the file
        if (j <= _RAWRecordingFileMetaDataIndex_IDStringStop) {  FileIDData.RAWIDCharData[j] = RAWFrameDataArray[i]; }
        // Read the camera pool metadata of the file
        if (j == _RAWRecordingFileMetaDataIndex_CameraPool) { FileIDData.CameraPoolID = RAWFrameDataArray[i]; }
        // Read the metadata size metadata of the file
        if (j == _RAWRecordingFileMetaDataIndex_MetaDataSizeMSB) { FileIDData.FileMetaDataSizeID = ((unsigned int)RAWFrameDataArray[i] << 8) | (unsigned int)RAWFrameDataArray[i + 1]; }
        // Read the frame width pixel offsets metadata
        if (j == _RAWRecordingFileMetaDataIndex_FrameWidthPixelOffsetMSB) { FileIDData.FileFrameWidthPixelOffsetID = ((unsigned int)RAWFrameDataArray[i] << 8) | (unsigned int)RAWFrameDataArray[i + 1]; }
        // Read the frame height pixel offsets metadata
        if (j == _RAWRecordingFileMetaDataIndex_FrameHeightPixelOffsetMSB) { FileIDData.FileFrameHeightPixelOffsetID = ((unsigned int)RAWFrameDataArray[i] << 8) | (unsigned int)RAWFrameDataArray[i + 1]; }

        // Read the temperature correction parameter of the thermal camera
        if (j == _RAWRecordingFileMetaDataIndex_CameraTempCorrectionMSB) { FileIDData.RecordingTempCorrectionSetting = RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(RAWFrameDataArray[i + 0], RAWFrameDataArray[i + 1], RAWFrameDataArray[i + 2], RAWFrameDataArray[i + 3]); }
        // Read the ambient temperature parameter of the thermal camera
        if (j == _RAWRecordingFileMetaDataIndex_CameraAmbientTempMSB) { FileIDData.RecordingAmbientTempSetting = RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(RAWFrameDataArray[i + 0], RAWFrameDataArray[i + 1], RAWFrameDataArray[i + 2], RAWFrameDataArray[i + 3]); }
        // Read the reflected temperature parameter of the thermal camera
        if (j == _RAWRecordingFileMetaDataIndex_CameraReflectedTempMSB) { FileIDData.RecordingReflectedTempSetting = RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(RAWFrameDataArray[i + 0], RAWFrameDataArray[i + 1], RAWFrameDataArray[i + 2], RAWFrameDataArray[i + 3]); }
        // Read the humidity setting parameter of the thermal camera
        if (j == _RAWRecordingFileMetaDataIndex_CameraHumidityMSB) { FileIDData.RecordingHumiditySetting = RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(RAWFrameDataArray[i + 0], RAWFrameDataArray[i + 1], RAWFrameDataArray[i + 2], RAWFrameDataArray[i + 3]); }
        // Read the emissivity setting parameter of the thermal camera
        if (j == _RAWRecordingFileMetaDataIndex_CameraEmissivityMSB) { FileIDData.RecordingEmissivitySetting = RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(RAWFrameDataArray[i + 0], RAWFrameDataArray[i + 1], RAWFrameDataArray[i + 2], RAWFrameDataArray[i + 3]); }
        // Read the distance setting parameter of the thermal camera
        if (j == _RAWRecordingFileMetaDataIndex_CameraDistanceMSB) { FileIDData.RecordingDistanceSetting = ((unsigned int)RAWFrameDataArray[i] << 8) | (unsigned int)RAWFrameDataArray[i + 1]; }

        // Check whether the end character has been reached
        if (RAWFrameDataArray[i] == '!') {

            // Break the for loop
            break;

        }
        
    }
    
    // Return the identification data structure
    return FileIDData;

}

bool RMH_AnalysisMode_IsRAWMetaDataValid(RAWFileIDFormat* MetaData, unsigned int FrameWidth, unsigned int FrameHeight) {

    // This routine checks that the metadata read from a RAW file is consistent with the frame it describes.
    // The values come from the file, so they are checked before they are used to index the frame buffers.
    // The routine returns true if the metadata can be used safely.

    // The frame itself must fit the frame buffers
    if (RMH_FrameBuffer_IsFrameSizeSupported(FrameWidth, FrameHeight) == false) { return false; }

    // The camera pool must be one of the defined pools (1 - 6); the loader must accept every pool the
    // program can write, even ones that cannot save a RAW snapshot today (see
    // RMH_IRThermalCamera_ConvertCapturedRawImageDataToSnapshotPNG), so that it does not reject a future one
    if (MetaData->CameraPoolID < 1 || MetaData->CameraPoolID > 6) { return false; }

    // The metadata rows must be fewer than the frame rows
    if (MetaData->FileMetaDataSizeID >= FrameHeight) { return false; }

    // The pixel offsets must lie inside the frame
    if (MetaData->FileFrameWidthPixelOffsetID >= FrameWidth) { return false; }
    if (MetaData->FileFrameHeightPixelOffsetID >= FrameHeight) { return false; }

    // Return: the metadata is valid
    return true;

}
