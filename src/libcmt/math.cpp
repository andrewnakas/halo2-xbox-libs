// The mathematical functions in C++: ceil and floor, the parts and the class of a number, and pow for infinite arguments. Begin with
// round_to_whole. The other functions are assembly, in math_x87.cpp and the files math_*.asm.
// @flags /O1 /Ob1
#include "crt_math.h"

// Stands in for the matherr that a program may have: returns 0, which means that it has done nothing about the error. Nothing calls it as
// long as g_no_matherr is not 0.
extern "C" int __cdecl _matherr(struct _exception *)
{
	return 0;
}

extern "C"
{
	// the control words for ceil and floor: no exceptions, 64 bits; ceil rounds up, floor down
	extern unsigned int g_ceil_control, g_floor_control;
	int __cdecl _d_inttype(double);
}

// Rounds x to a whole number, for ceil and floor. `rounding_control` is the control word for that and says in which direction; _ctrlfp
// sets it and returns the one before, which each end puts back. An infinite number comes back as it is; a NaN is a domain error. If x
// was not whole the result is inexact, which is an exception only if the program has not masked it.
__forceinline double round_to_whole(const double &x, unsigned int rounding_control, int operation)
{
	double result;
	unsigned int control = _ctrlfp(rounding_control, k_x87_whole_word);
	if (IS_SPECIAL(x))
	{
		switch (_sptype(x))
		{
		case _special_plus_infinite:
		case _special_minus_infinite:
			_ctrlfp(control, k_x87_whole_word);
			return x;
		case _special_quiet_nan:
			return _handle_qnan1(operation, x, control);
		default:
			return _except1(k_fault_invalid, operation, x, x + 1.0, control);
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
		return _except1(k_fault_inexact, operation, x, result, control);
	}
}

// Returns the next whole number that is not smaller than x.
// @retail 0x320fc6
extern "C" double __cdecl ceil(double x)
{
	return round_to_whole(x, g_ceil_control, _operation_ceil);
}

// Returns the next whole number that is not larger than x.
// @retail 0x321099
extern "C" double __cdecl floor(double x)
{
	return round_to_whole(x, g_floor_control, _operation_floor);
}

// ---- parts of a number

// Rounds a number to a whole one, in the direction that the control word says.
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

// Returns x with another exponent. Its fraction counts as 0.5 or more but less than 1, and the result is that times 2 to the power of
// `exponent`, with the sign of x. It must be a normal number, so `exponent` must be from -1021 to 1024, which is not checked.
// @retail 0x324a99
extern "C" double __cdecl _set_exp(double x, int exponent)
{
	double result = x;
	TOP_WORD(result) = (TOP_WORD(x) & (k_double_sign | k_double_top_fraction)) | ((exponent + k_double_half_exponent) << k_double_exponent_shift);
	return result;
}

// Returns the kind of a special number (_special_..), or 0 for an ordinary one.
// @retail 0x324ac3
extern "C" int __cdecl _sptype(double x)
{
	if (IS_PLUS_INFINITE(x))
		return _special_plus_infinite;
	if (IS_MINUS_INFINITE(x))
		return _special_minus_infinite;
	if ((TOP_WORD(x) & (k_double_exponent | k_double_quiet)) == (k_double_exponent | k_double_quiet))
		return _special_quiet_nan;
	if ((TOP_WORD(x) & (k_double_exponent | k_double_quiet)) == k_double_exponent
		&& ((HIGH_LONG(x) & (k_double_high_fraction >> 1)) || LOW_LONG(x)))
		return _special_signaling_nan;
	return 0;
}

// Splits a number into a fraction, which it returns, and an exponent of 2, which it stores in *exponent_out. The fraction is 0.5 or more
// but less than 1, with the sign of x. For 0 both are 0.
// @retail 0x324b1e
extern "C" double __cdecl _decomp(double x, int *exponent_out)
{
	int exponent;
	double fraction;
	if (x == 0.0)
	{
		fraction = 0.0;
		exponent = 0;
	}
	else if (IS_DENORMAL(x))
	{
		int negative;
		exponent = k_smallest_normal_exponent;                  // shift until the highest bit of the fraction is in its place
		negative = x < 0.0;
		while (!(TOP_WORD(x) & k_double_unstored))
		{
			HIGH_LONG(x) <<= 1;
			if (LOW_LONG(x) & 0x80000000)
				HIGH_LONG(x) |= 1;
			LOW_LONG(x) <<= 1;
			exponent--;
		}
		TOP_WORD(x) &= ~k_double_unstored;
		if (negative)
			TOP_WORD(x) |= k_double_sign;
		fraction = _set_exp(x, 0);
	}
	else
	{
		fraction = _set_exp(x, 0);
		exponent = ((TOP_WORD(x) >> k_double_exponent_shift) & k_double_special) - k_double_half_exponent;
	}
	*exponent_out = exponent;
	return fraction;
}

// Classifies a double by sign and kind, distinguishing zeros, denormals, normals, infinities and quiet or signaling NaNs.
// @retail 0x372f59
extern "C" int __cdecl _fpclass(double x)
{
	int sign;
	if (IS_SPECIAL(x))
	{
		switch (_sptype(x))
		{
		case _special_plus_infinite:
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
	if (IS_DENORMAL(x))
		return sign ? _FPCLASS_ND : _FPCLASS_PD;
	if (x == 0.0)
		return sign ? _FPCLASS_NZ : _FPCLASS_PZ;
	return sign ? _FPCLASS_NN : _FPCLASS_PN;
}

// ---- pow

// Tells whether x is a whole number. Returns _integer_kind_none if not, else _integer_kind_odd or _integer_kind_even. An infinite x
// passes for an even one: the caller has to look for that first.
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

// Stores x to the power of y in *result, if one of the two is infinite. Returns 0; or 1 if there is no such power, for 1 or -1 to an
// infinite power: then *result is a NaN.
// @retail 0x3738a8
extern "C" int __cdecl _powhlp(double x, double y, double *result)
{
	int error = 0;
	double magnitude = x < 0.0 ? -x : x;
	if (IS_PLUS_INFINITE(y))
	{
		if (magnitude > 1.0)
			*result = g_infinity;
		else if (magnitude < 1.0)
			*result = 0.0;
		else
		{
			*result = g_not_a_number;
			error = 1;
		}
	}
	else if (IS_MINUS_INFINITE(y))
	{
		if (magnitude > 1.0)
			*result = 0.0;
		else if (magnitude < 1.0)
			*result = g_infinity;
		else
		{
			*result = g_not_a_number;
			error = 1;
		}
	}
	else if (IS_PLUS_INFINITE(x))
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
