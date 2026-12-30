// x to the power of y.
//
// The C version of src/libcmt/math_pow.asm.
#include <math.h>
#include "math_parts.h"

// Tells whether a number is a whole one, and whether it is odd or even.
// Stands for pow_integer_kind (0x372f31).
int integer_kind_of(double x)
{
	if (rint(x) != x)
	{
		return _integer_kind_none;
	}
	return rint(x * 0.5) == x * 0.5 ? _integer_kind_even : _integer_kind_odd;
}

// Returns x to the power of y if one of them is infinite; 1 and -1 to an infinite power are a domain error. The original has _powhlp for that
// (src/libcmt/math.cpp), which is no assembly.
static double power_with_infinity(double x, double y)
{
	double magnitude = fabs(x);

	if (isinf(y))
	{
		if (magnitude == 1.0)
		{
			return math_domain_error(_operation_pow, x, y);
		}
		return (magnitude > 1.0) == (y > 0.0) ? (double)INFINITY : 0.0;
	}
	if (y == 0.0)
	{
		return 1.0;
	}
	magnitude = y > 0.0 ? (double)INFINITY : 0.0;
	return x < 0.0 && integer_kind_of(y) == _integer_kind_odd ? -magnitude : magnitude;
}

// Returns 0 to the power of y, or -0 to it. 0 to the power of 0 is 1; to a negative power it is infinite, which is an error like a division by
// zero. An odd whole power keeps the sign of the 0.
static double power_of_zero(double x, double y)
{
	int is_negative = signbit(x) && integer_kind_of(y) == _integer_kind_odd;

	if (y == 0.0)
	{
		return 1.0;
	}
	if (y < 0.0)
	{
		return math_report(_operation_pow, _error_kind_division, x, y, is_negative ? -(double)INFINITY : (double)INFINITY);
	}
	return is_negative ? -0.0 : 0.0;
}

// Returns y * log2(x) for an x above 0. The original has an instruction of the coprocessor for that, which rounds once. To come near to it the
// exponent of x is taken off first: y times that is exact, and only the logarithm of what is left is rounded.
static long double times_logarithm(double x, double y)
{
	int exponent;
	double fraction = frexp(x, &exponent);       // from 1/2 to 1

	// Twice a number below the root of 1/2 is below the root of 2, so the logarithm always lies between -1/2 and 1/2.
	if (fraction < 0.70710678118654752)
	{
		fraction *= 2.0;
		exponent--;
	}
	return (long double)y * exponent + y * log2l(fraction);
}

// Returns x to the power of y: 2^(y * log2(x)). For x below 0, y has to be a whole number, else it is a domain error; the result is that of -x,
// negative if y is odd. If x or y is infinite, power_with_infinity says what comes out; there any power of a number below 0 will do. As in the
// original a quiet NaN is reported as a domain error and a signaling one as _error_kind_not_a_number; all other functions here do it the other way
// round. If both are NaNs, one quiet one is enough for the domain error.
// Stands for pow (0x372d44), __CIpow (0x372d48) and __pow_default (0x372d63). The last place differs by one in about 1 of 200 results.
double crt_pow(double x, double y)
{
	int is_negative = 0;
	long double result;

	if (isnan(x) || isnan(y))
	{
		int quiet = (isnan(y) && is_quiet(y)) || (isnan(x) && is_quiet(x));

		return math_report(_operation_pow, quiet ? _error_kind_domain : _error_kind_not_a_number, x, y, x + y);
	}
	if (isinf(x) || isinf(y))
	{
		return power_with_infinity(x, y);
	}
	if (x == 0.0)
	{
		return power_of_zero(x, y);
	}
	if (x < 0.0)
	{
		int kind = integer_kind_of(y);

		if (kind == _integer_kind_none)
		{
			return math_domain_error(_operation_pow, x, y);
		}
		is_negative = kind == _integer_kind_odd;
	}
	result = two_to_the(times_logarithm(fabs(x), y));
	return math_test_range(_operation_pow, x, y, is_negative ? -result : result);
}
