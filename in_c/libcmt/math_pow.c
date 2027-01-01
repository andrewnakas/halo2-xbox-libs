// x to the power of y.
//
// The C version of src/libcmt/math_pow.asm.
#include <math.h>
#include "math_parts.h"

// Classifies a finite exponent. An integer is even exactly when halving it leaves another integer.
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

// Raises signed zero to a finite power. A zero exponent gives 1. A negative exponent reports division by zero
// and defaults to infinity. Odd integer exponents preserve the sign of the base.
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

// Computes y * log2(x) for positive x. Split off the binary exponent to approximate the single rounding of the x87 instruction.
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

// Raises x to the power y. For finite inputs, a negative base requires an integer exponent. Odd exponents keep the minus sign.
// See power_with_infinity for infinite inputs. As in the original, any quiet NaN gives a domain error.
// If the only NaNs are signaling, report _error_kind_not_a_number. Other functions here reverse these error codes for a single NaN.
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
