
/*
 *  RMH_ThermalCameraSupport_Core.h
 *
 *  Author: Rune Mark Hansen
 *  Date: april 2023
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20: Copyright (c) 2026 qewave and contributors.
//
// The portable part of src/RMH_ThermalCameraSupport_Library.h: the camera state class and the routines that
// only compute (decode, metadata, calibration, look-up table, pixel temperature, ROI, AGC). Device I/O and
// WinForms routines stay in the legacy app and are replaced by camera/ and app/ in the port.
// Differences from the legacy declarations are marked [port].

#pragma once

#ifndef RMH_ThermalCameraSupport_Core_H
#define RMH_ThermalCameraSupport_Core_H

// Included libraries
#include <string>
#include <vector>

// [port] Image resolution macros, from src/RMH_ImageProcessing_Library.h (which is not portable)
#ifndef _ImageProcessing_ImageResolution_8Bit
#define _ImageProcessing_ImageResolution_8Bit           255
#define _ImageProcessing_ImageResolution_14Bit          16383
#define _ImageProcessing_ImageResolution_16Bit          65535
#endif

// ------------------------------ Library Reference Classes ------------------------------- //

// ROI area pixel information class structure
struct ROIAreaPixelInfoFormat {

    // Maximum/minimum pixel parameters
    double MaxValue = 0.0;
    double MinValue = 0.0;
    double AvgValue = 0.0;
    unsigned int ROIMaxPixelWidth = 0;
    unsigned int ROIMaxPixelHeight = 0;
    unsigned int ROIMinPixelWidth = 0;
    unsigned int ROIMinPixelHeight = 0;
    unsigned int ROIAreaNmbOfPixels = 0;

};

// ----------------------------------- Associated Classes ----------------------------------- //

// Associated namespace for the class
namespace ThermalCameraDevice {

    // IR camera device information class
    class IRCameraDeviceFormat {
    public:

        // Thermal camera identification index and pool variables
        unsigned int SellectedCameraIndex = 0;
        unsigned short ThermalCameraSupportPool = 0;

        // Frame pixel data width/height offset parameters
        unsigned int FrameWidthPixelOffset = 0;
        unsigned int FrameHeightPixelOffset = 0;

        // Camera frame rate variables
        double FrameRate = 0.0;
        double CameraFrameRateSum = 0.0;
        unsigned int CameraFrameRateSumCounter = 0;
        double CameraAverageFrameRate = 0.0;

        // Miscellaneous variables & objects
        std::string StatusMessage = "NAN";
        bool ConnectedFlag = false;
        bool isStreaming = false;
        unsigned long NumbOfCapturedFrames = 0;
        unsigned char CurrentIRTempRangeFlag = 1; // '1' - LowRange, '2' - High Range

        // Supported thermal camera pool 2 specific variables
        double ObjectEnvirTempCorrectionFactor = 0.0;
        double ObjectEnvirTempCorrectionOffset = 0.0;

        // Constant variables & objects
        std::string CameraDeviceName = "NAN";
        std::string CameraSystemDevicePath = "NAN";
        unsigned char IRCameraDeviceIndex = 0;
        double fpa_off = 0.0;
        double fpa_div = 0.0;
        double CalValue0Offset = 0.0;
        double CalValue0Fpamul = 0.0;
        unsigned int MetaData1Index = 0;
        unsigned int MetaData2Index = 0;
        unsigned int MetaData3Index = 0;
        unsigned int FrameWidth = 0;
        unsigned int FrameHeight = 0;
        unsigned int FrameMetadataSize = 0;

        // Static metadata variables & objects
        unsigned short Tmax_X = 0;            // Frame max temp X coordinate
        unsigned short Tmax_Y = 0;            // Frame max temp Y coordinate
        unsigned short Tmax_Tmp_Raw = 0;      // Frame max temp raw data
        unsigned short Tmin_X = 0;            // Frame min temp X coordinate
        unsigned short Tmin_Y = 0;            // Frame min temp Y coordinate
        unsigned short Tmin_Tmp_Raw = 0;      // Frame min temp raw data
        double Tavg_Tmp_Raw = 0;              // Frame sensor average value
        unsigned short Center_Tmp_Raw = 0;    // Frame center temp raw data
        unsigned short temp_fpa_Raw = 0;      // IR camera detector temp raw data
        unsigned short temp_shutter_Raw = 0;  // IR camera shutter temp raw data
        unsigned short temp_core_Raw = 0;     // IR camera core temp raw data
        double temp_fpa = 0.0;                // IR camera detector temp (calculated)
        double temp_shutter = 0.0;            // IR camera shutter temp (calculated)
        double temp_core = 0.0;               // IR camera core temp (calculated)

        // Static calibration variables
        float CalValue0 = 0.0;
        float CalValue1 = 0.0;
        float CalValue2 = 0.0;
        float CalValue3 = 0.0;
        float CalValue4 = 0.0;
        float CalValue5 = 0.0;

        // Internal camera configuration parameter variables
        float TemperatureCorrectionSetting = 0.0;
        float ReflectedTemperatureSetting = 0.0;
        float AmbientTemperatureSetting = 0.0;
        float HumiditySetting = 0.0;
        float EmissivitySetting = 0.0;
        float DistanceSetting = 0.0;

        // Camera temperature look-up table array
        double TemperatureLookUpTabel[16384];

    };

}

// ---------------------------------- Camera Initialization Routine ---------------------------------- //

void RMH_IRThermalCamera_InitIRCameraConstants(ThermalCameraDevice::IRCameraDeviceFormat* CameraStatus, unsigned short SupportedCameraPool);

// ---------------------------------- Raw Image Data To Raw Thermal Data Conversion Routine ---------------------------------- //

// [port] ImageCMOSNonUniformityMapData was a global (pool 3 NUC map); nullptr reads as all zeros.
// Buffer contract (as in the legacy app, whose buffers hold MaximumFrameDataArraySize elements):
//   YUY2in must hold (FrameHeightPixelOffset*FrameWidth + FrameWidthPixelOffset + ceil4(FrameWidth*FrameHeight)) * 2 bytes,
//   ThermalDataRaw must hold ceil4(FrameWidth*FrameHeight) values. ircam::decodeFrame() handles this for you.
double RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned char* YUY2in, unsigned short* ThermalDataRaw, const double* ImageCMOSNonUniformityMapData);
void RMH_IRThermalCamera_Convert14BitThermalDataArrayToYUY2(unsigned short* ThermalData, unsigned char* YUY2Out, unsigned int FrameWidth, unsigned int FrameHeight);

// --------------------------------- Thermal Camera Region Of Interest (ROI) Handling Routine --------------------------------- //

ROIAreaPixelInfoFormat RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short* ThermalData, unsigned int FrameWidth, unsigned int AreaX0Pos, unsigned int AreaY0Pos, unsigned int AreaWidth, unsigned int AreaHeight, bool ReturnROIPixels, unsigned short* ROIAreaRawPixelValues, unsigned short SupportedCameraPool);

// --------------------------------- Thermal Camera Pool-Specific Image Processing Routine -------------------------------- //

// [port] The global IRCamera is an explicit first parameter.
void RMH_IRThermalCamera_LinearAutomaticGainControlTemp(const ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short* ThermalData, unsigned short* GainGrayscale, unsigned int FrameWidth, unsigned int FrameHeight, double MaxOutPixelVal, double MinOutPixelVal, double MaxInPixelVal, double MinInPixelVal, float TempUnitScaleFactor, float TempUnitOffsetFactor);

// -------------------------------------------- Camera Frame Data Handling Routines ------------------------------------------- //

void RMH_IRThermalCamera_ReadCalFrameMetaData(unsigned short* ThermalData, ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool);
void RMH_IRThermalCamera_ReadCalibrationParameters(unsigned short* ThermalData, ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool);

// --------------------------------------- Camera Configuration Data Handling Routines --------------------------------------- //

void RMH_IRThermalCamera_ReadCameraConfigParameters(unsigned short* ThermalData, ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool);

// --------------------------------------------- Thermodynamic Calculation Routines --------------------------------------------- //

double RMH_IRThermalCamera_CalAtmosphericWaterVaporContribution(double Humidity, double AmbientTemp);
double RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(double Omega, unsigned short DistanceMeters);  // defect D2: distance truncated

// --------------------------------------------- Thermographic Calculation Routines ---------------------------------------------- //

void RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool);
double RMH_IRThermalCamera_ReadPixelTemperature(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short PixelValue, unsigned short SupportedCameraPool);
double RMH_IRThermalCamera_ReadFramePixelTemperature(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short* ThermalData, unsigned short PixelWidth, unsigned short PixelHeight, unsigned short SupportedCameraPool);

// ------------------------------------------------------------------------------------------------------------------------------- //

#endif /* RMH_ThermalCameraSupport_Core_H */
