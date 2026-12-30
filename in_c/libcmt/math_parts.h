// What the C versions of the runtime's mathematical functions share. The names of errors and functions are those of include/crt_math.h.
//
// The original calculates on the coprocessor of the x86, whose numbers have 80 bits, 64 of them for the digits. These functions take long double
// for that. It has other bits on other processors, 113 for the digits on an ARM with 64 bits: then the last place of a result can differ, and
// with no more than the 53 of a double it is wrong more often.
//
// How the originals are cut. An entry (math_entries.asm) names a description of the function; a dispatcher (math_dispatch.asm) finds the class of
// each argument, an ordinary number, 0, infinite or not a number, and jumps through a table in the description to the code for it; that leaves its
// result on the coprocessor's stack; and _math_finish (math_finite.asm) looks for errors. asin, acos and pow do all this by themselves and leave
// through math_exits.asm. In C a function is one piece: it asks for the special classes first and then calculates.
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
#define k_most_exponent 32767.5L         // 2 to a higher power is infinite, or 0 with a minus, even with 80 bits

enum e_integer_kind
{
	_integer_kind_none,
	_integer_kind_odd,
	_integer_kind_even
};

// Reports an error of a function and returns the result that the function shall give. It is _87except in src/libcmt/math_errors.cpp, which is no
// assembly; who builds these files provides it. `result` is the one that the function has, but one that is too large or too small for a double comes
// with an exponent that is 1536 less or more, as IEEE 754, the standard for such numbers, says. If the program has masked the exception, as is usual,
// _87except makes of it what a double can hold: infinity, or the largest number if the rounding says so; a denormal number, or 0. Else it raises the
// exception. y is 0 for functions of one argument.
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
