// Shared types for the math routines. See math_entries.c for the public entry points and include/crt_math.h for the error codes.
// The 80-bit x87 register format has a 64-bit significand. These routines use long double. Results can differ in the last bit
// when long double has a different precision, such as 113 bits on some 64-bit ARM targets.
//
// The assembly dispatchers classify inputs as ordinary numbers, zeros, infinities or NaNs, then select a routine from a table.
// Here the entry points handle special inputs directly. See math_finite.c for ordinary inputs and math_exits.c for range checks.
#ifndef IN_C_LIBCMT_MATH_PARTS_H
#define IN_C_LIBCMT_MATH_PARTS_H

#include <stdint.h>

// Kinds of error: those of math.h of the period's compiler, and two more.
enum e_math_error
{
	_error_kind_none = 0,
	_error_kind_domain = 1,        // the function has no value for this argument
	_error_kind_division = 2,      // the result is infinite at this very argument, as in a division by zero
	_error_kind_overflow = 3,
	_error_kind_underflow = 4,
	_error_kind_not_a_number = 7,  // the argument is a quiet NaN; crt_pow says so of a signaling one
	_error_kind_inexact = 8        // the result had to be rounded
};

// Numbers of the functions in reports of errors.
enum e_math_operation
{
	_operation_acos = 13,
	_operation_asin = 14,
	_operation_cosh = 19,
	_operation_exp = 20,
	_operation_fmod = 22,
	_operation_pow = 29,
	_operation_sinh = 31,
	_operation_tanh = 33
};

#define k_ln_2 0.693147180559945309417232121458176568L
#define k_most_exponent 32767.5L         // cutoff for large absolute exponents in the original

enum e_integer_kind
{
	_integer_kind_none,
	_integer_kind_odd,
	_integer_kind_even
};

// Handles a math error and returns the value to give the caller. Supply the equivalent of _87except in src/libcmt/math_errors.cpp.
// For overflow and underflow, math_test_range shifts the exponent down or up by 1536 before passing the result.
// The original handler raises an unmasked exception. For masked range errors it returns a value in double format,
// including infinity, a subnormal or zero as appropriate. Single-argument functions pass 0 for y.
double math_error(int operation, int error, double x, double y, double result);
extern int g_skip_math_errors;     // not 0: no function reports an error

// math_dispatch.c
int is_quiet(double x);
double math_no_number(int operation, double x);
double math_no_number_of_two(int operation, double x, double y);
double math_report(int operation, int error, double x, double y, double result);
double math_domain_error(int operation, double x, double y);

// math_exits.c
long double two_to_the(long double exponent);
double math_test_range(int operation, double x, double y, long double result);

// math_finite.c
double math_sinh(double x);
double math_cosh(double x);
double math_tanh(double x);
double math_exp(double x);
double math_log(double x, int *error);
double math_log10(double x, int *error);

// math_pow.c
int integer_kind_of(double x);

// math_x87.c
double math_fmod(double x, double y);

// The functions of the C library.
double crt_sinh(double x);
double crt_cosh(double x);
double crt_tanh(double x);
double crt_exp(double x);
double crt_fmod(double x, double y);
double crt_pow(double x, double y);
double crt_asin(double x);
double crt_acos(double x);
int64_t crt_ftol2(long double x);

#endif
