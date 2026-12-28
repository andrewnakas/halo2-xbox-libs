// Floating point numbers from text, for scanf. Begin with text_to_double: __strgtold12 reads the text into a number of 80 bits,
// _ld12cvt rounds that to double or float.
// @flags /O1
#include "crt_float.h"

#pragma intrinsic(memset)
#pragma auto_inline(off)

enum { k_fraction_longs = 3 };

enum number_state                 // what the text has shown so far
{
	_at_start, _after_zero, _after_sign, _in_number, _in_decimals, _after_point, _after_e, _after_e_sign, _after_e_zero,
	_in_exponent, _at_end, _after_digits_sign
};

enum
{
	k_max_read_digits = 25,                  // one more than are used
	k_max_exponent = 5200,
	k_number_underflow = 1,             // the results of __strgtold12
	k_number_overflow = 2,
	k_no_number = 4
};

enum { k_converted = 0, _converted_too_large = 1, _converted_too_small = 2 };   // the results of _ld12cvt

#define IS_DIGIT(c) IS_CLASS((unsigned char)(c), _DIGIT)
// where a bit of a fraction stands: which long, and how far from its lowest bit
#define IN_LONG(bit) ((bit) / 32)
#define SHIFT_IN_LONG(bit) (31 - (bit) % 32)

// ---- reading

// Reads a decimal number, as far as the text goes on as one; *end is the first character behind it. `scale` is added to the
// exponent if the text has none, `decimals` of the digits stand behind the point if it has none, and with `short_exponent` a
// sign alone starts an exponent. `keep_extra` is for __multtenpow12. Returns 0, or what is wrong: k_no_number (the number is 0
// then), k_number_overflow (infinite) or k_number_underflow (0).
// @retail 0x328d85
extern "C" unsigned int __cdecl __strgtold12(s_long_double *number, const char **end, const char *text, int keep_extra,
	int scale, int decimals, int short_exponent)
{
	char digits[k_max_read_digits];
	char *digit = digits;
	s_long_double parsed;
	const char *start, *p;            // start: where to go back to when the last part is none
	unsigned short sign = 0;
	int exponent_sign = 1;
	unsigned int digit_count = 0;
	int any_digits = 0;
	int has_point = 0;
	int has_exponent = 0;
	int exponent = 0;
	int shift = 0;                    // of the decimal point
	unsigned int result = 0;
	int overflow = 0, underflow = 0;
	int state = _at_start;
	unsigned short extra, top;
	unsigned long low, high;
	char c;

	start = p = text;
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
		p++;
	while (state != _at_end)
	{
		c = *p++;
		switch (state)
		{
		case _at_start:
			if (c >= '1' && c <= '9')
			{
				state = _in_number;
				p--;
			}
			else if (c == g_decimal_point)
				state = _after_point;
			else
			{
				switch (c)
				{
				case '+':
					state = _after_sign;
					sign = 0;
					break;
				case '-':
					state = _after_sign;
					sign = k_long_double_sign;
					break;
				case '0':
					state = _after_zero;
					break;
				default:
					state = _at_end;
					p--;
					break;
				}
			}
			break;

		case _after_zero:
			any_digits = 1;
			if (c >= '1' && c <= '9')
			{
				state = _in_number;
				p--;
			}
			else if (c == g_decimal_point)
				state = _in_decimals;
			else
			{
				switch (c)
				{
				case '+':
				case '-':
					p--;
					state = _after_digits_sign;
					break;
				case '0':
					state = _after_zero;
					break;
				case 'D':
				case 'E':
				case 'd':
				case 'e':
					state = _after_e;
					break;
				default:
					state = _at_end;
					p--;
					break;
				}
			}
			break;

		case _after_sign:
			if (c >= '1' && c <= '9')
			{
				state = _in_number;
				p--;
			}
			else if (c == g_decimal_point)
				state = _after_point;
			else if (c == '0')
				state = _after_zero;
			else
			{
				state = _at_end;
				p = start;
			}
			break;

		case _in_number:
			any_digits = 1;
			for (; IS_DIGIT(c); c = *p++)
			{
				if (digit_count < k_max_read_digits)
				{
					digit_count++;
					*digit++ = c - '0';
				}
				else
					shift++;
			}
			if (c == g_decimal_point)
				state = _in_decimals;
			else
			{
				switch (c)
				{
				case '+':
				case '-':
					p--;
					state = _after_digits_sign;
					break;
				case 'D':
				case 'E':
				case 'd':
				case 'e':
					state = _after_e;
					break;
				default:
					state = _at_end;
					p--;
					break;
				}
			}
			break;

		case _in_decimals:
			any_digits = 1;
			has_point = 1;
			if (digit_count == 0)
			{
				for (; c == '0'; c = *p++)
					shift--;
			}
			for (; IS_DIGIT(c); c = *p++)
			{
				if (digit_count < k_max_read_digits)
				{
					digit_count++;
					*digit++ = c - '0';
					shift--;
				}
			}
			switch (c)
			{
			case '+':
			case '-':
				p--;
				state = _after_digits_sign;
				break;
			case 'D':
			case 'E':
			case 'd':
			case 'e':
				state = _after_e;
				break;
			default:
				state = _at_end;
				p--;
				break;
			}
			break;

		case _after_point:
			has_point = 1;
			if (IS_DIGIT(c))
			{
				state = _in_decimals;
				p--;
			}
			else
			{
				state = _at_end;
				p = start;
			}
			break;

		case _after_e:
			start = p - 2;
			if (c >= '1' && c <= '9')
			{
				state = _in_exponent;
				p--;
			}
			else
			{
				switch (c)
				{
				case '+':
					state = _after_e_sign;
					break;
				case '-':
					state = _after_e_sign;
					exponent_sign = -1;
					break;
				case '0':
					state = _after_e_zero;
					break;
				default:
					state = _at_end;
					p = start;
					break;
				}
			}
			break;

		case _after_e_zero:
			has_exponent = 1;
			while (c == '0')
				c = *p++;
			if (c >= '1' && c <= '9')
			{
				state = _in_exponent;
				p--;
			}
			else
			{
				state = _at_end;
				p--;
			}
			break;

		case _after_e_sign:
			if (c >= '1' && c <= '9')
			{
				state = _in_exponent;
				p--;
			}
			else if (c == '0')
				state = _after_e_zero;
			else
			{
				state = _at_end;
				p = start;
			}
			break;

		case _in_exponent:
			{
				int value;
				has_exponent = 1;
				value = 0;
				for (; IS_DIGIT(c); c = *p++)
				{
					value = value * 10 + (c - '0');
					if (value > k_max_exponent)
					{
						value = k_max_exponent + 1;
						break;
					}
				}
				exponent = value;
				while (IS_DIGIT(c))
					c = *p++;
				state = _at_end;
				p--;
			}
			break;

		case _after_digits_sign:
			if (short_exponent)
			{
				start = p - 1;
				switch (c)
				{
				case '+':
					state = _after_e_sign;
					break;
				case '-':
					state = _after_e_sign;
					exponent_sign = -1;
					break;
				default:
					state = _at_end;
					p = start;
					break;
				}
			}
			else
			{
				state = _at_end;
				p--;
			}
			break;
		}
	}
	*end = p;

	if (any_digits)
	{
		if (digit_count > k_max_read_digits - 1)
		{
			if (digits[k_max_read_digits - 2] >= 5)       // as in the original: not the digit that is dropped decides
				digits[k_max_read_digits - 2]++;
			digit_count = k_max_read_digits - 1;
			digit--;
			shift++;
		}
		if (digit_count > 0)
		{
			for (digit--; *digit == 0; digit--)
			{
				digit_count--;
				shift++;
			}
			__mtold12(digits, digit_count, (u_long_double *)&parsed);
			if (exponent_sign < 0)
				exponent = -exponent;
			exponent += shift;
			if (!has_exponent)
				exponent += scale;
			if (!has_point)
				exponent -= decimals;
			if (exponent > k_max_exponent)
				overflow = 1;
			else if (exponent < -k_max_exponent)
				underflow = 1;
			else
			{
				__multtenpow12((u_long_double *)&parsed, exponent, keep_extra);
				extra = parsed.extra;
				low = parsed.low;
				high = parsed.high;
				top = parsed.exponent;
			}
		}
		else
		{
			extra = 0;
			top = 0;
			high = 0;
			low = 0;
		}
	}
	else
	{
		result = k_no_number;
		extra = 0;
		top = 0;
		high = 0;
		low = 0;
	}
	if (overflow)
	{
		top = k_long_double_special;
		high = 0x80000000;
		low = 0;
		extra = 0;
		result = k_number_overflow;
	}
	else if (underflow)
	{
		result = k_number_underflow;
		extra = 0;
		top = 0;
		high = 0;
		low = 0;
	}
	number->extra = extra;
	number->low = low;
	number->high = high;
	number->exponent = top | sign;
	return result;
}

// ---- rounding to double and float

// 1 if all bits behind `bit` are zero, else 0.
// @retail 0x328a07
extern "C" int __cdecl _ZeroTail(unsigned long *fraction, int bit)
{
	int index = IN_LONG(bit);
	int shift = SHIFT_IN_LONG(bit);
	if (fraction[index] & ~(-1 << shift))
		return 0;
	for (index++; index < k_fraction_longs; index++)
		if (fraction[index] != 0)
			return 0;
	return 1;
}

// Adds one at `bit`. Returns the carry.
// @retail 0x328a39
extern "C" int __cdecl _IncMan(unsigned long *fraction, int bit)
{
	int index = IN_LONG(bit);
	int shift = SHIFT_IN_LONG(bit);
	int carry = __addl(fraction[index], 1 << shift, &fraction[index]);
	for (index--; index >= 0 && carry; index--)
		carry = __addl(fraction[index], 1, &fraction[index]);
	return carry;
}

// Rounds to `precision` bits, to the nearest number; from the middle it always goes down. The bit behind them is not cleared.
// Returns the carry.
// @retail 0x328a86
extern "C" int __cdecl _RoundMan(unsigned long *fraction, int precision)
{
	int carry = 0;
	int last = precision - 1;
	int index = IN_LONG(last + 1);
	int shift = SHIFT_IN_LONG(last + 1);
	if (fraction[index] & (1 << shift))
	{
		if (!_ZeroTail(fraction, last + 1))
			carry = _IncMan(fraction, last);
	}
	fraction[index] &= -1 << shift;
	for (int i = index + 1; i < k_fraction_longs; i++)
		fraction[i] = 0;
	return carry;
}

// Copies a fraction.
// @retail 0x328af8
extern "C" void __cdecl _CopyMan(unsigned long *to, unsigned long *from)
{
	unsigned long *source = from, *target = to;
	for (int i = 0; i < k_fraction_longs; i++)
		*target++ = *source++;
}

// 1 if the fraction is zero, else 0.
// @retail 0x328b13
extern "C" int __cdecl _IsZeroMan(unsigned long *fraction)
{
	for (int i = 0; i < k_fraction_longs; i++)
		if (fraction[i] != 0)
			return 0;
	return 1;
}

// Shifts a fraction to the right by `count` bits.
// @retail 0x328b2c
extern "C" void __cdecl _ShrMan(unsigned long *fraction, int count)
{
	int longs = count / 32;
	int bits = count % 32;
	unsigned long mask = ~(-1 << bits);
	unsigned long carry = 0;
	volatile unsigned long lost;  // volatile: only so it matches
	int i;
	for (i = 0; i < k_fraction_longs; i++)
	{
		lost = fraction[i] & mask;
		fraction[i] = (fraction[i] >> bits) | carry;
		carry = lost << (32 - bits);
	}
	for (i = k_fraction_longs - 1; i >= 0; i--)
	{
		if (i >= longs)
			fraction[i] = fraction[i - longs];
		else
			fraction[i] = 0;
	}
}

// From the inner form to double or float, as `format` says. Returns k_converted, _converted_too_large (it becomes infinite) or
// _converted_too_small (it becomes denormal or 0).
// @retail 0x328ba7
extern "C" int __cdecl _ld12cvt(s_long_double *from, void *to, s_float_format *format)
{
	unsigned long fraction[k_fraction_longs], saved[k_fraction_longs];
	int exponent, result;
	unsigned long value;
	int sign;
	exponent = (from->exponent & k_long_double_special) - k_long_double_bias;
	sign = from->exponent & k_long_double_sign;
	fraction[0] = from->high;
	fraction[1] = from->low;
	fraction[2] = from->extra << 16;
	if (exponent == -k_long_double_bias)
	{
		value = 0;
		if (_IsZeroMan(fraction))
			result = k_converted;
		else
		{
			memset(fraction, 0, sizeof(fraction));
			result = _converted_too_small;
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
			result = _converted_too_small;
		}
		else if (exponent <= format->min_exponent)
		{
			exponent = format->min_exponent - exponent;
			_CopyMan(fraction, saved);
			_ShrMan(fraction, exponent);
			_RoundMan(fraction, format->precision);
			_ShrMan(fraction, format->exponent_bits + 1);
			value = 0;
			result = _converted_too_small;
		}
		else if (exponent >= format->max_exponent)
		{
			memset(fraction, 0, sizeof(fraction));
			fraction[0] |= 0x80000000;
			_ShrMan(fraction, format->exponent_bits);
			value = format->max_exponent + format->bias;
			result = _converted_too_large;
		}
		else
		{
			fraction[0] &= 0x7fffffff;
			value = exponent + format->bias;
			_ShrMan(fraction, format->exponent_bits);
			result = k_converted;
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

// From the inner form to double, with the results of _ld12cvt.
// @retail 0x328cff
extern "C" int __cdecl long_double_to_double(s_long_double *from, s_double_bits *to)
{
	return _ld12cvt(from, to, &g_double_format);
}

// From the inner form to float, with the results of _ld12cvt.
// @retail 0x328d15
extern "C" int __cdecl long_double_to_float(s_long_double *from, unsigned long *to)
{
	return _ld12cvt(from, to, &g_single_format);
}

// The double that a text begins with, with the results of _ld12cvt. A text without a number gives 0 and k_converted.
// @retail 0x328d2b
extern "C" int __cdecl text_to_double(s_double_bits *result, const char *text)
{
	s_long_double value;
	const char *end;
	__strgtold12(&value, &end, text, 0, 0, 0, 0);
	return long_double_to_double(&value, result);
}

// The float that a text begins with, with the results of _ld12cvt. A text without a number gives 0 and k_converted.
// @retail 0x328d58
extern "C" int __cdecl text_to_float(unsigned long *result, const char *text)
{
	s_long_double value;
	const char *end;
	__strgtold12(&value, &end, text, 0, 0, 0, 0);
	return long_double_to_float(&value, result);
}
