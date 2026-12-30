// What the mathematical functions do for arguments that are not a number (NaN) and for those where they have no value.
//
// The C version of src/libcmt/math_dispatch.asm. The two dispatchers there, __trandisp1 (0x327d64) and __trandisp2 (0x327dcb), are the questions at
// the beginning of each function in math_entries.c. Five small functions only leave one result on the coprocessor's stack, which in C is a return
// value: math_drop_under_invalid (0x327e57) and __rtnospopde (0x327e61), which also note a domain error, math_zero_of_two (0x327e68), math_one_of_two
// (0x327e6f), and __rtchsifneg (0x327f27), a change of the sign.
#include <math.h>
#include <string.h>
#include "math_parts.h"

// Tells whether a NaN is a quiet one, which goes through calculations without an exception: the highest bit of its fraction is set.
int is_quiet(double x)
{
	uint64_t bits;

	memcpy(&bits, &x, sizeof bits);
	return (int)(bits >> 51 & 1);
}

// Reports an error, unless the program wants no reports, and returns the result that the function shall give.
double math_report(int operation, int error, double x, double y, double result)
{
	return g_skip_math_errors ? result : math_error(operation, error, x, y, result);
}

// The result for an argument that is a NaN: the NaN itself. A quiet one is reported as _error_kind_not_a_number, a signaling one becomes quiet by
// the addition and is a domain error.
// Stands for __tosnan1 (0x327e76).
double math_no_number(int operation, double x)
{
	return math_report(operation, is_quiet(x) ? _error_kind_not_a_number : _error_kind_domain, x, 0.0, x + 1.0);
}

// The same for two arguments of which one or both are a NaN: their sum is a quiet NaN. It is a domain error if one of the NaNs is signaling.
// Stands for math_first_not_a_number (0x327ea1) and __nan2 (0x327ecb).
double math_no_number_of_two(int operation, double x, double y)
{
	int signals = (isnan(x) && !is_quiet(x)) || (isnan(y) && !is_quiet(y));

	return math_report(operation, signals ? _error_kind_domain : _error_kind_not_a_number, x, y, x + y);
}

// The result where a function has no value: a NaN, and a domain error.
// Stands for math_invalid_of_two (0x327f0a).
double math_domain_error(int operation, double x, double y)
{
	return math_report(operation, _error_kind_domain, x, y, (double)NAN);
}
