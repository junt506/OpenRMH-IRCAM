/*
 *  RMH_ThermalCameraSupport_Core.cpp
 *
 *  Author: Rune Mark Hansen
 *  Date: april 2023
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20 (no /clr, no WinForms): Copyright (c) 2026 qewave and contributors.
//
// The routines below are the author's code from src/RMH_ThermalCameraSupport_Library.cpp at upstream commit
// 1557ef9, copied verbatim (line ranges in the section markers) except for these mechanical edits:
//   1. 'register' removed (12 places) - removed from C++17, never changed behaviour.
//   2. RMH_IRThermalCamera_LinearAutomaticGainControlTemp: the global IRCamera is an explicit first parameter
//      (26 uses of 'IRCamera.' became 'IRCamera->').
//   3. RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray: the global pool 3 NUC map is a parameter;
//      nullptr reads as all zeros, which is the global's state before any calibration.
//   4. RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable: the WinForms status message is left to the caller.
// Behaviour must not change: tests/core/test_camera_core.cpp and the cross-check against tests/tools/ircam_raw.py
// pin it. Physics fixes (docs/DEFECTS.md D1, D2, D10) belong in core/src/radiometry.*, not here.

#include "RMH_ThermalCameraSupport_Core.h"

#include <math.h>

#include <RMH_FrameBufferLimits.h>
#include <RMH_SupportedIRCameras_Resources.h>

#include "RMH_MathConversions_Core.h"

using namespace ThermalCameraDevice;

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 440-616: InitIRCameraConstants ----

void RMH_IRThermalCamera_InitIRCameraConstants(ThermalCameraDevice::IRCameraDeviceFormat* CameraStatus, unsigned short SupportedCameraPool) {

	// This routine sets the calibration, metadata and frame data constants of the connected IR camera.
	// These depend on the physical resolution of the IR sensor and the supported pool

	// Local variables - frame height minus metadata
	unsigned int FrameHeightMinusMeta = CameraStatus->FrameHeight - CameraStatus->FrameMetadataSize;

	// Which supported camera pool is selected
	switch (SupportedCameraPool) {

		// ------------------------------------ Supported Camera Pool 1 ------------------------------------ //

		case _SupportedThermalCameras_Pool_1:

			// Set the default zero calibration parameters
			CameraStatus->CalValue0Offset = 390.0;
			CameraStatus->CalValue0Fpamul = 7.05;

			// Calculate the length to the start of metadata 1
			CameraStatus->MetaData1Index = CameraStatus->FrameWidth * FrameHeightMinusMeta;

			// Check the pixel width of the IR sensor
			switch (CameraStatus->FrameWidth) {

				// For 640x IR sensors
				case 640:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 6867;
					CameraStatus->fpa_div = 33.8;
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth * 3;

				break;

				// For 384x IR sensors
				case 384:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 7800;
					CameraStatus->fpa_div = 36.0;
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth * 3;

				break;

				// For 256x IR sensors
				case 256:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 8617;
					CameraStatus->fpa_div = 37.682;
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth;
					// Update the zero calibration parameters
					CameraStatus->CalValue0Offset = 170.0;
					CameraStatus->CalValue0Fpamul = 0.0;

				break;

				// For 240x IR sensors
				case 240:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 7800;
					CameraStatus->fpa_div = 36.0;
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth;

				break;

			}

			// Calculate the matrix index for metadata 1 and metadata 2
			CameraStatus->MetaData1Index = CameraStatus->MetaData1Index - 1;
			CameraStatus->MetaData2Index = CameraStatus->MetaData2Index - 1;

		break;

		// ------------------------------------ Supported Camera Pool 2 ------------------------------------ //

		case _SupportedThermalCameras_Pool_2:

			// Set metadata index 1 for the max/min/center frame data
			CameraStatus->MetaData1Index = CameraStatus->FrameWidth * (CameraStatus->FrameHeight - CameraStatus->FrameMetadataSize);

		break;

		// ------------------------------------ Supported Camera Pool 3 ------------------------------------ //

		case _SupportedThermalCameras_Pool_3:

			// Set the default zero calibration parameters
			CameraStatus->CalValue0Offset = 390.0;
			CameraStatus->CalValue0Fpamul = 7.05;

			// Calculate the length to the start of metadata 1
			CameraStatus->MetaData1Index = CameraStatus->FrameWidth * FrameHeightMinusMeta;

			// Check the pixel width of the IR sensor
			switch (CameraStatus->FrameWidth) {

				// For 640x IR sensors
				case 640:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 6867;
					CameraStatus->fpa_div = 33.8;
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth * 3;

				break;

				// For 384x IR sensors
				case 384:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 7800;
					CameraStatus->fpa_div = 36.0;
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth * 3;

				break;

				// For 256x IR sensors
				case 256:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 8617; 
					CameraStatus->fpa_div = 13.9; // 37.682
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth;
					// Update the zero calibration parameters
					//CameraStatus->CalValue0Offset = 170.0;
					//CameraStatus->CalValue0Fpamul = 0.0;

				break;

				// For 240x IR sensors
				case 240:

					// Set the detector temperature calibration constants
					CameraStatus->fpa_off = 7800;
					CameraStatus->fpa_div = 36.0;
					// Calculate the length to the start of metadata 2
					CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth;

				break;

			}

			// Calculate the matrix index for metadata 1 and metadata 2
			CameraStatus->MetaData1Index = CameraStatus->MetaData1Index - 1;
			CameraStatus->MetaData2Index = CameraStatus->MetaData2Index - 1;

			// Set metadata index 3 for the max/min/center frame data
			CameraStatus->MetaData3Index = CameraStatus->FrameWidth * (CameraStatus->FrameHeight - CameraStatus->FrameMetadataSize);

		break;

		// ------------------------------------ Supported Camera Pool 4 (and Pool 5/6 - identical frame layout) ------------------------------------ //

		case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5: case _SupportedThermalCameras_Pool_6:

			// Set metadata index 1
			CameraStatus->MetaData1Index = CameraStatus->FrameWidth * (CameraStatus->FrameHeight - CameraStatus->FrameMetadataSize);
			// Set metadata index 2
			CameraStatus->MetaData2Index = CameraStatus->MetaData1Index + CameraStatus->FrameWidth;

		break;

		// ---------------------------------------------------------------------------------------------------- //

	}

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 892-1108: ConvertYUY2To14BitThermalDataArray ----

double RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned char* YUY2in, unsigned short* ThermalDataRaw, const double* ImageCMOSNonUniformityMapData) {

	// This routine converts the raw 24-bit YUY2 camera data to a 14-bit raw thermographic data array containing the raw thermal camera sensor intensity values
	// Maximum, minimum and center data are appended to the end of the thermal data array if the selected thermal camera pool requires it.
	// The format of the appended maximum, minimum and center data (at the end of the thermal data array) is: [Max_X Max_Y Max_Raw Min_X Min_Y Min_Raw Center_Raw].
	// These have the following index values: (FrameHeightOffset * FrameWidth) + n -> n = 0 - 6
	// The routine returns the average value of the converted thermal data as a 32-bit double.

	// Read the temporary array data and sort the kernel array
	unsigned short PixelXCoordinate = 0;
	unsigned short PixelYCoordinate = 0;
	unsigned short CenterPixelValue = 0;
	unsigned int CenterPixelIndex = 0;
	unsigned short MaximumPixelValue = 0;
	unsigned short MaximumPixelXCoord = 0;
	unsigned short MaximumPixelYCoord = 0;
	unsigned short MinimumPixelValue = 65535;
	unsigned short MinimumPixelXCoord = 0;
	unsigned short MinimumPixelYCoord = 0;
	unsigned short Pixel16BitValue[4];
	bool AddMaxMinCenterDataToThermalDataArray = false;
	unsigned int AddMaxMinCenterStopIndex = 0;
	unsigned int FrameDataArrayOffset = (IRCamera->FrameHeightPixelOffset * IRCamera->FrameWidth) + IRCamera->FrameWidthPixelOffset;
	bool PerformNonUniformityCorrection = false;
	unsigned long long int ThermalDataAverageValue = 0;
	unsigned long FrameSizeMinusMeta = IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize);

	// Refuse frame geometry that would read or write outside the frame buffers (the values can come from a file)
	if (RMH_FrameBuffer_IsFrameSizeSupported(IRCamera->FrameWidth, IRCamera->FrameHeight) == false || IRCamera->FrameMetadataSize >= IRCamera->FrameHeight ||
		((unsigned long long)IRCamera->FrameHeightPixelOffset * IRCamera->FrameWidth + IRCamera->FrameWidthPixelOffset + (unsigned long long)IRCamera->FrameWidth * IRCamera->FrameHeight) * 2 + 8 > MaximumFrameDataArraySize) {

		// Return: no data converted
		return 0.0;

	}

	// Check which thermal camera pool has been selected
	switch (IRCamera->ThermalCameraSupportPool) {

		// Supported camera pool 1
		case _SupportedThermalCameras_Pool_1:

			// Convert all data bytes
			IRCamera->FrameHeight = IRCamera->FrameHeight;

			// Max/min/center data must NOT be appended to the end of the thermal frame data array
			// since they are already part of the frame metadata
			AddMaxMinCenterDataToThermalDataArray = false;

			// Set the stop index for the max/min/center data
			AddMaxMinCenterStopIndex = IRCamera->FrameWidth * IRCamera->FrameHeight;

			// Do not perform non-uniformity correction of the image data
			PerformNonUniformityCorrection = false;

		break;

		// Supported camera pools 2, 4, 5 and 6
		case _SupportedThermalCameras_Pool_2: case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5: case _SupportedThermalCameras_Pool_6:

			// Convert only the metadata area
			IRCamera->FrameHeight = IRCamera->FrameHeight;
					
			// Calculate the array index value of the center pixel
			CenterPixelIndex = ((IRCamera->FrameHeight - IRCamera->FrameMetadataSize) * 0.5) * IRCamera->FrameWidth + (IRCamera->FrameWidth * 0.5);

			// Max/min/center data must be appended to the end of the thermal frame data array
			AddMaxMinCenterDataToThermalDataArray = true;

			// Set the stop index for the max/min/center data
			AddMaxMinCenterStopIndex = IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize);

		break;

		// Supported camera pool 3
		case _SupportedThermalCameras_Pool_3: 

			// Convert all data bytes
			IRCamera->FrameHeight = IRCamera->FrameHeight;

			// Calculate the array index value of the center pixel
			CenterPixelIndex = ((IRCamera->FrameHeight - IRCamera->FrameMetadataSize) * 0.5) * IRCamera->FrameWidth + (IRCamera->FrameWidth * 0.5);

			// Max/min/center data must be appended to the end of the thermal frame data array
			AddMaxMinCenterDataToThermalDataArray = true;

			// Set the stop index for the max/min/center data
			AddMaxMinCenterStopIndex = IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize);

			// Perform non-uniformity correction of the image data
			PerformNonUniformityCorrection = true;

		break;

	}

	// Loop through all YUY2 band pixels - FrameDataArrayOffset * 2 -> (2 x 8-bit)
	for (unsigned int i = 0, j = FrameDataArrayOffset * 2; i < (IRCamera->FrameWidth * IRCamera->FrameHeight); i += 4, j += 8) {
		
		// Read and convert the camera band data to 16-bit pixel data (14-bit full scale) - YUY2 high and low byte to a combined 16-bit integer
		Pixel16BitValue[0] = ((unsigned short)(*(YUY2in + (j + 1))) << 8) | ((unsigned short)*(YUY2in + (j + 0)));
		Pixel16BitValue[1] = ((unsigned short)(*(YUY2in + (j + 3))) << 8) | ((unsigned short)*(YUY2in + (j + 2)));
		Pixel16BitValue[2] = ((unsigned short)(*(YUY2in + (j + 5))) << 8) | ((unsigned short)*(YUY2in + (j + 4)));
		Pixel16BitValue[3] = ((unsigned short)(*(YUY2in + (j + 7))) << 8) | ((unsigned short)*(YUY2in + (j + 6)));
	
		// Do not limit the 16-bit pixel values in the metadata area
		if (i < FrameSizeMinusMeta) {

			// Should the image data be non-uniformity corrected
			if (PerformNonUniformityCorrection == true) {

				// Perform non-uniformity correction of the image data by subtracting the non-uniformity map data.
				Pixel16BitValue[0] = (unsigned short)((double)(Pixel16BitValue[0]) - (ImageCMOSNonUniformityMapData != nullptr ? ImageCMOSNonUniformityMapData[i + 0] : 0.0));
				Pixel16BitValue[1] = (unsigned short)((double)(Pixel16BitValue[1]) - (ImageCMOSNonUniformityMapData != nullptr ? ImageCMOSNonUniformityMapData[i + 1] : 0.0));
				Pixel16BitValue[2] = (unsigned short)((double)(Pixel16BitValue[2]) - (ImageCMOSNonUniformityMapData != nullptr ? ImageCMOSNonUniformityMapData[i + 2] : 0.0));
				Pixel16BitValue[3] = (unsigned short)((double)(Pixel16BitValue[3]) - (ImageCMOSNonUniformityMapData != nullptr ? ImageCMOSNonUniformityMapData[i + 3] : 0.0));

				// Limit the maximum pixel values to 14-bit full scale 
				if (Pixel16BitValue[0] > _ImageProcessing_ImageResolution_14Bit) { Pixel16BitValue[0] = _ImageProcessing_ImageResolution_14Bit; }
				if (Pixel16BitValue[1] > _ImageProcessing_ImageResolution_14Bit) { Pixel16BitValue[1] = _ImageProcessing_ImageResolution_14Bit; }
				if (Pixel16BitValue[2] > _ImageProcessing_ImageResolution_14Bit) { Pixel16BitValue[2] = _ImageProcessing_ImageResolution_14Bit; }
				if (Pixel16BitValue[3] > _ImageProcessing_ImageResolution_14Bit) { Pixel16BitValue[3] = _ImageProcessing_ImageResolution_14Bit; }

			}

			// Accumulate the converted values into the total sum
			ThermalDataAverageValue = ThermalDataAverageValue + (Pixel16BitValue[0] + Pixel16BitValue[1] + Pixel16BitValue[2] + Pixel16BitValue[3]);

		}

		// Should max/min/center data be appended to the end of the thermal frame data array
		if (AddMaxMinCenterDataToThermalDataArray == true) {

			// Loop over each band pixel value read
			for (unsigned int n = 0; n < 4; n++) {

				// Check the stop index for the max/min/center values
				if (i < AddMaxMinCenterStopIndex) {

					// Check for the maximum pixel value
					if (Pixel16BitValue[n] > MaximumPixelValue) {

						// Update the maximum pixel value
						MaximumPixelValue = Pixel16BitValue[n];

						// Read the X/Y coordinates of the maximum value
						MaximumPixelXCoord = PixelXCoordinate;
						MaximumPixelYCoord = PixelYCoordinate;

					}

					// Check for the minimum pixel value
					if (Pixel16BitValue[n] < MinimumPixelValue) {

						// Update the minimum pixel value
						MinimumPixelValue = Pixel16BitValue[n];

						// Read the X/Y coordinates of the minimum value
						MinimumPixelXCoord = PixelXCoordinate;
						MinimumPixelYCoord = PixelYCoordinate;

					}

					// Increment the pixel X coordinate variable 
					PixelXCoordinate = PixelXCoordinate + 1;

					// If the X coordinate variable is greater than or equal to the frame width
					if (PixelXCoordinate >= IRCamera->FrameWidth) {

						// Reset the pixel X coordinate
						PixelXCoordinate = 0;

						// Increment the pixel Y coordinate variable 
						PixelYCoordinate = PixelYCoordinate + 1;

						// If the Y coordinate variable is greater than or equal to the frame height
						if (PixelYCoordinate >= IRCamera->FrameHeight) {

							// Reset the pixel Y coordinate
							PixelYCoordinate = 0;

						}

					}

				}

			}

		}

		// Loop through all baseline band pixels
		*(ThermalDataRaw + (i + 0)) = Pixel16BitValue[0];
		*(ThermalDataRaw + (i + 1)) = Pixel16BitValue[1];
		*(ThermalDataRaw + (i + 2)) = Pixel16BitValue[2];
		*(ThermalDataRaw + (i + 3)) = Pixel16BitValue[3];

	}

	// Should max/min/center data be appended to the end of the thermal frame data array
	if (AddMaxMinCenterDataToThermalDataArray == true) {

		// Append the max/min/center data to the end of the thermal frame data array
		*(ThermalDataRaw + (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) + 0) = MaximumPixelXCoord;
		*(ThermalDataRaw + (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) + 1) = MaximumPixelYCoord;
		*(ThermalDataRaw + (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) + 2) = MaximumPixelValue;
		*(ThermalDataRaw + (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) + 3) = MinimumPixelXCoord;
		*(ThermalDataRaw + (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) + 4) = MinimumPixelYCoord;
		*(ThermalDataRaw + (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) + 5) = MinimumPixelValue;
		*(ThermalDataRaw + (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) + 6) = *(ThermalDataRaw + CenterPixelIndex);

	}

	// Return the average value of the thermal frame data
	return (double)ThermalDataAverageValue / (double)FrameSizeMinusMeta;

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1110-1130: Convert14BitThermalDataArrayToYUY2 ----

void RMH_IRThermalCamera_Convert14BitThermalDataArrayToYUY2(unsigned short* ThermalData, unsigned char* YUY2Out, unsigned int FrameWidth, unsigned int FrameHeight) {

	// This routine converts a given 16-bit (14-bit full scale) thermographic data array to a YUY2 array.
	// The routine is used as part of the NUC data compensation in "Recording analysis mode", when saving video data that is NUC corrected.

	// Loop through all thermographic data array pixels
	for (unsigned int i = 0, j = 0; i < (FrameWidth * FrameHeight); i += 4, j += 8) {

		// Convert the thermographic data array to a YUY2 array
		*(YUY2Out + (j + 0)) = (unsigned char)(ThermalData[i + 0] & 0x00FF);
		*(YUY2Out + (j + 1)) = (unsigned char)((ThermalData[i + 0] & 0xFF00) >> 8);
		*(YUY2Out + (j + 2)) = (unsigned char)(ThermalData[i + 1] & 0x00FF);
		*(YUY2Out + (j + 3)) = (unsigned char)((ThermalData[i + 1] & 0xFF00) >> 8);
		*(YUY2Out + (j + 4)) = (unsigned char)(ThermalData[i + 2] & 0x00FF);
		*(YUY2Out + (j + 5)) = (unsigned char)((ThermalData[i + 2] & 0xFF00) >> 8);
		*(YUY2Out + (j + 6)) = (unsigned char)(ThermalData[i + 3] & 0x00FF);
		*(YUY2Out + (j + 7)) = (unsigned char)((ThermalData[i + 3] & 0xFF00) >> 8);

	}

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1134-1235: LinearAutomaticGainControlTemp ----

void RMH_IRThermalCamera_LinearAutomaticGainControlTemp(const ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short* ThermalData, unsigned short* GainGrayscale, unsigned int FrameWidth, unsigned int FrameHeight, double MaxOutPixelVal, double MinOutPixelVal, double MaxInPixelVal, double MinInPixelVal, float TempUnitScaleFactor, float TempUnitOffsetFactor) {

	// Write the background palette RGB values to the output array pointer
	// Write the background palette RGB values to the output array pointer
	// My algorithm is linearized as: y = a * x + b

	// // Image Resolution Format Reference Macros
	double PixelValue1 = 0.0;
	double PixelValue2 = 0.0;
	double PixelValue3 = 0.0;
	double PixelValue4 = 0.0;
	
	// Calculate the linear scaling factor (a parameter)
	double LinearScaleFactor = ((double)MinOutPixelVal - (double)MaxOutPixelVal) / ((double)MinInPixelVal - (double)MaxInPixelVal);
	// Calculate the linear offset scaling (b parameter)
	double OffsetScale = -LinearScaleFactor * (double)MaxInPixelVal + (double)MaxOutPixelVal;

	// The AGC image data is then passed on to the pointer array.
	for (unsigned int i = 0; i < (FrameWidth * FrameHeight); i += 4) {

		// Which supported camera pool is selected (applies to both pool 1 and 3)
		if (IRCamera->ThermalCameraSupportPool == _SupportedThermalCameras_Pool_1 || IRCamera->ThermalCameraSupportPool == _SupportedThermalCameras_Pool_3) {

			// Calculate the pixel temperature from the raw pixel data
			PixelValue1 = *(ThermalData + i);
			PixelValue2 = *(ThermalData + i + 1);
			PixelValue3 = *(ThermalData + i + 2);
			PixelValue4 = *(ThermalData + i + 3);

			// Read the pixel temperature from the look-up table
			PixelValue1 = IRCamera->TemperatureLookUpTabel[*(ThermalData + i) & 0x3FFF];
			PixelValue2 = IRCamera->TemperatureLookUpTabel[*(ThermalData + i + 1) & 0x3FFF];
			PixelValue3 = IRCamera->TemperatureLookUpTabel[*(ThermalData + i + 2) & 0x3FFF];
			PixelValue4 = IRCamera->TemperatureLookUpTabel[*(ThermalData + i + 3) & 0x3FFF];

		}
		else if (IRCamera->ThermalCameraSupportPool == _SupportedThermalCameras_Pool_2 || IRCamera->ThermalCameraSupportPool == _SupportedThermalCameras_Pool_4 || IRCamera->ThermalCameraSupportPool == _SupportedThermalCameras_Pool_5) {

			// Calculate the pixel temperature from the raw pixel data
			PixelValue1 = (*(ThermalData + i) * 0.015625) - 273.15;
			PixelValue2 = (*(ThermalData + i + 1) * 0.015625) - 273.15;
			PixelValue3 = (*(ThermalData + i + 2) * 0.015625) - 273.15;
			PixelValue4 = (*(ThermalData + i + 3) * 0.015625) - 273.15;

			// Compensate for the environmental contribution to the temperature calculations
			PixelValue1 = PixelValue1 * IRCamera->ObjectEnvirTempCorrectionFactor + IRCamera->ObjectEnvirTempCorrectionOffset;
			PixelValue2 = PixelValue2 * IRCamera->ObjectEnvirTempCorrectionFactor + IRCamera->ObjectEnvirTempCorrectionOffset;
			PixelValue3 = PixelValue3 * IRCamera->ObjectEnvirTempCorrectionFactor + IRCamera->ObjectEnvirTempCorrectionOffset;
			PixelValue4 = PixelValue4 * IRCamera->ObjectEnvirTempCorrectionFactor + IRCamera->ObjectEnvirTempCorrectionOffset;

			// Compensate for the temperature correction
			PixelValue1 = PixelValue1 + IRCamera->TemperatureCorrectionSetting;
			PixelValue2 = PixelValue2 + IRCamera->TemperatureCorrectionSetting;
			PixelValue3 = PixelValue3 + IRCamera->TemperatureCorrectionSetting;
			PixelValue4 = PixelValue4 + IRCamera->TemperatureCorrectionSetting;

		}
		else if (IRCamera->ThermalCameraSupportPool == _SupportedThermalCameras_Pool_6) {

			// The raw pixel value is temperature in deci-Kelvin (Kelvin x10) - confirmed against real
			// hardware: a scene reading 23.1 C on the vendor's own app produced raw values of ~2965-3021,
			// matching (23.1 + 273.15) x 10 = 2962.5 almost exactly. This is a different encoding from pool
			// 2/4/5's Kelvin x64, and no environmental correction factor is applied (not verified for this
			// camera, and the direct conversion already matches the reference reading closely).
			PixelValue1 = (*(ThermalData + i) / 10.0) - 273.15;
			PixelValue2 = (*(ThermalData + i + 1) / 10.0) - 273.15;
			PixelValue3 = (*(ThermalData + i + 2) / 10.0) - 273.15;
			PixelValue4 = (*(ThermalData + i + 3) / 10.0) - 273.15;

			// Compensate for the temperature correction
			PixelValue1 = PixelValue1 + IRCamera->TemperatureCorrectionSetting;
			PixelValue2 = PixelValue2 + IRCamera->TemperatureCorrectionSetting;
			PixelValue3 = PixelValue3 + IRCamera->TemperatureCorrectionSetting;
			PixelValue4 = PixelValue4 + IRCamera->TemperatureCorrectionSetting;

		}

		// Compensate for the temperature unit
		PixelValue1 = (PixelValue1 * TempUnitScaleFactor) + TempUnitOffsetFactor;
		PixelValue2 = (PixelValue2 * TempUnitScaleFactor) + TempUnitOffsetFactor;
		PixelValue3 = (PixelValue3 * TempUnitScaleFactor) + TempUnitOffsetFactor;
		PixelValue4 = (PixelValue4 * TempUnitScaleFactor) + TempUnitOffsetFactor;

		// Limit the pixel values - done to avoid pixel overflow
		if (PixelValue1 >= MaxInPixelVal) { PixelValue1 = MaxInPixelVal; }
		if (PixelValue1 <= MinInPixelVal) { PixelValue1 = MinInPixelVal; }
		if (PixelValue2 >= MaxInPixelVal) { PixelValue2 = MaxInPixelVal; }
		if (PixelValue2 <= MinInPixelVal) { PixelValue2 = MinInPixelVal; }
		if (PixelValue3 >= MaxInPixelVal) { PixelValue3 = MaxInPixelVal; }
		if (PixelValue3 <= MinInPixelVal) { PixelValue3 = MinInPixelVal; }
		if (PixelValue4 >= MaxInPixelVal) { PixelValue4 = MaxInPixelVal; }
		if (PixelValue4 <= MinInPixelVal) { PixelValue4 = MinInPixelVal; }

		// Local variables - stored in CPU registers
		*(GainGrayscale + i) = (unsigned short)(LinearScaleFactor * PixelValue1 + OffsetScale);
		*(GainGrayscale + i + 1) = (unsigned short)(LinearScaleFactor * PixelValue2 + OffsetScale);
		*(GainGrayscale + i + 2) = (unsigned short)(LinearScaleFactor * PixelValue3 + OffsetScale);
		*(GainGrayscale + i + 3) = (unsigned short)(LinearScaleFactor * PixelValue4 + OffsetScale);

	}

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1239-1354: ReadROIAreaPixelInfoInsideFrameArea ----

ROIAreaPixelInfoFormat RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short* ThermalData, unsigned int FrameWidth, unsigned int AreaX0Pos, unsigned int AreaY0Pos, unsigned int AreaWidth, unsigned int AreaHeight, bool ReturnROIPixels, unsigned short* ROIAreaRawPixelValues, unsigned short SupportedCameraPool) {

	// This routine reads the pixel information values of the ROI area within a given frame data area.
	// It also reads the frame height and width coordinates of the max/min temperatures.
	// All other raw pixel values within the area are likewise read and returned to the pointer array.

	// Read the temporary array data and sort the kernel array
	double PixelTempValue = 0.0;
	double PixelAvgTempValue = 0.0;
	unsigned short PixelValue = 0;
	unsigned int AreaStartIndex = 0;
	unsigned int AreaStopIndex = 0;
	unsigned int RawPixlDataIndex = 0;
	unsigned int ROINumberOfPixels = 0;
	ROIAreaPixelInfoFormat ROIPixelData;

	// Initialize the start values for max/min
	ROIPixelData.MaxValue = -10000;
	ROIPixelData.MinValue = 10000;

	// Read the number of pixels in the ROI area
	ROIPixelData.ROIAreaNmbOfPixels = AreaWidth * AreaHeight;

	// Calculate the start and stop index values for the active area
	AreaStartIndex = (AreaY0Pos * FrameWidth) + AreaX0Pos;
	AreaStopIndex = AreaStartIndex + AreaWidth;

	// Reset the ROI average temperature value
	PixelAvgTempValue = 0.0;
	// Reset the ROI pixel count variable
	ROINumberOfPixels = 0;

	// Loop through all pixel rows of the area
	for (unsigned int i = 0; i < AreaHeight; i++) {

		// Find the maximum and minimum pixel value for each frame pixel row
		for (unsigned int j = AreaStartIndex, k = 0; j < AreaStopIndex; j++, k++) {

			// Increment the number of ROI pixels
			ROINumberOfPixels = ROINumberOfPixels + 1;

			// Read the frame pixel temperature data
			PixelValue = *(ThermalData + j);

			// Should the raw pixel values of the ROI area be returned to the pointer array
			if (ReturnROIPixels == true) {

				// Store the raw pixel values of the ROI in the array in output format. 
				*(ROIAreaRawPixelValues + RawPixlDataIndex) = PixelValue;

				// Increment the raw pixel data index
				RawPixlDataIndex = RawPixlDataIndex + 1;

			}

			// Which supported camera pool is selected (applies to both pool 1 and 3)
			if (SupportedCameraPool == _SupportedThermalCameras_Pool_1 || SupportedCameraPool == _SupportedThermalCameras_Pool_3) {

				// Read the pixel temperature from the look-up table
				PixelTempValue = IRCamera->TemperatureLookUpTabel[PixelValue & 0x3FFF];

			}
			// Applies to both pool 2 and 4
			else if (SupportedCameraPool == _SupportedThermalCameras_Pool_2 || SupportedCameraPool == _SupportedThermalCameras_Pool_4 || SupportedCameraPool == _SupportedThermalCameras_Pool_5) {

				// Calculate the pixel temperature from the raw pixel data
				PixelTempValue = (PixelValue * 0.015625) - 273.15;
				// Compensate for the environmental contribution to the temperature calculations
				PixelTempValue = PixelTempValue * IRCamera->ObjectEnvirTempCorrectionFactor + IRCamera->ObjectEnvirTempCorrectionOffset;
				// Compensate for the temperature correction 
				PixelTempValue = PixelTempValue + IRCamera->TemperatureCorrectionSetting;

			}

			// Accumulate the sum of the temperatures of all ROI pixel values
			PixelAvgTempValue = PixelAvgTempValue + PixelTempValue;

			// Check for the maximum pixel value
			if (PixelTempValue > ROIPixelData.MaxValue) {

				// Update the maximum pixel value
				ROIPixelData.MaxValue = PixelTempValue;

				// Store the frame W/H coordinates of the maximum temperature
				ROIPixelData.ROIMaxPixelWidth = (AreaX0Pos + k);
				ROIPixelData.ROIMaxPixelHeight = (AreaY0Pos + i);

			}

			// Check for the minimum pixel value
			if (PixelTempValue < ROIPixelData.MinValue) {

				// Update the minimum pixel value
				ROIPixelData.MinValue = PixelTempValue;

				// Store the frame W/H coordinates of the minimum temperature
				ROIPixelData.ROIMinPixelWidth = (AreaX0Pos + k);
				ROIPixelData.ROIMinPixelHeight = (AreaY0Pos + i);

			}

		}

		// Increment to the next active area data row
		AreaStartIndex = AreaStartIndex + FrameWidth;
		AreaStopIndex = AreaStopIndex + FrameWidth;

	}

	// Calculate the average temperature of the ROI area
	ROIPixelData.AvgValue = PixelAvgTempValue / (double)ROINumberOfPixels;

	// Return the maximum and minimum pixel format
	return ROIPixelData;

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1371-1492: ReadCalFrameMetaData ----

void RMH_IRThermalCamera_ReadCalFrameMetaData(unsigned short* ThermalData, ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool) {

	// This routine reads the frame metadata of the IR camera and calculates the internal IR sensor temperatures

	// Refuse metadata positions outside the frame buffers (the frame geometry can come from a file)
	if (IRCamera->FrameMetadataSize >= IRCamera->FrameHeight || IRCamera->MetaData1Index + 16 >= MaximumFrameDataArraySize || IRCamera->MetaData2Index + 16 >= MaximumFrameDataArraySize) {

		// Return: no metadata read
		return;

	}

	// Which supported camera pool is selected
	switch (SupportedCameraPool) {

		// Supported camera pool 1
		case _SupportedThermalCameras_Pool_1:

			// Read and calculate the IR camera detector temperature
			IRCamera->temp_fpa_Raw = (double)(*(ThermalData + (IRCamera->MetaData1Index + 2)));
			IRCamera->temp_fpa = 20.0 - ((double)(IRCamera->temp_fpa_Raw - IRCamera->fpa_off)) / IRCamera->fpa_div;

			// Read and calculate the IR camera shutter temperature
			IRCamera->temp_shutter_Raw = *(ThermalData + (IRCamera->MetaData2Index + 2));
			IRCamera->temp_shutter = (double)(IRCamera->temp_shutter_Raw) / 10.0 - 273.15;

			// Read and calculate the IR camera core temperature
			IRCamera->temp_core_Raw = *(ThermalData + (IRCamera->MetaData2Index + 3));
			IRCamera->temp_core = (double)(IRCamera->temp_core_Raw) / 10.0 - 273.15;

			// Read the raw temperature and coordinate data of the max, min and center points
			IRCamera->Tmax_X =         *(ThermalData + (IRCamera->MetaData1Index + 3));
			IRCamera->Tmax_Y =         *(ThermalData + (IRCamera->MetaData1Index + 4));
			IRCamera->Tmax_Tmp_Raw =   *(ThermalData + (IRCamera->MetaData1Index + 5));
			IRCamera->Tmin_X =         *(ThermalData + (IRCamera->MetaData1Index + 6));
			IRCamera->Tmin_Y =         *(ThermalData + (IRCamera->MetaData1Index + 7));
			IRCamera->Tmin_Tmp_Raw =   *(ThermalData + (IRCamera->MetaData1Index + 8));
			IRCamera->Center_Tmp_Raw = *(ThermalData + (IRCamera->MetaData1Index + 13));

		break;

		// Supported camera pool 2
		case _SupportedThermalCameras_Pool_2:

			// Read and calculate the IR camera detector temperature - not supported yet! (Must be 1!!)
			IRCamera->temp_fpa_Raw = 1;
			IRCamera->temp_fpa = 1;

			// Read and calculate the IR camera shutter temperature - not supported yet! (Must be 1!!)
			IRCamera->temp_shutter_Raw = 1;
			IRCamera->temp_shutter = 1;

			// Read and calculate the IR camera core temperature - not supported yet! (Must be 1!!)
			IRCamera->temp_core_Raw = 1;
			IRCamera->temp_core = 1;

			// Read the raw temperature and coordinate data of the max, min and center points
			IRCamera->Tmax_X =         *(ThermalData + (IRCamera->MetaData1Index + 0));
			IRCamera->Tmax_Y =         *(ThermalData + (IRCamera->MetaData1Index + 1));
			IRCamera->Tmax_Tmp_Raw =   *(ThermalData + (IRCamera->MetaData1Index + 2));
			IRCamera->Tmin_X =         *(ThermalData + (IRCamera->MetaData1Index + 3));
			IRCamera->Tmin_Y =         *(ThermalData + (IRCamera->MetaData1Index + 4));
			IRCamera->Tmin_Tmp_Raw =   *(ThermalData + (IRCamera->MetaData1Index + 5));
			IRCamera->Center_Tmp_Raw = *(ThermalData + (IRCamera->MetaData1Index + 6));

		break;

		// Supported camera pool 3
		case _SupportedThermalCameras_Pool_3:

			// Read and calculate the IR camera detector temperature
			IRCamera->temp_fpa_Raw = (double)(*(ThermalData + (IRCamera->MetaData1Index + 2)));
			IRCamera->temp_fpa = 20.0 - ((double)(IRCamera->temp_fpa_Raw - IRCamera->fpa_off)) / IRCamera->fpa_div;

			// Read and calculate the IR camera shutter temperature
			IRCamera->temp_shutter_Raw = *(ThermalData + (IRCamera->MetaData2Index + 2));
			IRCamera->temp_shutter = ((((double)(IRCamera->temp_shutter_Raw) * 0.625) + 2731.5) / 10.0) - 273.15;

			// Read and calculate the IR camera core temperature - V2 does not report the core temperature!
			IRCamera->temp_core_Raw = *(ThermalData + (IRCamera->MetaData2Index + 3));
			IRCamera->temp_core = ((((double)(IRCamera->temp_core_Raw) * 0.625) + 2731.5) / 10.0) - 273.15;

			// Read the raw temperature and coordinate data of the max, min and center points
			IRCamera->Tmax_X =         *(ThermalData + (IRCamera->MetaData3Index + 0));
			IRCamera->Tmax_Y =         *(ThermalData + (IRCamera->MetaData3Index + 1));
			IRCamera->Tmax_Tmp_Raw =   *(ThermalData + (IRCamera->MetaData3Index + 2));
			IRCamera->Tmin_X =         *(ThermalData + (IRCamera->MetaData3Index + 3));
			IRCamera->Tmin_Y =         *(ThermalData + (IRCamera->MetaData3Index + 4));
			IRCamera->Tmin_Tmp_Raw =   *(ThermalData + (IRCamera->MetaData3Index + 5));
			IRCamera->Center_Tmp_Raw = *(ThermalData + (IRCamera->MetaData3Index + 6));

		break;

		// Supported camera pools 4, 5 and 6
		case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5: case _SupportedThermalCameras_Pool_6:

			// Read and calculate the IR camera detector temperature - not supported yet! (Must be 1!!)
			IRCamera->temp_fpa_Raw = 1;
			IRCamera->temp_fpa = 1;

			// Read and calculate the IR camera shutter temperature - not supported yet! (Must be 1!!)
			IRCamera->temp_shutter_Raw = 1;
			IRCamera->temp_shutter = 1;

			// Read and calculate the IR camera core temperature - not supported yet! (Must be 1!!)
			IRCamera->temp_core_Raw = 1;
			IRCamera->temp_core = 1;

			// Read the raw temperature and coordinate data of the max, min and center points
			IRCamera->Tmax_X = *(ThermalData + (IRCamera->MetaData1Index + 0));
			IRCamera->Tmax_Y = *(ThermalData + (IRCamera->MetaData1Index + 1));
			IRCamera->Tmax_Tmp_Raw = *(ThermalData + (IRCamera->MetaData1Index + 2));
			IRCamera->Tmin_X = *(ThermalData + (IRCamera->MetaData1Index + 3));
			IRCamera->Tmin_Y = *(ThermalData + (IRCamera->MetaData1Index + 4));
			IRCamera->Tmin_Tmp_Raw = *(ThermalData + (IRCamera->MetaData1Index + 5));
			IRCamera->Center_Tmp_Raw = *(ThermalData + (IRCamera->MetaData1Index + 6));

		break;

	}

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1494-1559: ReadCalibrationParameters ----

void RMH_IRThermalCamera_ReadCalibrationParameters(unsigned short* ThermalData, ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool) {

	// This routine reads the internal calibration parameters of the IR camera
	// which are used to calculate the temperature look-up table

	// Read the temporary array data and sort the kernel array
	unsigned int MetaCal16BitSizeOffset = 2;

	// Which supported camera pool is selected
	switch (SupportedCameraPool) {

		// Supported camera pool 1
		case _SupportedThermalCameras_Pool_1:

			// Read the internal calibration parameters of the IR camera
			IRCamera->CalValue0 = *(ThermalData + (IRCamera->MetaData2Index + 1));
			IRCamera->CalValue1 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 3 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 4 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue2 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 5 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 6 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue3 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 7 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 8 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue4 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 9 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 10 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue5 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 11 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 12 + MetaCal16BitSizeOffset)));

		break;

		// Supported camera pool 2
		case _SupportedThermalCameras_Pool_2:

			// Read the internal calibration parameters of the IR camera
			IRCamera->CalValue0 = 0.0;
			IRCamera->CalValue1 = 0.0;
			IRCamera->CalValue2 = 0.0;
			IRCamera->CalValue3 = 0.0;
			IRCamera->CalValue4 = 0.0;
			IRCamera->CalValue5 = 0.0;

		break;

		// Supported camera pool 3
		case _SupportedThermalCameras_Pool_3:

			// Read the internal calibration parameters of the IR camera
			IRCamera->CalValue0 = *(ThermalData + (IRCamera->MetaData2Index + 1));
			IRCamera->CalValue1 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 3 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 4 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue2 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 5 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 6 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue3 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 7 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 8 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue4 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 9 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 10 + MetaCal16BitSizeOffset)));
			IRCamera->CalValue5 = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 11 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 12 + MetaCal16BitSizeOffset)));

		break;

		// Supported camera pools 4 and 5
		case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5:

			// Read the internal calibration parameters of the IR camera
			IRCamera->CalValue0 = 0.0;
			IRCamera->CalValue1 = 0.0;
			IRCamera->CalValue2 = 0.0;
			IRCamera->CalValue3 = 0.0;
			IRCamera->CalValue4 = 0.0;
			IRCamera->CalValue5 = 0.0;

		break;

	}

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1563-1644: ReadCameraConfigParameters ----

void RMH_IRThermalCamera_ReadCameraConfigParameters(unsigned short* ThermalData, ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool) {

	// This routine reads the internal configuration parameters of the camera

	// Read the temporary array data and sort the kernel array
	unsigned int MetaCal16BitSizeOffset = 2;

	// Which supported camera pool is selected
	switch (SupportedCameraPool) {

		// Supported camera pool 1
		case _SupportedThermalCameras_Pool_1:

			// Read the internal configuration parameters of the camera
			//IRCamera->TemperatureCorrectionSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 127 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 128 + MetaCal16BitSizeOffset)));
			IRCamera->ReflectedTemperatureSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 129 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 130 + MetaCal16BitSizeOffset)));
			IRCamera->AmbientTemperatureSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 131 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 132 + MetaCal16BitSizeOffset)));
			IRCamera->HumiditySetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 133 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 134 + MetaCal16BitSizeOffset)));
			IRCamera->EmissivitySetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 135 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 136 + MetaCal16BitSizeOffset)));
			IRCamera->DistanceSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 137 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 138 + MetaCal16BitSizeOffset)));

		break;

		// Supported camera pool 2
		case _SupportedThermalCameras_Pool_2:

			// Read the internal configuration parameters of the camera - from the associated GUI up/down controls
			IRCamera->TemperatureCorrectionSetting = _IRThermalCameraDefault_TemperatureCorrectionValue;
			IRCamera->AmbientTemperatureSetting = _IRThermalCameraDefault_AmbientTemperatureValue;
			IRCamera->ReflectedTemperatureSetting = _IRThermalCameraDefault_ReflectedTemperatureValue;
			IRCamera->HumiditySetting = _IRThermalCameraDefault_SurroundingHumidityValue;
			IRCamera->EmissivitySetting = _IRThermalCameraDefault_ObjectEmissivityValue;
			IRCamera->DistanceSetting = _IRThermalCameraDefault_ObjectDistanceValue;

		break;

		// Supported camera pool 3
		case _SupportedThermalCameras_Pool_3:

			// Read the internal configuration parameters of the camera
			//IRCamera->TemperatureCorrectionSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 127 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 128 + MetaCal16BitSizeOffset)));
			IRCamera->ReflectedTemperatureSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 129 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 130 + MetaCal16BitSizeOffset)));
			IRCamera->AmbientTemperatureSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 131 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 132 + MetaCal16BitSizeOffset)));
			IRCamera->HumiditySetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 133 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 134 + MetaCal16BitSizeOffset)));
			IRCamera->EmissivitySetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 135 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 136 + MetaCal16BitSizeOffset)));
			IRCamera->DistanceSetting = RMH_Conversion_uint16x2ToSinglePrecisionFloat(*(ThermalData + (IRCamera->MetaData2Index + 137 + MetaCal16BitSizeOffset)), *(ThermalData + (IRCamera->MetaData2Index + 138 + MetaCal16BitSizeOffset))) + 1.0;

		break;

		// Supported camera pools 4 and 5
		case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5:

			// Read the internal configuration parameters of the camera - from the associated GUI up/down controls
			IRCamera->TemperatureCorrectionSetting = _IRThermalCameraDefault_TemperatureCorrectionValue;
			IRCamera->AmbientTemperatureSetting = _IRThermalCameraDefault_AmbientTemperatureValue;
			IRCamera->ReflectedTemperatureSetting = _IRThermalCameraDefault_ReflectedTemperatureValue;
			IRCamera->HumiditySetting = _IRThermalCameraDefault_SurroundingHumidityValue;
			IRCamera->EmissivitySetting = _IRThermalCameraDefault_ObjectEmissivityValue;
			IRCamera->DistanceSetting = _IRThermalCameraDefault_ObjectDistanceValue;

		break;

		// Supported camera pool 6
		case _SupportedThermalCameras_Pool_6:

			// The camera has no emissivity/atmospheric correction settings at all - not in its raw frame
			// data, and not exposed anywhere in the vendor's own app either (confirmed: there is no such
			// setting in "TM THOR"). The raw pixel value is used as-is (see
			// RMH_IRThermalCamera_LinearAutomaticGainControlTemp()), so these are just fixed defaults for
			// the configuration panel to display - they play no part in the pool 6 temperature calculation.
			IRCamera->TemperatureCorrectionSetting = _IRThermalCameraDefault_TemperatureCorrectionValue;
			IRCamera->AmbientTemperatureSetting = _IRThermalCameraDefault_AmbientTemperatureValue;
			IRCamera->ReflectedTemperatureSetting = _IRThermalCameraDefault_ReflectedTemperatureValue;
			IRCamera->HumiditySetting = _IRThermalCameraDefault_SurroundingHumidityValue;
			IRCamera->EmissivitySetting = _IRThermalCameraDefault_ObjectEmissivityValue;
			IRCamera->DistanceSetting = _IRThermalCameraDefault_ObjectDistanceValue;

		break;

	}

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1750-1797: CalAtmosphericWaterVapor* ----

double RMH_IRThermalCamera_CalAtmosphericWaterVaporContribution(double Humidity, double AmbientTemp) {

	// This routine calculates the reflected contribution from atmospheric water vapor
	// The routine returns omega as a double

	// Locally defined constants
	double Omega = 0.0;

	// Coefficients for the amount of water vapor in the atmosphere
	double h1 = 1.5587;
	double h2 = 0.069390;
	double h3 = -0.000278160;
	double h4 = 0.68455e-6;

	// Calculate the reflected contribution from atmospheric water vapor
	Omega = Humidity * exp(pow(AmbientTemp, 3) * h4 + pow(AmbientTemp, 2) * h3 + AmbientTemp * h2 + h1);

	// Return the calculated omega
	return Omega;

}

double RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(double Omega, unsigned short DistanceMeters) {

	// This routine calculates the attenuation caused by atmospheric water vapor
	// The routine returns the atmospheric wavelength transmission "Tau" as a double

	// Read the temporary array data and sort the kernel array
	double Tau = 0.0;

	// Atmospheric attenuation constant
	double Katm = 1.9;

	// Atmospheric water vapor attenuation constants
	double a1 = 0.0066;
	double a2 = 0.0126;

	// Water vapor attenuation constants (at the Earth's surface)
	double b1 = -0.0023;
	double b2 = -0.0067;

	// Calculate the contribution from the atmospheric wavelength transmission
	Tau = Katm * exp(-sqrt((double)DistanceMeters) * (a1 + b1 * sqrt(Omega))) + (1 - Katm) * exp(-sqrt((double)DistanceMeters) * (a2 + b2 * sqrt(Omega)));

	// Return the calculated tau
	return Tau;

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1801-1931: GenerateThermoGrapicLookUpTable ----

// CHANGED 18-11-2025 !!!!!!!
void RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short SupportedCameraPool) {

	// This routine calculates and generates a temperature look-up table
	// which is used to convert pixel data to actual temperature

	// Read the temporary array data and sort the kernel array
	double n = 0.0;
	double Tau = 0.0;
	double wtot, ttot;
	double Omega = 0.0;
	double ObjectTemp = 0;
	double NumeratorPart = 0.0;
	double Sigma = 0.0000000567;
	double DenominatorPart = 0.0;
	double LookUpTableOffset = 0.0;
	double CalValue0Correction = 0.0;
	double SqrtComplexNegative = 0.0;
	double EmissivityTauSigma = 0.0;
	double EmissivitySigma = 0.0;
	double TSensorContribution = 0.0;
	double TReflectContribution = 0.0;
	double TAmbientContribution = 0.0;
	double TSensCoreContribution = 0.0;
	double CalValue_A, CalValue_B, CalValue_C, CalValue_D;
	
	// Which supported camera pool is selected
	switch (SupportedCameraPool) {

		// Supported camera pools 1 and 3
		case _SupportedThermalCameras_Pool_1: case _SupportedThermalCameras_Pool_3:

			// ------------------------------------------------- Thermographic Look-Up Table Calculations Pool 1 ------------------------------------------------- // 

			// Calculate the reflected contribution from atmospheric water vapor
			Omega = RMH_IRThermalCamera_CalAtmosphericWaterVaporContribution(IRCamera->HumiditySetting, IRCamera->AmbientTemperatureSetting);
			// The function calculates the attenuation factor from atmospheric water vapor
			Tau = RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(Omega, IRCamera->DistanceSetting);

			// Split the numerator and denominator of the object temperature equation
			NumeratorPart = (1.0 - IRCamera->EmissivitySetting) * Tau * pow((IRCamera->ReflectedTemperatureSetting + 273.15), 4) + (1.0 - Tau) * pow((IRCamera->AmbientTemperatureSetting + 273.15), 4);
			DenominatorPart = IRCamera->EmissivitySetting * Tau;

			// Calculate the compensated camera calibration values
			CalValue_A = IRCamera->CalValue2 / (IRCamera->CalValue1 + IRCamera->CalValue1);
			CalValue_B = IRCamera->CalValue2 * IRCamera->CalValue2 / (IRCamera->CalValue1 * IRCamera->CalValue1 * 4.0);
			CalValue_C = IRCamera->CalValue1 * pow(IRCamera->temp_shutter, 2) + IRCamera->temp_shutter * IRCamera->CalValue2;
			CalValue_D = IRCamera->CalValue3 * pow(IRCamera->temp_fpa, 2) + IRCamera->CalValue4 * IRCamera->temp_fpa + IRCamera->CalValue5;

			// If the temperature range of the IR camera is low range
			if (IRCamera->CurrentIRTempRangeFlag == 1) {

				// Calculate the correction to the calibration value
				CalValue0Correction = IRCamera->CalValue0Offset - IRCamera->temp_fpa * IRCamera->CalValue0Fpamul;

				// If the correction is lower than '0'
				if (CalValue0Correction < 0.0) {
					// Reset the correction value
					CalValue0Correction = 0.0;
				}

			}
			else {

				// Reset the correction value
				CalValue0Correction = 0.0;

			}

			// Calculate the offset value of the look-up table
			LookUpTableOffset = IRCamera->CalValue0 - CalValue0Correction;

			// Generate a look-up table with the length of the bit width of the IR sensor - 14-bit 
			for (unsigned int i = 0; i < 16384; i++) {

				// Calculate the square root parameter  
				SqrtComplexNegative = (((double)i - LookUpTableOffset) * CalValue_D + CalValue_C) / IRCamera->CalValue1 + CalValue_B;
					
				// Check whether the value is negative
				if (SqrtComplexNegative < 0) {
					// Convert the square root argument to a positive value
					n = sqrt(-SqrtComplexNegative);
				}
				else {
					// Calculate the square root of the positive value
					n = sqrt(SqrtComplexNegative);
				}
				
				// Formulate a 2nd-order polynomial for the object temperature calculation
				wtot = pow((n - CalValue_A + 273.15), 4);
				ttot = pow(((wtot - NumeratorPart) / DenominatorPart), 0.25) - 273.15;

				// Calculate the object temperature
				ObjectTemp = ttot + (IRCamera->DistanceSetting * 0.85 - 1.125) * (ttot - IRCamera->AmbientTemperatureSetting) / 100.0 + IRCamera->TemperatureCorrectionSetting;

				// Write the data to the temperature look-up table
				IRCamera->TemperatureLookUpTabel[i] = ObjectTemp;

			}

			// -------------------------------------------------------------------------------------------------------------------------------------------------- // 

			// Write GUI status message
			// [port] Status message "New Temperature Look-Up Tabel Has Been Generated." is written by the caller.
			
		break;

		// Supported camera pools 2, 4, 5 and 6
		case _SupportedThermalCameras_Pool_2: case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5: case _SupportedThermalCameras_Pool_6:

			// Calculate the reflected contribution from atmospheric water vapor
			Omega = RMH_IRThermalCamera_CalAtmosphericWaterVaporContribution(IRCamera->HumiditySetting, IRCamera->AmbientTemperatureSetting);
			// The function calculates the attenuation factor from atmospheric water vapor
			Tau = RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(Omega, IRCamera->DistanceSetting);

			// Calculate the environmental contribution to the temperature calculations - compensate for external temperatures
			TReflectContribution = (1.0 - IRCamera->EmissivitySetting) * Tau * Sigma * IRCamera->ReflectedTemperatureSetting;
			TAmbientContribution = (1.0 - Tau) * Sigma * IRCamera->AmbientTemperatureSetting;
			TSensCoreContribution = (1.0 - IRCamera->temp_shutter / IRCamera->temp_core) * Sigma * IRCamera->temp_shutter;
			EmissivityTauSigma = 1.0 / (IRCamera->EmissivitySetting * Tau * Sigma);
			EmissivitySigma = Sigma * IRCamera->EmissivitySetting;

			// Calculate the scaling factor and offset of the environmental contribution 
			IRCamera->ObjectEnvirTempCorrectionOffset = -(TReflectContribution * EmissivityTauSigma) - (TAmbientContribution * EmissivityTauSigma) - (TSensCoreContribution * EmissivityTauSigma);
			IRCamera->ObjectEnvirTempCorrectionFactor = EmissivityTauSigma * EmissivitySigma;

		break;

	}

}

// ---- src/RMH_ThermalCameraSupport_Library.cpp lines 1933-2051: ReadPixelTemperature / ReadFramePixelTemperature ----

double RMH_IRThermalCamera_ReadPixelTemperature(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short PixelValue, unsigned short SupportedCameraPool) {

	// This routine returns the pixel temperature from the generated temperature look-up table or from the pool-specific calculation

	// Read the temporary array data and sort the kernel array
	double PixelTemperature = 0.0;

	// Which supported camera pool is selected
	switch (SupportedCameraPool) {

		// Supported camera pools 1 and 3
		case _SupportedThermalCameras_Pool_1: case _SupportedThermalCameras_Pool_3:

			// Read the pixel temperature from the look-up table
			PixelTemperature = IRCamera->TemperatureLookUpTabel[PixelValue & 0x3FFF];

		break;

		// Supported camera pools 2, 4 and 5
		case _SupportedThermalCameras_Pool_2: case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5:

			// Calculate the pixel temperature from the raw pixel data
			PixelTemperature = ((double)PixelValue * 0.015625) - 273.15;
			// Compensate for the environmental contribution to the temperature calculations
			PixelTemperature = PixelTemperature * IRCamera->ObjectEnvirTempCorrectionFactor + IRCamera->ObjectEnvirTempCorrectionOffset;
			// Compensate for the temperature correction 
			PixelTemperature = PixelTemperature + IRCamera->TemperatureCorrectionSetting;

		break;

		// Supported camera pool 6
		case _SupportedThermalCameras_Pool_6:

			// The raw pixel value is temperature in deci-Kelvin (Kelvin x10) - see
			// RMH_IRThermalCamera_LinearAutomaticGainControlTemp() for how this was confirmed.
			PixelTemperature = ((double)PixelValue / 10.0) - 273.15;
			// Compensate for the temperature correction
			PixelTemperature = PixelTemperature + IRCamera->TemperatureCorrectionSetting;

		break;

	}

	// Return the pixel temperature
	return PixelTemperature;

}

double RMH_IRThermalCamera_ReadFramePixelTemperature(ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short* ThermalData, unsigned short PixelWidth, unsigned short PixelHeight, unsigned short SupportedCameraPool) {

	// This routine reads and returns the data value of a pixel from the thermal frame data array
	// The input pixel positions are in matrix form as the position in the matrix: Width x Height

	// Read the temporary array data and sort the kernel array
	double PixelTemperature = 0.0;
	unsigned int PixelData = 0;
	unsigned int ArrayIndex = 0;

	// Convert the matrix index to an array index
	ArrayIndex = (PixelHeight * IRCamera->FrameWidth) + PixelWidth;

	// Which supported camera pool is selected
	switch (SupportedCameraPool) {

		// Supported camera pools 1 and 3
		case _SupportedThermalCameras_Pool_1: case _SupportedThermalCameras_Pool_3:

			// Prevent array index overflow
			if (ArrayIndex > (IRCamera->FrameWidth * IRCamera->FrameHeight) - 1) { ArrayIndex = 0; }

			// Read the pixel data from the thermal frame data
			PixelData = *(ThermalData + ArrayIndex);

			// Read the pixel temperature
			PixelTemperature = IRCamera->TemperatureLookUpTabel[PixelData & 0x3FFF];

		break;

		// Supported camera pools 2, 4 and 5
		case _SupportedThermalCameras_Pool_2: case _SupportedThermalCameras_Pool_4: case _SupportedThermalCameras_Pool_5:

			// Prevent array index overflow
			if (ArrayIndex > (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) - 1) { ArrayIndex = 0; }

			// Read the pixel data from the thermal frame data
			PixelData = *(ThermalData + ArrayIndex);

			// Calculate the pixel temperature from the raw pixel data
			PixelTemperature = ((double)PixelData * 0.015625) - 273.15;
			// Compensate for the environmental contribution to the temperature calculations
			PixelTemperature = PixelTemperature * IRCamera->ObjectEnvirTempCorrectionFactor + IRCamera->ObjectEnvirTempCorrectionOffset;
			// Compensate for the temperature correction
			PixelTemperature = PixelTemperature + IRCamera->TemperatureCorrectionSetting;

		break;

		// Supported camera pool 6
		case _SupportedThermalCameras_Pool_6:

			// Prevent array index overflow
			if (ArrayIndex > (IRCamera->FrameWidth * (IRCamera->FrameHeight - IRCamera->FrameMetadataSize)) - 1) { ArrayIndex = 0; }

			// Read the pixel data from the thermal frame data
			PixelData = *(ThermalData + ArrayIndex);

			// The raw pixel value is temperature in deci-Kelvin (Kelvin x10) - see
			// RMH_IRThermalCamera_LinearAutomaticGainControlTemp() for how this was confirmed.
			PixelTemperature = ((double)PixelData / 10.0) - 273.15;
			// Compensate for the temperature correction
			PixelTemperature = PixelTemperature + IRCamera->TemperatureCorrectionSetting;

		break;

	}

	// Return the pixel temperature 
	return PixelTemperature;

}
