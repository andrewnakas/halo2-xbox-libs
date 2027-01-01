// 2 to any power, and the test for a result that a double cannot hold.
//
// The C version of src/libcmt/math_exits.asm. The rest of that file has no counterpart in C: __fload_withFB (0x327fc9) loads an argument and
// __checkTOS_withFB (0x32800c) asks whether one is infinite or a NaN, __load_CW (0x327f99) and __fast_exit (0x328022) set the coprocessor's control
// word and restore it, and __startTwoArgErrorHandling (0x327f30) hands an error to _87except, here math_error. __math_exit (0x32802f) looks for an
// inexact result, unless the control word is the usual one, and, by a mistake of the original, reports it only if the program does not want to know;
// standard C knows nothing of that word. __convertTOStoQNaN (0x327fb0) is math_no_number.
#include <float.h>
#include <math.h>
#include "math_parts.h"

#define k_exponent_of_reports 1536       // how far the exponent is moved in a report

// Computes 2^exponent as 2^whole times 2^rest. Rounding to the nearest integer keeps rest within half a unit of zero.
// The x87 instruction gives 2^rest - 1. Use expm1l for that step, then round the sum with 1 to double precision.
// Stands for __twoToTOS (0x327f84), a part of pow.
long double two_to_the(long double exponent)
{
	long double whole;
	double rest, power;

	if (fabsl(exponent) > k_most_exponent)
	{
		return exponent < 0.0L ? 0.0L : (long double)INFINITY;
	}
	whole = rintl(exponent);
	rest = (double)(exponent - whole);
	power = (double)(expm1l(rest * k_ln_2) + 1.0L);
	return ldexpl(power, (int)whole);
}

// Rounds the result to double. When reporting overflow, lower the exponent by 1536. For underflow, raise it by 1536.
// This lets math_error see the significant bits even when the original exponent is out of range.
// Stands for __check_overflow_exit (0x328059), and for the same test in _math_finish (0x37348f).
double math_test_range(int operation, double x, double y, long double result)
{
	double rounded = (double)result, moved;

	if (g_skip_math_errors)
	{
		return rounded;
	}
	if (fabs(rounded) > DBL_MAX)
	{
		moved = (double)ldexpl(result, -k_exponent_of_reports);
		return math_report(operation, _error_kind_overflow, x, y, moved);
	}
	if (fabs(rounded) < DBL_MIN)
	{
		moved = (double)ldexpl(result, k_exponent_of_reports);
		if (fabs(moved) < DBL_MIN)        // too small even so
		{
			moved *= 0.0;
		}
		return math_report(operation, _error_kind_underflow, x, y, moved);
	}
	return rounded;
}
