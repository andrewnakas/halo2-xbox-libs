// Floating point numbers from text, for scanf. Begin with text_to_double: __strgtold12 reads the text into a number in the long form, and
// _ld12cvt rounds that to double or float. The words are explained in crt_float.h.
// @flags /O1
#include "crt_float.h"

#pragma intrinsic(memset)

enum { k_fraction_longs = 3 };

enum number_state                 // what the text has shown so far
{
	_at_start,
	_after_zero,                   // zeros at the start of the number
	_after_sign,
	_in_number,                    // the digits in front of the point
	_in_decimals,
	_after_point,                  // a point without a digit in front of it: one has to follow
	_after_e,
	_after_e_sign,
	_after_e_zero,                 // zeros at the start of the exponent
	_in_exponent,
	_at_end,
	_after_digits_sign             // a sign right after the digits: with `short_exponent`, which no caller here sets, it starts an exponent, as in 15-3
};

enum
{
	k_max_read_digits = 25,             // one more than are used
	k_max_exponent = 5200,              // of ten: a number beyond it, with the digits after the point taken off, counts as infinite or 0.
	                                    // A larger exponent in the text is read as 5201
	k_number_underflow = 1,             // the results of __strgtold12; 0: none of these. A number whose exponent is within k_max_exponent, but
	                                    // which does not fit into the long form, becomes infinite or 0, and the result is still 0
	k_number_overflow = 2,
	k_no_number = 4
};

// The sign in a float, and in the high half of a double. It has an enum of its own, because it makes that unsigned for a compiler of today, and
// -k_max_exponent has to be negative.
enum { k_sign_of_result = 0x80000000 };

enum { _converted_well = 0, _converted_too_large = 1, _converted_too_small = 2 };   // the results of _ld12cvt

#define IS_DIGIT(c) IS_CLASS((unsigned char)(c), _DIGIT)
// Tell where a bit of a fraction is: in which long, and how far from its lowest bit.
#define IN_LONG(bit) ((bit) / 32)
#define SHIFT_IN_LONG(bit) (31 - (bit) % 32)

// Returns the state after the digits of a number, by the first character after them, `c`: a sign, the letter of an exponent, or the end.
// `p` is after `c`, and goes back by one if `c` is still to be looked at or is no part of the number.
__forceinline int after_digits(char c, const char *&p)
{
	switch (c)
	{
	case '+':
	case '-':
		p--;
		return _after_digits_sign;
	case 'D':
	case 'E':
	case 'd':
	case 'e':
		return _after_e;
	}
	p--;
	return _at_end;
}

// ---- reading

// Reads a decimal number, spaces in front of it, into the long form, and sets *end to the first character after it. Returns 0, or what
// is wrong: k_no_number (the number is 0 then), or k_number_overflow (infinite) or k_number_underflow (0) for an exponent of ten beyond
// k_max_exponent; _ld12cvt finds the numbers that are only too large or too small for a double or a float. If there is no number, *end is the
// character that does not fit, or the start of the text after a sign or a point without a digit.
//
// The callers here pass 0 for the last four parameters. If the text has no exponent, `scale` is added to it; if it has no point, the last
// `decimals` digits are after one; `short_exponent`: see _after_digits_sign; `keep_extra`: see __multtenpow12.
//
// Step 1 goes through the text, character by character: `state` says what may come next. Step 2 makes the number from the digits, and
// multiplies it by the power of ten that the point and the exponent ask for.
// @retail 0x328d85
extern "C" unsigned int __cdecl __strgtold12(s_long_double *number, const char **end, const char *text, int keep_extra,
	int scale, int decimals, int short_exponent)
{
	char digits[k_max_read_digits];
	char *digit = digits;
	s_long_double parsed;
	const char *p;
	const char *fallback;             // where the number ends if no digit follows a sign, a point or the letter of an exponent
	unsigned short sign = 0;
	int exponent_sign = 1;
	unsigned int digit_count = 0;
	int any_digits = 0;
	int has_point = 0;
	int has_exponent = 0;
	int exponent = 0;
	int shift = 0;                    // powers of ten, for digits after the point and for digits that were left out
	unsigned int result = 0;
	int overflow = 0, underflow = 0;
	int state = _at_start;
	unsigned short extra, stored_exponent;
	unsigned long low, high;
	char c;

	// step 1: the text. First the sign and the digits, then the exponent. Each round takes one character, or a row of digits, and `p` is
	// after it; it goes back by one if the next state has to see the character again, or if it is no part of the number. An exponent
	// counts only from its first digit on: until then `fallback` is where it begins, and there the number ends if none comes
	fallback = p = text;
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
				switch (c)             // beside the 0 this is after_digits, written out only for the compiler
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
				p = fallback;
			}
			break;

		// Each whole digit beyond the buffer adds a power of ten to the digits kept.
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
				state = after_digits(c, p);
			break;

		// Leading fractional zeros move the point without taking up space in the buffer.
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
			state = after_digits(c, p);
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
				p = fallback;
			}
			break;

		// The exponent letter needs a digit, possibly after a sign.
		case _after_e:
			fallback = p - 2;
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
					p = fallback;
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
				p = fallback;
			}
			break;

		case _in_exponent:
			{
				int value;
				has_exponent = 1;
				value = 0;
				// Once the exponent is out of range, skip the remaining digits to find the end of the number.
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

		// A sign alone can introduce the exponent if the caller allows the short form.
		case _after_digits_sign:
			if (short_exponent)
			{
				fallback = p - 1;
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
					p = fallback;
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

	// step 2: the number. First the digits: at most 24, the last one rounded, and without zeros at the end
	if (any_digits)
	{
		if (digit_count > k_max_read_digits - 1)          // the last digit goes, and the one in front of it is rounded
		{
			// as in the original the last digit that stays decides, not the one that is dropped: of more than 24 digits, the 24th can
			// come out one too high
			if (digits[k_max_read_digits - 2] >= 5)
				digits[k_max_read_digits - 2]++;
			digit_count = k_max_read_digits - 1;
			digit--;
			shift++;
		}
		if (digit_count > 0)
		{
			for (digit--; *digit == 0; digit--)           // zeros at the end count as powers of ten
			{
				digit_count--;
				shift++;
			}
			__mtold12(digits, digit_count, (u_long_double *)&parsed);
			// then the power of ten that it is multiplied by: the exponent, the digits after the point, those left out, and what the
			// caller gives: `scale` if the text has no exponent, `decimals` if it has no point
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
				stored_exponent = parsed.exponent;
			}
		}
		else
		{
			extra = 0;
			stored_exponent = 0;
			high = 0;
			low = 0;
		}
	}
	else
	{
		result = k_no_number;
		extra = 0;
		stored_exponent = 0;
		high = 0;
		low = 0;
	}
	// Set the magnitude to infinity or zero on a range error, then apply the sign even to zero.
	if (overflow)
	{
		stored_exponent = k_long_double_special;
		high = k_fraction_top_bit;
		low = 0;
		extra = 0;
		result = k_number_overflow;
	}
	else if (underflow)
	{
		result = k_number_underflow;
		extra = 0;
		stored_exponent = 0;
		high = 0;
		low = 0;
	}
	number->extra = extra;
	number->low = low;
	number->high = high;
	number->exponent = stored_exponent | sign;
	return result;
}

// ---- rounding to double and float

// Returns 1 if all bits of a fraction after bit number `bit` are 0, else 0.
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

// Adds one to a fraction at bit number `bit`. Returns the carry out of the highest bit, 1 or 0.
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

// Rounds a fraction to `precision` bits, to the nearest number. As in the original a number exactly in the middle of two goes down, not
// to the even one of them. The bit after the last one is not cleared, only those after that. Returns the carry out of the highest bit.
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

// Copies all three 32-bit words of the working fraction from source to destination.
// @retail 0x328af8
extern "C" void __cdecl _CopyMan(unsigned long *to, unsigned long *from)
{
	unsigned long *source = from, *target = to;
	for (int i = 0; i < k_fraction_longs; i++)
		*target++ = *source++;
}

// Returns 1 if a fraction is 0, else 0.
// @retail 0x328b13
extern "C" int __cdecl _IsZeroMan(unsigned long *fraction)
{
	for (int i = 0; i < k_fraction_longs; i++)
		if (fraction[i] != 0)
			return 0;
	return 1;
}

// Shifts the 96-bit fraction right by count bits, filling the high bits with zeros.
// @retail 0x328b2c
extern "C" void __cdecl _ShrMan(unsigned long *fraction, int count)
{
	int longs = count / 32;
	int bits = count % 32;
	unsigned long mask = ~(-1 << bits);
	unsigned long carry = 0;
	volatile unsigned long lost;  // volatile only for the compiler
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

// Rounds a number in the long form to a double or a float, as `format` says, and stores it in *to. Returns _converted_well,
// _converted_too_large (it has become infinite) or _converted_too_small (it has become denormal or 0).
// @retail 0x328ba7
extern "C" int __cdecl _ld12cvt(s_long_double *from, void *to, s_float_format *format)
{
	unsigned long fraction[k_fraction_longs], saved[k_fraction_longs];
	int exponent, result;
	unsigned long value;          // the exponent, then with sign and fraction: a float, or the high half of a double
	int sign;
	exponent = (from->exponent & k_long_double_special) - k_long_double_bias;
	sign = from->exponent & k_long_double_sign;
	fraction[0] = from->high;
	fraction[1] = from->low;
	fraction[2] = from->extra << 16;
	// 0, or a number that is denormal in the long form already, and so too small for the two others
	if (exponent == -k_long_double_bias)
	{
		value = 0;
		if (_IsZeroMan(fraction))
			result = _converted_well;
		else
		{
			memset(fraction, 0, sizeof(fraction));
			result = _converted_too_small;
		}
	}
	else
	{
		// rounded, a number can become the next power of two. Then: too small even for a denormal one, denormal, too large, or normal
		_CopyMan(saved, fraction);
		if (_RoundMan(fraction, format->precision))
			exponent++;
		if (exponent < format->min_exponent - format->precision)
		{
			memset(fraction, 0, sizeof(fraction));
			value = 0;
			result = _converted_too_small;
		}
		else if (exponent <= format->min_exponent)       // denormal: move the fraction down first, then round it
		{
			int shift_count = format->min_exponent - exponent;
			_CopyMan(fraction, saved);
			_ShrMan(fraction, shift_count);
			_RoundMan(fraction, format->precision);
			_ShrMan(fraction, format->exponent_bits + 1);
			value = 0;
			result = _converted_too_small;
		}
		else if (exponent >= format->max_exponent)
		{
			memset(fraction, 0, sizeof(fraction));
			fraction[0] |= k_fraction_top_bit;
			_ShrMan(fraction, format->exponent_bits);
			value = format->max_exponent + format->bias;
			result = _converted_too_large;
		}
		else
		{
			fraction[0] &= ~k_fraction_top_bit;          // is not stored: it is 1 in every normal number
			value = exponent + format->bias;
			_ShrMan(fraction, format->exponent_bits);
			result = _converted_well;
		}
	}
	// sign, exponent and fraction, from the highest bit down; a double has the rest of the fraction in its lower half
	value <<= 31 - format->exponent_bits;
	value |= sign ? k_sign_of_result : 0;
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

// Rounds an extended value to a double. Reports overflow for infinity and underflow for denormals or values lost to zero.
// @retail 0x328cff
extern "C" int __cdecl long_double_to_double(s_long_double *from, s_double_bits *to)
{
	return _ld12cvt(from, to, &g_double_format);
}

// Rounds an extended value to a float. Reports overflow for infinity and underflow for denormals or values lost to zero.
// @retail 0x328d15
extern "C" int __cdecl long_double_to_float(s_long_double *from, unsigned long *to)
{
	return _ld12cvt(from, to, &g_single_format);
}

// Reads a leading double. Only the final conversion reports range errors. No number or an earlier underflow gives 0 and success.
// @retail 0x328d2b
extern "C" int __cdecl text_to_double(s_double_bits *result, const char *text)
{
	s_long_double value;
	const char *end;
	__strgtold12(&value, &end, text, 0, 0, 0, 0);
	return long_double_to_double(&value, result);
}

// Reads a leading float. Only the final conversion reports range errors. No number or an earlier underflow gives 0 and success.
// @retail 0x328d58
extern "C" int __cdecl text_to_float(unsigned long *result, const char *text)
{
	s_long_double value;
	const char *end;
	__strgtold12(&value, &end, text, 0, 0, 0, 0);
	return long_double_to_float(&value, result);
}
