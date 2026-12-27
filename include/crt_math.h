// C library: floating point arithmetic: the control and status words of the unit, special numbers, and errors of the mathematical functions.
//
// How an error is reported. A function notices it by its argument or by the exceptions in the status word. If the program has masked the
// exception, the result becomes what IEEE 754 asks for; else an exception of the system is raised, whose handler may change the result.
// Then matherr is asked, if the program has one (this one has none), and errno is set. Begin with _except1 and _87except in math_errors.cpp.
//
// The hand-written functions leave through math_exits.asm, or, if they go through the dispatcher in math_dispatch.asm, through math_finish.
// This file has the addresses of the assembly functions and of the entries inside of them; the .asm files name it in a comment for the checker.
#pragma once
#include <float.h>
#include <math.h>
#include "layout_checks.h"

// @symbol __matherr 0x333108

// math_x87.cpp, math_asin.asm, math_pow.asm
// @symbol _acos_loaded 0x322bf5
// @symbol __CIacos 0x322bd8
// @symbol __CIasin 0x373014
// @symbol _asin_loaded 0x373031
// @symbol _pow 0x372d44
// @symbol __CIpow 0x372d48
// @symbol _pow_loaded 0x372d6c
// @symbol _pow_integer_kind 0x372f31
// @symbol _fmod_finite 0x373b74

// math_entries.asm
// @symbol _sinh 0x372d14
// @symbol _cosh 0x372d1e
// @symbol _tanh 0x372d25
// @symbol __CIsinh 0x372d2c
// @symbol __CIcosh 0x372d36
// @symbol __CItanh 0x372d3d
// @symbol _exp 0x372ff8
// @symbol _fmod 0x373b60

// math_dispatch.asm
// @symbol _math_drop_under_invalid 0x327e57
// @symbol _math_drop_under 0x327e5c
// @symbol _math_zero_of_two 0x327e68
// @symbol _math_zero 0x327e6a
// @symbol _math_one_of_two 0x327e6f
// @symbol _math_one 0x327e71
// @symbol _math_first_not_a_number 0x327ea1
// @symbol _math_invalid_of_two 0x327f0a
// @symbol _math_invalid 0x327f0c
// @symbol _math_note_invalid 0x327f1d

// math_exits.asm
// @symbol _math_report_error 0x327f47
// @symbol _math_exit_test_range 0x32806d

// math_finite.asm
// @symbol _cosh_too_large 0x373365
// @symbol _tanh_is_one 0x37336a
// @symbol _power_of_e 0x373378
// @symbol _add_inverse 0x3733a9
// @symbol _inverse 0x3733bb
// @symbol _math_finish 0x37348f
// @symbol _pow_finite 0x37364c
// @symbol _pow_of_zero 0x3736b4
// @symbol _log_of_zero 0x3736e0
// @symbol _log_of_infinity 0x3736f0
// @symbol _exponent_too_large 0x37374c
// @symbol _math_overflow_of_two 0x37377b
// @symbol _exp_of_infinity 0x37378d
// @symbol _math_integer_kind 0x3737dd
// @symbol _pow_of_infinity 0x373811

enum                              // exceptions in the status word; in the control word the same bits mask them
{
	_x87_invalid = 1,
	_x87_denormal = 2,
	_x87_zero_divide = 4,
	_x87_overflow = 8,
	_x87_underflow = 0x10,
	_x87_inexact = 0x20
};

enum                              // the rest of the control word
{
	k_x87_precision = 0x300,
	k_x87_24_bits = 0,
	k_x87_53_bits = 0x200,
	k_x87_64_bits = 0x300,
	k_x87_rounding = 0xc00,
	k_x87_nearest = 0,
	k_x87_down = 0x400,
	k_x87_up = 0x800,
	k_x87_towards_zero = 0xc00,
	k_x87_affine = 0x1000,          // two infinities, with signs
	k_x87_whole_word = 0xffff
};

enum                              // the exceptions once more, as the functions for errors count them
{
	k_fault_overflow = 1,
	k_fault_underflow = 2,
	k_fault_zero_divide = 4,
	k_fault_invalid = 8,
	k_fault_inexact = 0x10,
	k_fault_precision_lost = 0x20,  // the argument was too large for a sensible result
	k_faults_of_unit = 0x1f         // all but the last
};

enum                              // kinds of error beside those of math.h (_DOMAIN .. _PLOSS)
{
	_error_kind_not_a_number = 7,  // the argument was a quiet NaN
	_error_kind_inexact = 8
};

enum                              // numbers of the mathematical functions, see g_function_names
{
	_operation_floor = 11,
	_operation_ceil = 12,
	_operation_acos = 13,
	_operation_atan2 = 16,
	_operation_fmod = 22,
	_operation_pow = 29,
	k_operation_names = 29          // length of the table of names
};

enum                              // from _sptype
{
	_special_infinite = 1,
	_special_minus_infinite = 2,
	_special_quiet_nan = 3,
	_special_signalling_nan = 4
};

enum                              // from _d_inttype and its relatives in assembly
{
	_integer_kind_none = 0,        // no whole number
	_integer_kind_odd = 1,
	_integer_kind_even = 2
};

union u_double_parts
{
	double value;
	struct { unsigned long low, high; };
	unsigned short words[4];
};
CHECK_SIZE(u_double_parts, 0x8);

#define HIGH_LONG(x) (((u_double_parts *)&(x))->high)
#define LOW_LONG(x) (((u_double_parts *)&(x))->low)
#define TOP_WORD(x) (((unsigned short *)&(x))[3])      // sign, 11 bits of exponent, 4 bits of the fraction
enum { k_double_sign = 0x8000, k_double_exponent = 0x7ff0, k_double_quiet = 8 };  // in the top word; the last one makes a NaN quiet
#define IS_INFINITE(x) (HIGH_LONG(x) == 0x7ff00000 && LOW_LONG(x) == 0)
#define IS_MINUS_INFINITE(x) (HIGH_LONG(x) == 0xfff00000 && LOW_LONG(x) == 0)

extern "C"
{
	extern double g_infinity;
	extern double g_not_a_number;
	extern double g_largest_double;
	extern double g_minus_zero;
	extern int g_no_matherr;

	int __cdecl _statfp();
	int __cdecl _clrfp();
	int __cdecl _ctrlfp(unsigned int control, unsigned int mask);
	void __cdecl _set_statfp(unsigned int flags);
	void __cdecl _setdefaultprecision();

	double __cdecl _frnd(double);
	int __cdecl _sptype(double);
	double __cdecl _set_exp(double, int exponent);
	double __cdecl _decomp(double, int *exponent);

	double __cdecl _handle_qnan1(int operation, double, unsigned int control);
	double __cdecl _except1(unsigned int flags, int operation, double x, double result, unsigned int control);
}
