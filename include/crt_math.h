// The C library: the mathematical functions, their errors, special numbers, and the control and status words of the floating point unit.
//
// Words:
//   the unit         the floating point unit of the processor (x87). Its registers are a stack: st is the top, st(1) the one below
//   the status word  the unit notes in it which exceptions have happened (_x87_..), and the outcome of a comparison
//   the control word says how the unit rounds, how many bits a result has (the precision), and which exceptions are masked: with a
//                    masked one the unit goes on with a result of its own, else the system raises an exception
//   a NaN            "not a number": the result of an invalid operation, such as 0 / 0. A quiet one goes through further calculations, a
//                    signaling one makes each of them invalid
//   a domain error   the argument is one for which the function has no value, such as acos(2)
//   matherr          a function that a program can have to learn of errors and to change results. Here g_no_matherr can bypass the stub
//
// How an error is reported. A function notices it by its argument or by the exceptions in the status word. If the program has masked the
// exception, the function returns the result that IEEE 754 asks for, the standard for floating point numbers (but it cuts off an underflow
// and does not round it); else an exception of the system is raised, whose handler may change the result. The matherr call can be skipped for
// an unnamed operation or a result that is only inexact. If that does not settle the matter, errno becomes EDOM for a domain error, and
// ERANGE for a singularity or overflow. Other errors leave errno as it is. Begin with _except1 and _87except in math_errors.cpp.
//
// The hand-written functions leave through math_exits.asm, or, if they go through the dispatcher in math_dispatch.asm, through _math_finish.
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
	k_x87_toward_zero = 0xc00,
	k_x87_affine = 0x1000,          // there are two infinities, with signs; newer units know nothing else
	k_x87_whole_word = 0xffff,
	k_x87_usual = 0x27f             // what a program normally has: 53 bits, rounding to the nearest number, all exceptions masked
};

enum                              // the exceptions once more, with the numbers that math_errors.cpp uses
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
	_error_kind_not_a_number = 7,  // the argument was a quiet NaN; pow says so of a signaling one, see math_pow.asm
	_error_kind_inexact = 8        // the result had to be rounded
};

enum                              // numbers of the mathematical functions, see g_function_names
{
	_operation_sqrt = 5,
	_operation_floor = 11,
	_operation_ceil = 12,
	_operation_acos = 13,
	_operation_asin = 14,
	_operation_atan = 15,
	_operation_atan2 = 16,
	_operation_cabs = 17,
	_operation_cos = 18,
	_operation_cosh = 19,
	_operation_exp = 20,
	_operation_fabs = 21,
	_operation_fmod = 22,
	_operation_frexp = 23,
	_operation_hypot = 24,
	_operation_ldexp = 25,
	_operation_log = 26,
	_operation_log10 = 27,
	_operation_modf = 28,
	_operation_pow = 29,
	_operation_sin = 30,
	_operation_sinh = 31,
	_operation_tan = 32,
	_operation_tanh = 33,
	_operation_y0 = 34,
	_operation_y1 = 35,
	_operation_yn = 36,
	_operation_logb = 37,
	_operation_nextafter = 38,
	k_operation_names = 29          // length of the table of names
};

// A result that is too small for a double comes with its exponent raised by this, as IEEE 754 says, and one that is too large with an exponent
// lowered by it.
enum { k_exception_scale = 1536 };

enum                              // special numbers, from _sptype
{
	_special_plus_infinite = 1,
	_special_minus_infinite = 2,
	_special_quiet_nan = 3,
	_special_signaling_nan = 4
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
	unsigned short words[4];       // least significant first. Word 3 holds the sign, exponent and top four fraction bits
};
CHECK_SIZE(u_double_parts, 0x8);

#define HIGH_LONG(x) (((u_double_parts *)&(x))->high)
#define LOW_LONG(x) (((u_double_parts *)&(x))->low)
#define TOP_WORD(x) (((unsigned short *)&(x))[3])

// The parts of a double. The bit of the fraction before the point is not stored: it is 1 in a normal number, and 0 in a denormal one, which is
// too small for that.
enum
{
	k_double_sign = 0x8000,         // in the top word: the sign,
	k_double_exponent = 0x7ff0,     // ... the exponent; all bits set: infinite or a NaN; none set: 0 or a denormal number
	k_double_exponent_shift = 4,    // ... which begins above four bits of the fraction
	k_double_top_fraction = 0xf,    // ... and the first bits of the fraction
	k_double_quiet = 8,             // the highest of these: it makes a NaN quiet
	k_double_unstored = 0x10,       // where the bit before the point is while a number is shifted
	k_double_high_fraction = 0xfffff,                    // in the high half: the fraction
	k_double_high_1 = 0x3ff00000,   // the high half of 1.0
	k_double_bias = 0x3ff,          // is added to the exponent when it is stored
	k_double_special = 0x7ff        // the exponent, as it is stored, of what is infinite or a NaN
};

enum                              // exponents of a double as _decomp gives them: for a fraction of 0.5 or more and less than 1
{
	k_smallest_normal_exponent = -1021,
	k_underflow_exponent = -1074,   // a result with a smaller exponent becomes 0. The smallest denormal number has -1073
	k_double_half_exponent = 1022   // is added to such an exponent when it is stored
};

#define IS_SPECIAL(x) ((TOP_WORD(x) & k_double_exponent) == k_double_exponent)       // infinite or a NaN
#define IS_DENORMAL(x) ((TOP_WORD(x) & k_double_exponent) == 0 && ((HIGH_LONG(x) & k_double_high_fraction) || LOW_LONG(x)))
#define IS_PLUS_INFINITE(x) (HIGH_LONG(x) == 0x7ff00000 && LOW_LONG(x) == 0)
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
	double __cdecl _decomp(double x, int *exponent_out);

	double __cdecl _handle_qnan1(int operation, double, unsigned int control);
	double __cdecl _except1(unsigned int flags, int operation, double x, double result, unsigned int control);
}
