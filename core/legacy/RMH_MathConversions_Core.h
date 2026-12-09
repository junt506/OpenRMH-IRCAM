/*
 *  RMH_MathConversions_Core.h
 *
 *  Author: Rune Mark Hansen
 *  Date: November 2022
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20: Copyright (c) 2026 qewave and contributors.
// The portable conversion routines of src/RMH_MathConversions_Library.h (no System::String, no OpenCV).

#pragma once

#ifndef RMH_MathConversions_Core_H
#define RMH_MathConversions_Core_H

float RMH_Conversion_uint16x2ToSinglePrecisionFloat(unsigned short HighValue, unsigned short LowValue);
void RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(float Value, unsigned char* OutputValues);
float RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(unsigned char Input1, unsigned char Input2, unsigned char Input3, unsigned char Input4);
unsigned int RMH_Math_Round(double InputValue);
double RMH_Math_absDouble(double InputValue);

#endif /* RMH_MathConversions_Core_H */
