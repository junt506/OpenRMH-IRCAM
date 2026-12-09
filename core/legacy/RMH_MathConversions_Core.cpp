/*
 *  RMH_MathConversions_Core.cpp
 *
 *  Author: Rune Mark Hansen
 *  Date: November 2022
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20: Copyright (c) 2026 qewave and contributors.
// From src/RMH_MathConversions_Library.cpp (upstream 1557ef9). [port] The pointer type-puns
// (reinterpret_cast<float*>(&int)) are replaced by std::memcpy: same bits, but defined behaviour.

#include "RMH_MathConversions_Core.h"

#include <cstring>

void RMH_Conversion_SinglePrecisionFloatTo4xUnsignedChar(float Value, unsigned char* OutputValues) {

	// This routine converts a given float value to 4 x unsigned char values

	// Typecast ponter som unsigned int
	unsigned int IntValue = 0;
	std::memcpy(&IntValue, &Value, sizeof(IntValue));  // [port]

	// Write the typecast values to the pointer array
	OutputValues[0] = (IntValue >> 24) & 0xFF;
	OutputValues[1] = (IntValue >> 16) & 0xFF;
	OutputValues[2] = (IntValue >> 8) & 0xFF;
	OutputValues[3] = IntValue & 0xFF;

}

float RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(unsigned char Input1, unsigned char Input2, unsigned char Input3, unsigned char Input4) {

	// This routine converts 4 x unsigned char values to a single-precision float

	// Reset the baseline integer value
	unsigned int IntValue = 0;

	// Format the combined 32-bit integer
	IntValue |= (static_cast<unsigned int>(Input1) << 24);
	IntValue |= (static_cast<unsigned int>(Input2) << 16);
	IntValue |= (static_cast<unsigned int>(Input3) << 8);
	IntValue |= static_cast<unsigned int>(Input4);

	// Typecast the integer value to float
	float floatValue = 0.0f;
	std::memcpy(&floatValue, &IntValue, sizeof(floatValue));  // [port]

	// Return the float value
	return floatValue;
}

float RMH_Conversion_uint16x2ToSinglePrecisionFloat(unsigned short HighValue, unsigned short LowValue) {

	// This routine converts two 16-bit unsigned integers to a single-precision float
	// The converted single-precision number is returned as a float

	// Combine the two 16-bit integers into 32-bit
	unsigned int Combined32Bit = ((unsigned int)HighValue << 16) | LowValue;

	// Return the 2x16-bit integer as a type-converted single-precision float
	float Result = 0.0f;
	std::memcpy(&Result, &Combined32Bit, sizeof(Result));  // [port]
	return Result;

}

// ---- src/RMH_MathConversions_Library.cpp lines 347-371 (verbatim) ----

unsigned int RMH_Math_Round(double InputValue) {

	// This routine returns the nearest integer of the input value 

	// Check the input value
	if (InputValue < 0.0) {
		// Round down to the nearest integer
		return (unsigned int)(InputValue - 0.5);
	}
	else {
		// Round up to the nearest integer
		return (unsigned int)(InputValue + 0.5);
	}

}

double RMH_Math_absDouble(double InputValue) {

	// This routine calculates and returns the absolute value of a given input

	// If the given input value is lower than 0
	if (InputValue < 0.0) return -InputValue;
	else return InputValue;

}
