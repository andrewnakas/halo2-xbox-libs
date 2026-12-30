// acos, the remainder of a division, and the conversion of a number to a whole one.
//
// The C version of src/libcmt/math_x87.cpp.
#include <math.h>
#include "math_parts.h"

// Returns the angle whose cosine is x, in radians, from 0 to pi. On a circle with the radius 1 it belongs to the point at the height
// sqrt(1 - x*x), which lies x to the right. The root is taken of (1 + x) * (1 - x), which keeps more digits near to 1. An x below -1 or above 1
// is a domain error.
// Stands for acos (0x322bec) and _CIacos (0x322bd8).
double crt_acos(double x)
{
	if (isnan(x))
	{
		return math_no_number(_operation_acos, x);
	}
	if (fabs(x) > 1.0)
	{
		return math_domain_error(_operation_acos, x, 0.0);
	}
	return (double)atan2l(sqrt((1.0 + x) * (1.0 - x)), x);
}

// Returns the remainder of x / y for two finite numbers other than 0, with the sign of x. It is exact: y times each power of two that fits is taken
// off, the highest one first.
// Stands for fmod_finite (0x373b74), where an instruction of the coprocessor does up to 63 of these steps at once.
double math_fmod(double x, double y)
{
	double rest = fabs(x), divisor = fabs(y);
	int exponent_x, exponent_y, shift;

	frexp(rest, &exponent_x);
	frexp(divisor, &exponent_y);
	for (shift = exponent_x - exponent_y; shift >= 0; shift--)
	{
		double step = ldexp(divisor, shift);

		if (step <= rest)
		{
			rest -= step;
		}
	}
	return x < 0.0 ? -rest : rest;
}

// Returns a number as a whole one of 64 bits, rounded toward zero: what (int64_t)x means. The result for one that does not fit is -2^63. As in the
// original that is also the result for -2^63 + 0.5 and 2^63 - 0.5, which lie just inside of the range: the original rounds to the nearest number
// first, here to -2^63 and to 2^63, which does not fit, and then corrects the result, but not this one. No double lies there, only numbers of 80 bits.
// Stands for _ftol2 (0x322b0c).
int64_t crt_ftol2(long double x)
{
	long double nearest = rintl(x);

	if (!(nearest > -9223372036854775808.0L && nearest < 9223372036854775808.0L))
	{
		return INT64_MIN;
	}
	return (int64_t)x;
}
