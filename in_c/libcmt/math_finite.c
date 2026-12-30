// sinh, cosh, tanh and exp of ordinary numbers, and the logarithms, which nothing here uses.
//
// The C version of src/libcmt/math_finite.asm. All four are made of 2 to a power: e^x is 2^(x * log2(e)). See math_entries.c for the functions
// themselves, which also take 0, infinite numbers and NaNs.
//
// Parts of the original that are no functions here:
//   __ctrandisp1 (0x3735dd), __ctrandisp2 (0x373447), __cintrindisp1 (0x37340a), __cintrindisp2 (0x3733cc) and __fload (0x373610) take the
//   arguments from the stack or from registers; the C functions have parameters
//   math_finish (0x37348f) ends each function; its test of the result is math_test_range in math_exits.c
//   cosh_too_large (0x373365), tanh_is_one (0x37336a), exponent_too_large (0x37374c), math_overflow_of_two (0x37377b) and exp_of_infinity
//   (0x37378d) are single results and errors, which stand in the functions that give them
//   pow_finite (0x37364c), pow_of_zero (0x3736b4), pow_of_infinity (0x373811) and math_integer_kind (0x3737dd) are a pow for the dispatcher. The
//   program does not reach it; crt_pow in math_pow.c does the same, but gives 0 to a negative odd power the sign of the 0
#include <math.h>
#include "math_parts.h"

#define k_log2_e 1.44269504088896340735992468100189214L
#define k_log10_2 0.301029995663981195213738894724493027L
#define k_tanh_limit 19.06154747                 // from here on tanh is 1, as far as a double can tell

// e to the power of x. If x is small the result is so near to 1 that most of its digits would be lost beside the 1. So then `value` is without it,
// e^x - 1, and `without_1` says so.
typedef struct s_power_of_e
{
	long double value;
	int without_1;
} s_power_of_e;

// Gives e to the power of x. x * log2(e) is split into the nearest whole number n and the rest f, as in two_to_the; the 1 is left out if n is 0.
// Stands for power_of_e (0x373378) with __ffexpm1 (0x37379a).
static s_power_of_e power_of_e(double x)
{
	long double exponent = x * k_log2_e, whole = rintl(exponent);
	s_power_of_e result;

	result.value = expm1l((exponent - whole) * k_ln_2);
	result.without_1 = whole == 0.0L;
	if (!result.without_1)
	{
		result.value = ldexpl(result.value + 1.0L, (int)whole);
	}
	return result;
}

// Gives e^-x for the e^x in `power`. If that is without its 1, z = e^x - 1, so is the result: 1 / (1 + z) - 1 = -z / (1 + z).
// Stands for inverse (0x3733bb).
static long double inverse(s_power_of_e power)
{
	return power.without_1 ? -power.value / (1.0L + power.value) : 1.0L / power.value;
}

// Gives e^x + e^-x.
// Stands for add_inverse (0x3733a9).
static long double sum_with_inverse(s_power_of_e power)
{
	long double sum = power.value + inverse(power);

	return power.without_1 ? sum + 2.0L : sum;
}

// Gives a result as a double, and reports one that is too large for that; a small one is not looked at.
static double math_test_large(int operation, double x, long double result)
{
	return fabsl(result) < 1.0L ? (double)result : math_test_range(operation, x, 0.0, result);
}

// Returns the hyperbolic sine, (e^x - e^-x) / 2. For large numbers it is infinite, with the sign of x, and an overflow.
// Stands for __fFSINH (0x3732d0), which has the other two hyperbolic functions, below, inside of it.
double math_sinh(double x)
{
	s_power_of_e power;

	if (fabsl(x * k_log2_e) >= k_most_exponent)
	{
		return math_report(_operation_sinh, _error_kind_overflow, x, 0.0, x < 0.0 ? -(double)INFINITY : (double)INFINITY);
	}
	power = power_of_e(x);
	return math_test_large(_operation_sinh, x, (power.value - inverse(power)) / 2.0L);
}

// Returns the hyperbolic cosine, (e^x + e^-x) / 2. For large numbers it is infinite, and an overflow.
double math_cosh(double x)
{
	if (fabsl(x * k_log2_e) >= k_most_exponent)
	{
		return math_report(_operation_cosh, _error_kind_overflow, x, 0.0, (double)INFINITY);
	}
	return math_test_large(_operation_cosh, x, sum_with_inverse(power_of_e(x)) / 2.0L);
}

// Returns the hyperbolic tangent, (e^x - e^-x) / (e^x + e^-x). For large numbers it is 1 with the sign of x, which is reported as inexact.
double math_tanh(double x)
{
	s_power_of_e power;

	if (fabsl(x) >= k_tanh_limit)
	{
		return math_report(_operation_tanh, _error_kind_inexact, x, 0.0, x < 0.0 ? -1.0 : 1.0);
	}
	power = power_of_e(x);
	return (double)((power.value - inverse(power)) / sum_with_inverse(power));
}

// Returns e to the power of x. A result that is too large or too small is reported.
double math_exp(double x)
{
	s_power_of_e power;

	if (fabsl(x * k_log2_e) >= k_most_exponent)
	{
		return x < 0.0 ? math_report(_operation_exp, _error_kind_underflow, x, 0.0, 0.0)
			: math_report(_operation_exp, _error_kind_overflow, x, 0.0, (double)INFINITY);
	}
	power = power_of_e(x);
	return math_test_range(_operation_exp, x, 0.0, power.without_1 ? power.value + 1.0L : power.value);
}

// The logarithm of a number to a base, from its logarithm to the base 2. *error becomes a division by zero for 0, whose logarithm is minus infinity,
// and a domain error for a number below 0.
static double logarithm(double x, long double log_of_2, int *error)
{
	*error = _error_kind_none;
	if (x == 0.0)
	{
		*error = _error_kind_division;
		return -(double)INFINITY;
	}
	if (x < 0.0)
	{
		*error = _error_kind_domain;
		return (double)NAN;
	}
	return (double)(log_of_2 * log2l(x));
}

// Returns the natural logarithm. Nothing in this program uses it.
// Stands for __fFLN (0x3736c6), log_of_zero (0x3736e0) and log_of_infinity (0x3736f0).
double math_log(double x, int *error)
{
	return logarithm(x, k_ln_2, error);
}

// Returns the logarithm to base 10. Nothing in this program uses it. The original has it inside of log_of_infinity (0x3736f0).
double math_log10(double x, int *error)
{
	return logarithm(x, k_log10_2, error);
}
