// Chat codec: vectors, and quick logarithms, powers and roots.
// @flags /O2 /QIf
#include "chat_codec.h"

// a float as exp2_fast puts it together: 2 to the power of (exponent - bias), times 1 and the fraction
#define k_float_bias 127
#define k_float_fraction_bits 23
#define k_float_exponent 0x7f800000
#define k_float_fraction 0x7fffff

// For spectrum_compress, one for each range of values. The scales take a range to 0.1 .. 1; the last one is not used. A polynomial has the
// factor of the fifth power first; each is 10^(-1/8), about 3/4, of the one before.
extern const float g_compress_scales[7];
extern const float g_compress_polynomials[6][6];

// Returns the sum of the products of two vectors.
// @retail 0x3487f0
float vector_dot_product(const float *a, const float *b, int count)
{
	float sum;

	ippsDotProd_32f(a, b, count, &sum);
	return sum;
}

// Multiplies a vector by a factor.
// @retail 0x349bd0
void vector_scale(const float *in, int count, float factor, float *out)
{
	for (; count > 0; count--)
		*out++ = factor * *in++;
}

// Returns nearly the eighth root of a value between 0 and 1, by a polynomial for each of six ranges. Below 0.000001 the value
// counts as that.
// @retail 0x356810
float spectrum_compress(float value)
{
	union { float number; int bits; } x;
	const float *p;
	float result, scaled;
	int range;                  // 0 above 0.1, then a power of ten less each; compared as integers, which is quicker

	x.number = value;
	if (x.bits <= 0x358637bd)                 // 1e-6
		x.bits = 0x358637bd;
	if (x.bits > 0x3a83126f)                  // 1e-3
	{
		if (x.bits > 0x3c23d70a)              // 1e-2
			range = x.bits <= 0x3dcccccd;     // 1e-1
		else
			range = 2;
	}
	else if (x.bits <= 0x38d1b717)             // 1e-4
	{
		if (x.bits <= 0x3727c5ac)             // 1e-5
			range = 5;
		else
			range = 4;
	}
	else
		range = 3;
	p = g_compress_polynomials[range];
	scaled = x.number * g_compress_scales[range];
	result = *p++ * scaled;
	result = (result + *p++) * scaled;
	result = (result + *p++) * scaled;
	result = (result + *p++) * scaled;
	result = (result + *p++) * scaled;
	result = result + *p;
	return result;
}

// Finds the top of the parabola through three neighboring values. Returns its place, counted from the middle one; `height`
// gets how high it is.
// @retail 0x3579d0
float parabola_find_peak(float before, float middle, float after, float *height)
{
	float curve = (before + after) * 0.5f - middle;
	float slope = (after - before) * 0.5f;
	float at;

	if (curve != 0.0f)
		at = -(slope / (curve + curve));
	else
		at = 0.0f;
	*height = (at * curve + slope) * at + middle;
	return at;
}

// Returns roughly the binary logarithm: it is right at the powers of two, and a straight line between them.
// @retail 0x357a50
float log2_fast(float value)
{
	__asm
	{
		fld value
		fxtract
		faddp st(1), st
		fld1
		fsubp st(1), st
	}
}

// Returns about 2 to the power of `value`: for 0 and more the reverse of log2_fast, with the same straight lines. As in the original the
// result is 1.4 to 4 times too large for a negative number that is not whole: -0.25 gives 1.5, and -0.75 gives 1. The number is cut off
// toward 0 for the exponent, and of 1 plus the rest only the fraction bits are used, which is right only if the rest is not negative.
// @retail 0x357a60
float exp2_fast(float value)
{
	int bits;

	__asm
	{
		push eax
		movss xmm0, value
		cvttss2si eax, xmm0
		mov bits, eax
		add eax, k_float_bias
		shl eax, k_float_fraction_bits
		and eax, k_float_exponent
		fld value
		fild bits
		fsubp st(1), st
		fld1
		faddp st(1), st
		fstp bits
		mov ebx, bits
		and ebx, k_float_fraction
		or eax, ebx
		mov bits, eax
		fld bits
		pop eax
	}
}

// Estimates the fourth root of `value` plus 0.0000001 for inputs between 0 and 1. The estimate is within 4 percent of the root of that sum. The
// addition gives a small positive result for 0.
// @retail 0x367150
float root4_fast(float value)
{
	float factor = 1.0f;

	value += 1e-07f;
	while (value < 0.1f)
	{
		value *= 10.0f;
		factor *= 0.562341332f;      // the fourth root of 0.1
	}
	return ((1.000097156f - value * 0.480156243f) * value + 0.464491546f) * factor;
}
