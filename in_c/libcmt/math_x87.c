// acos, the remainder of a division, and the conversion of a number to a whole one.
//
// The C version of src/libcmt/math_x87.cpp.
#include <math.h>
#include "math_parts.h"

// Returns the inverse cosine of x in radians, from 0 to pi. Values outside [-1, 1] give a domain error.
// On the unit circle, x is the horizontal coordinate. Compute the height as sqrt((1 + x) * (1 - x)) for accuracy near either end.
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

// Truncates to a signed 64-bit integer. As in the original, first round in the current mode. Return INT64_MIN if that gives
// -2^63 or less, +2^63 or more, or NaN. With ties to even this catches -2^63 + 0.5 and 2^63 - 0.5 before the truncation step.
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
