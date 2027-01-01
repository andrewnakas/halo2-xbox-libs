// Reports domain errors and handles NaN arguments for the math routines.
//
// In src/libcmt/math_dispatch.asm, __trandisp1 (0x327d64) and __trandisp2 (0x327dcb) classify the arguments.
// The entry points in math_entries.c do this directly. Ordinary C returns also replace these x87 stack operations.
//   math_drop_under_invalid (0x327e57) and __rtnospopde (0x327e61) report a domain error.
//   math_zero_of_two (0x327e68) and math_one_of_two (0x327e6f) return constants. __rtchsifneg (0x327f27) adjusts the sign.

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

// Returns the result chosen by math_error, or the supplied value if reports are disabled.
double math_report(int operation, int error, double x, double y, double result)
{
	return g_skip_math_errors ? result : math_error(operation, error, x, y, result);
}

// Passes a quiet NaN to math_report. Adding 1 quiets a signaling NaN, which counts as a domain error.
// Stands for __tosnan1 (0x327e76).
double math_no_number(int operation, double x)
{
	return math_report(operation, is_quiet(x) ? _error_kind_not_a_number : _error_kind_domain, x, 0.0, x + 1.0);
}

// Adds two arguments to propagate a NaN. Report a domain error if either NaN signals.
// Stands for math_first_not_a_number (0x327ea1) and __nan2 (0x327ecb).
double math_no_number_of_two(int operation, double x, double y)
{
	int signals = (isnan(x) && !is_quiet(x)) || (isnan(y) && !is_quiet(y));

	return math_report(operation, signals ? _error_kind_domain : _error_kind_not_a_number, x, y, x + y);
}

// Reports a domain error with NaN as the default result.
// Stands for math_invalid_of_two (0x327f0a).
double math_domain_error(int operation, double x, double y)
{
	return math_report(operation, _error_kind_domain, x, y, (double)NAN);
}
