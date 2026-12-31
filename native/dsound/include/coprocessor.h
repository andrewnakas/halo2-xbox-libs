// How the processor of the console makes whole numbers of floating point numbers, for native/dsound/instead.
#pragma once
#include <math.h>

typedef __typeof__(0.0L) coprocessor_number;      // a long double: port.h gives `long` another meaning where it has 64 bits

// Rounds to the nearest whole number, and to the even one of two that are equally near: fistp, and frndint.
static inline long round_to_long(coprocessor_number value) { return (long)rintl(value); }

// Cuts the fraction off. A number that is too large for the result, or none, gives 0x80000000: cvttss2si.
static inline long cut_to_long(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (long)value : (long)0x80000000;
}
