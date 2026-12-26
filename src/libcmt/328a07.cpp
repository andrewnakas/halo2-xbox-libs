// C runtime: from the inner form of a floating point number, 80 bits and more, to double and float, with rounding.
// The fraction is held in three longs, the highest first; bit 0 is the highest bit of the first.
// @flags /O1
#include "crt_lib.h"
#include "crt_float.h"

#pragma intrinsic(memset)
#pragma auto_inline(off)

enum { FRACTION_LONGS = 3 };

extern "C"
{
	int __cdecl __addl(unsigned long, unsigned long, unsigned long *);      // sum of two longs, returns the carry
	unsigned int __cdecl __strgtold12(s_long_double *, const char **end, const char *text, int multiply, int scale,
		int decimals, int short_exponent);
	extern s_float_format data_4629cc;                  // double
	extern s_float_format data_4629e4;                  // float
}

// are all bits from `bit` on zero?
extern "C" int __cdecl _ZeroTail(unsigned long *fraction, int bit)
{
	int index = bit / 32;
	int shift = 31 - bit % 32;
	if (fraction[index] & ~(-1 << shift))
		return 0;
	for (index++; index < FRACTION_LONGS; index++)
		if (fraction[index] != 0)
			return 0;
	return 1;
}

// adds one at `bit`, returns the carry
extern "C" int __cdecl _IncMan(unsigned long *fraction, int bit)
{
	int index = bit / 32;
	int shift = 31 - bit % 32;
	int carry = __addl(fraction[index], 1 << shift, &fraction[index]);
	for (index--; index >= 0 && carry; index--)
		carry = __addl(fraction[index], 1, &fraction[index]);
	return carry;
}

// keeps `precision` bits, returns the carry
extern "C" int __cdecl _RoundMan(unsigned long *fraction, int precision)
{
	int carry = 0;
	int last = precision - 1;
	int index = (last + 1) / 32;
	int shift = 31 - (last + 1) % 32;
	if (fraction[index] & (1 << shift))
	{
		if (!_ZeroTail(fraction, last + 1))
			carry = _IncMan(fraction, last);
	}
	fraction[index] &= -1 << shift;
	for (int i = index + 1; i < FRACTION_LONGS; i++)
		fraction[i] = 0;
	return carry;
}

extern "C" void __cdecl _CopyMan(unsigned long *to, unsigned long *from)
{
	unsigned long *source = from, *target = to;
	for (int i = 0; i < FRACTION_LONGS; i++)
		*target++ = *source++;
}

extern "C" int __cdecl _IsZeroMan(unsigned long *fraction)
{
	for (int i = 0; i < FRACTION_LONGS; i++)
		if (fraction[i] != 0)
			return 0;
	return 1;
}

extern "C" void __cdecl _ShrMan(unsigned long *fraction, int count)
{
	int longs = count / 32;
	int bits = count % 32;
	unsigned long mask = ~(-1 << bits);
	unsigned long carry = 0;
	int i;
	for (i = 0; i < FRACTION_LONGS; i++)
	{
		unsigned long value = fraction[i];
		unsigned long lost = value & mask;
		value = (value >> bits) | carry;
		fraction[i] = value;
		carry = lost << (32 - bits);
	}
	for (i = FRACTION_LONGS - 1; i >= 0; i--)
	{
		if (i >= longs)
			fraction[i] = fraction[i - longs];
		else
			fraction[i] = 0;
	}
}

// returns 0: done, 1: too large, 2: too small
extern "C" int __cdecl _ld12cvt(s_long_double *from, void *to, s_float_format *format)
{
	unsigned long fraction[FRACTION_LONGS], saved[FRACTION_LONGS];
	int exponent, result;
	unsigned long value;
	int sign;
	exponent = (from->exponent & 0x7fff) - 0x3fff;
	sign = from->exponent & 0x8000;
	fraction[0] = from->high;
	fraction[1] = from->low;
	fraction[2] = from->extra << 16;
	if (exponent == -0x3fff)
	{
		value = 0;
		if (_IsZeroMan(fraction))
			result = 0;
		else
		{
			memset(fraction, 0, sizeof(fraction));
			result = 2;
		}
	}
	else
	{
		_CopyMan(saved, fraction);
		if (_RoundMan(fraction, format->precision))
			exponent++;
		if (exponent < format->min_exponent - format->precision)
		{
			memset(fraction, 0, sizeof(fraction));
			value = 0;
			result = 2;
		}
		else if (exponent <= format->min_exponent)
		{
			exponent = format->min_exponent - exponent;
			_CopyMan(fraction, saved);
			_ShrMan(fraction, exponent);
			_RoundMan(fraction, format->precision);
			_ShrMan(fraction, format->exponent_bits + 1);
			value = 0;
			result = 2;
		}
		else if (exponent >= format->max_exponent)
		{
			memset(fraction, 0, sizeof(fraction));
			fraction[0] |= 0x80000000;
			_ShrMan(fraction, format->exponent_bits);
			value = format->max_exponent + format->bias;
			result = 1;
		}
		else
		{
			fraction[0] &= 0x7fffffff;
			value = exponent + format->bias;
			_ShrMan(fraction, format->exponent_bits);
			result = 0;
		}
	}
	value <<= 31 - format->exponent_bits;
	value |= sign ? 0x80000000 : 0;
	value |= fraction[0];
	if (format->bits == 64)
	{
		((unsigned long *)to)[1] = value;
		((unsigned long *)to)[0] = fraction[1];
	}
	else if (format->bits == 32)
		*(unsigned long *)to = value;
	return result;
}

extern "C" int __cdecl function_328cff(s_long_double *from, s_double_bits *to)
{
	return _ld12cvt(from, to, &data_4629cc);
}

extern "C" int __cdecl function_328d15(s_long_double *from, unsigned long *to)
{
	return _ld12cvt(from, to, &data_4629e4);
}

extern "C" int __cdecl function_328d2b(s_double_bits *result, const char *text)
{
	s_long_double value;
	const char *end;
	__strgtold12(&value, &end, text, 0, 0, 0, 0);
	return function_328cff(&value, result);
}

extern "C" int __cdecl function_328d58(unsigned long *result, const char *text)
{
	s_long_double value;
	const char *end;
	__strgtold12(&value, &end, text, 0, 0, 0, 0);
	return function_328d15(&value, result);
}
