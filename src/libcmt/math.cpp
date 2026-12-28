// Mathematical functions in C++: ceil and floor, classes and parts of a number, and pow for infinite arguments. The others are
// assembly: math_x87.cpp and the files math_*.asm.
// @flags /O1
#include "crt_math.h"

extern "C"
{
	extern unsigned int g_ceil_control, g_floor_control;
	int __cdecl _d_inttype(double);
}

enum { k_double_half_exponent = 1022 };                   // exponent, as a double stores it, of 0.5 up to 1

#pragma auto_inline(off)

// The next whole number that is not smaller. Infinite numbers stay as they are; one that is no number reports a domain error.
// An inexact result is an exception only if the program has not masked it.
// @retail 0x320fc6
extern "C" double __cdecl ceil(double x)
{
	double result;
	unsigned int control = _ctrlfp(g_ceil_control, k_x87_whole_word);
	if ((TOP_WORD(x) & k_double_exponent) == k_double_exponent)
	{
		switch (_sptype(x))
		{
		case _special_infinite:
		case _special_minus_infinite:
			_ctrlfp(control, k_x87_whole_word);
			return x;
		case _special_quiet_nan:
			return _handle_qnan1(_operation_ceil, x, control);
		default:
			return _except1(k_fault_invalid, _operation_ceil, x, x + 1.0, control);
		}
	}
	result = _frnd(x);
	if (result == x)
	{
		_ctrlfp(control, k_x87_whole_word);
		return result;
	}
	else
	{
		if (control & _x87_inexact)
		{
			_ctrlfp(control, k_x87_whole_word);
			return result;
		}
		return _except1(k_fault_inexact, _operation_ceil, x, result, control);
	}
}

// The next whole number that is not larger, otherwise the same as ceil.
// @retail 0x321099
extern "C" double __cdecl floor(double x)
{
	double result;
	unsigned int control = _ctrlfp(g_floor_control, k_x87_whole_word);
	if ((TOP_WORD(x) & k_double_exponent) == k_double_exponent)
	{
		switch (_sptype(x))
		{
		case _special_infinite:
		case _special_minus_infinite:
			_ctrlfp(control, k_x87_whole_word);
			return x;
		case _special_quiet_nan:
			return _handle_qnan1(_operation_floor, x, control);
		default:
			return _except1(k_fault_invalid, _operation_floor, x, x + 1.0, control);
		}
	}
	result = _frnd(x);
	if (result == x)
	{
		_ctrlfp(control, k_x87_whole_word);
		return result;
	}
	else
	{
		if (control & _x87_inexact)
		{
			_ctrlfp(control, k_x87_whole_word);
			return result;
		}
		return _except1(k_fault_inexact, _operation_floor, x, result, control);
	}
}

// ---- parts of a number

// Rounds to a whole number, as the control word says.
// @retail 0x324a88
extern "C" double __cdecl _frnd(double x)
{
	double result;
	__asm
	{
		fld x
		frndint
		fstp result
	}
	return result;
}

// The same fraction with another exponent: the size of the result is 0.5 or more, but less than 1, times 2 to the power of
// `exponent`.
// @retail 0x324a99
extern "C" double __cdecl _set_exp(double x, int exponent)
{
	double result = x;
	TOP_WORD(result) = (TOP_WORD(x) & 0x800f) | ((exponent + k_double_half_exponent) << 4);
	return result;
}

// What kind of special number this is (_special_..), 0 for an ordinary one.
// @retail 0x324ac3
extern "C" int __cdecl _sptype(double x)
{
	if (IS_INFINITE(x))
		return _special_infinite;
	if (IS_MINUS_INFINITE(x))
		return _special_minus_infinite;
	if ((TOP_WORD(x) & (k_double_exponent | k_double_quiet)) == (k_double_exponent | k_double_quiet))
		return _special_quiet_nan;
	if ((TOP_WORD(x) & (k_double_exponent | k_double_quiet)) == k_double_exponent
		&& ((HIGH_LONG(x) & 0x7ffff) || LOW_LONG(x)))
		return _special_signalling_nan;
	return 0;
}

// Splits a number into a fraction, whose size is 0.5 or more but less than 1, and an exponent of 2. For 0 both are 0.
// @retail 0x324b1e
extern "C" double __cdecl _decomp(double x, int *result)
{
	int exponent;
	double mantissa;
	if (x == 0.0)
	{
		mantissa = 0.0;
		exponent = 0;
	}
	else if ((TOP_WORD(x) & k_double_exponent) == 0
		&& ((HIGH_LONG(x) & 0xfffff) || LOW_LONG(x)))
	{
		int negative;
		exponent = -1021;             // the smallest exponent of a normal number
		negative = x < 0.0;
		while (!(TOP_WORD(x) & 0x10))
		{
			HIGH_LONG(x) <<= 1;
			if (LOW_LONG(x) & 0x80000000)
				HIGH_LONG(x) |= 1;
			LOW_LONG(x) <<= 1;
			exponent--;
		}
		TOP_WORD(x) &= ~0x10;
		if (negative)
			TOP_WORD(x) |= k_double_sign;
		mantissa = _set_exp(x, 0);
	}
	else
	{
		mantissa = _set_exp(x, 0);
		exponent = ((TOP_WORD(x) >> 4) & 0x7ff) - k_double_half_exponent;
	}
	*result = exponent;
	return mantissa;
}

// The class of a number (_FPCLASS_).
// @retail 0x372f59
extern "C" int __cdecl _fpclass(double x)
{
	int sign;
	if ((TOP_WORD(x) & k_double_exponent) == k_double_exponent)
	{
		switch (_sptype(x))
		{
		case _special_infinite:
			return _FPCLASS_PINF;
		case _special_minus_infinite:
			return _FPCLASS_NINF;
		case _special_quiet_nan:
			return _FPCLASS_QNAN;
		default:
			return _FPCLASS_SNAN;
		}
	}
	sign = TOP_WORD(x) & k_double_sign;
	if ((TOP_WORD(x) & k_double_exponent) == 0 && ((HIGH_LONG(x) & 0xfffff) != 0 || LOW_LONG(x) != 0))
		return sign ? _FPCLASS_ND : _FPCLASS_PD;
	if (x == 0.0)
		return sign ? _FPCLASS_NZ : _FPCLASS_PZ;
	return sign ? _FPCLASS_NN : _FPCLASS_PN;
}

// ---- pow

// Is x a whole number? _integer_kind_none, _integer_kind_odd or _integer_kind_even.
// @retail 0x373843
extern "C" int __cdecl _d_inttype(double x)
{
	double half, whole;
	if (_fpclass(x) & (_FPCLASS_ND | _FPCLASS_PD))
		return _integer_kind_none;
	whole = _frnd(x);
	if (whole == x)
	{
		half = x / 2;
		if (_frnd(half) == half)
			return _integer_kind_even;
		return _integer_kind_odd;
	}
	return _integer_kind_none;
}

// x to the power of y if one of them is infinite. Returns 0, or 1 if there is no result (1 or -1 to an infinite power), which is
// not a number then.
// @retail 0x3738a8
extern "C" int __cdecl _powhlp(double x, double y, double *result)
{
	int error = 0;
	double size = x < 0.0 ? -x : x;
	if (IS_INFINITE(y))
	{
		if (size > 1.0)
			*result = g_infinity;
		else if (size < 1.0)
			*result = 0.0;
		else
		{
			*result = g_not_a_number;
			error = 1;
		}
	}
	else if (IS_MINUS_INFINITE(y))
	{
		if (size > 1.0)
			*result = 0.0;
		else if (size < 1.0)
			*result = g_infinity;
		else
		{
			*result = g_not_a_number;
			error = 1;
		}
	}
	else if (IS_INFINITE(x))
	{
		if (y > 0.0)
			*result = g_infinity;
		else if (y < 0.0)
			*result = 0.0;
		else
			*result = 1.0;
	}
	else if (IS_MINUS_INFINITE(x))
	{
		int type = _d_inttype(y);
		if (y > 0.0)
			*result = type == _integer_kind_odd ? -g_infinity : g_infinity;
		else if (y < 0.0)
			*result = type == _integer_kind_odd ? g_minus_zero : 0.0;
		else
			*result = 1.0;
	}
	return error;
}
