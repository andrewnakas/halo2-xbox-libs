// Text from floating point numbers, for printf. Begin with _cfltcvt; _fltout2 gets the decimal digits from $I10_OUTPUT.
// @flags /O1
#include "crt_float.h"
#include <ctype.h>

#pragma intrinsic(strlen, strcpy, memset)

extern "C"
{
	s_decimal *__cdecl _fltout2(s_double_bits, s_decimal *, char *digits);
	void __cdecl _fptostr(char *to, int count, s_decimal *);
	int __cdecl $I10_OUTPUT(s_long_double_10, int digits, unsigned int flags, s_float_text *);
}

enum
{
	k_max_printed_digits = 21,
	k_double_digits = 17,           // so many tell every double from its neighbours
	k_digits_are_decimals = 1
};

// ---- small helpers of printf

// Puts a decimal point behind the digits, in front of an exponent.
// @retail 0x327965
extern "C" void __cdecl _forcdecpt(char *text)
{
	char previous, c;
	if (tolower(*text) != 'e')
	{
		do
			text++;
		while (IS_CLASS(*text, _DIGIT));
	}
	previous = *text;
	*text++ = g_decimal_point;
	do
	{
		c = *text;
		*text = previous;
		previous = c;
	} while (*text++);
}

// Removes the zeros at the end of the decimals, and a decimal point that nothing follows.
// @retail 0x3279bd
extern "C" void __cdecl _cropzeros(char *text)
{
	char *end;
	while (*text && *text != g_decimal_point)
		text++;
	if (*text++)
	{
		while (*text && *text != 'e' && *text != 'E')
			text++;
		end = text--;
		while (*text == '0')
			text--;
		if (*text == g_decimal_point)
			text--;
		while ((*++text = *end++) != 0)
			;
	}
}

// 1 if the number is 0 or more, else 0.
// @retail 0x327a08
extern "C" int __cdecl _positive(double *value)
{
	return *value >= 0.0;
}

// Stores the number that a text stands for, as double or float.
// @retail 0x327a22
extern "C" void __cdecl _fassign(int is_double, char *to, char *text)
{
	if (is_double)
	{
		s_double_bits value;
		text_to_double(&value, text);
		*(s_double_bits *)to = value;
	}
	else
	{
		unsigned long value;
		text_to_float(&value, text);
		*(unsigned long *)to = value;
	}
}

// ---- the forms e, f and g

// Moves a text with its 0 up by `distance` characters.
// @retail 0x327a60
static void __cdecl shift_text(char *text, int distance)
{
	if (distance != 0)
		memmove(text + distance, text, strlen(text) + 1);
}

// Completes the digits in the buffer to d.ddde+ddd. `in_place`: they begin at the start of the buffer, with no room for the
// point yet.
// @retail 0x327a83
static char *__cdecl finish_exponent_form(char *buffer, int precision, int upper_case, s_decimal *number, char in_place)
{
	char *p;
	int exponent;
	if (in_place)
		shift_text(buffer + (number->sign == '-'), precision > 0);
	p = buffer;
	if (number->sign == '-')
		*p++ = '-';
	if (precision > 0)
	{
		*p = *(p + 1);
		*++p = g_decimal_point;
	}
	p = strcpy(p + precision + (in_place == 0), "e+000");
	if (upper_case)
		*p = 'E';
	p++;
	if (*number->digits != '0')
	{
		if ((exponent = number->exponent - 1) < 0)
		{
			exponent = -exponent;
			*p = '-';
		}
		p++;
		if (exponent >= 100)
		{
			*p += exponent / 100;
			exponent %= 100;
		}
		p++;
		if (exponent >= 10)
		{
			*p += exponent / 10;
			exponent %= 10;
		}
		*++p += exponent;
	}
	return buffer;
}

// A number as d.ddde+ddd with `precision` decimals. Returns the buffer.
// @retail 0x327b2c
extern "C" char *__cdecl _cftoe(s_double_bits *value, char *buffer, int precision, int upper_case)
{
	s_decimal number;
	char digits[24];
	_fltout2(*value, &number, digits);
	_fptostr(buffer + (number.sign == '-') + (precision > 0), precision + 1, &number);
	finish_exponent_form(buffer, precision, upper_case, &number, 0);
	return buffer;
}

// Completes the digits in the buffer to ddd.ddd, with zeros behind the point for small numbers. `in_place`: only the digits
// that there are, for %g.
// @retail 0x327b8a
static char *__cdecl finish_decimal_form(char *buffer, int precision, s_decimal *number, char in_place)
{
	char *p;
	int exponent = number->exponent - 1;
	if (in_place && exponent == precision)
	{
		p = buffer + exponent + (number->sign == '-');
		*p++ = '0';
		*p = 0;
	}
	p = buffer;
	if (number->sign == '-')
		*p++ = '-';
	if (number->exponent <= 0)
	{
		shift_text(p, 1);
		*p++ = '0';
	}
	else
		p += number->exponent;
	if (precision > 0)
	{
		shift_text(p, 1);
		*p++ = g_decimal_point;
		if ((exponent = number->exponent) < 0)
		{
			exponent = -exponent;
			if (in_place || precision >= exponent)
				precision = exponent;
			shift_text(p, precision);
			memset(p, '0', precision);
		}
	}
	return buffer;
}

// A number as ddd.ddd with `precision` decimals. Returns the buffer.
// @retail 0x327c31
extern "C" char *__cdecl _cftof(s_double_bits *value, char *buffer, int precision)
{
	s_decimal number;
	char digits[24];
	_fltout2(*value, &number, digits);
	_fptostr(buffer + (number.sign == '-'), number.exponent + precision, &number);
	finish_decimal_form(buffer, precision, &number, 0);
	return buffer;
}

// A number with `precision` digits in all: with an exponent if that is below -4 or not smaller than the precision, else
// without. Returns the buffer.
// @retail 0x327c83
extern "C" char *__cdecl _cftog(s_double_bits *value, char *buffer, int precision, int upper_case)
{
	s_decimal number;
	char digits[24];
	int magnitude;
	char *p;
	char grown;
	_fltout2(*value, &number, digits);
	magnitude = number.exponent - 1;
	p = buffer + (number.sign == '-');
	_fptostr(p, precision, &number);
	grown = magnitude < number.exponent - 1;
	magnitude = number.exponent - 1;
	if (magnitude < -4 || magnitude >= precision)
		return finish_exponent_form(buffer, precision, upper_case, &number, 1);
	if (grown)
	{
		while (*p++)
			;
		*(p - 2) = 0;
	}
	return finish_decimal_form(buffer, precision, &number, 1);
}

// A number as text, in the form of printf's letter e, f or g. Returns the buffer.
// @retail 0x327d10
extern "C" char *__cdecl _cfltcvt(s_double_bits *value, char *buffer, int format, int precision, int upper_case)
{
	if (format == 'e' || format == 'E')
		return _cftoe(value, buffer, precision, upper_case);
	if (format == 'f')
		return _cftof(value, buffer, precision);
	return _cftog(value, buffer, precision, upper_case);
}

// ---- the digits

// Copies `count` digits and rounds the last one. The first character is there for a carry: with one the exponent grows, without
// one the rest moves up. As in the original: the text of an infinite number is rounded too, since nobody looks at is_number;
// "%.2f" makes 1.#J of 1#INF.
// @retail 0x329249
extern "C" void __cdecl _fptostr(char *to, int count, s_decimal *number)
{
	char *p;
	char *digits = number->digits;
	*to = '0';
	p = to + 1;
	while (count > 0)
	{
		*p++ = *digits ? *digits++ : (int)'0';
		count--;
	}
	*p = 0;
	if (count >= 0 && *digits >= '5')
	{
		p--;
		while (*p == '9')
			*p-- = '0';
		++*p;
	}
	if (*to == '1')
		number->exponent++;
	else
		memmove(to, to + 1, strlen(to + 1) + 1);
}

// From double to 80 bits. Nothing is lost.
// @retail 0x3292c8
extern "C" void __cdecl __dtold(s_long_double_10 *to, s_double_bits *from)
{
	unsigned long high, low;
	unsigned long implied = 0x80000000;                 // the bit before the point, which a double does not store
	unsigned short exponent, stored;
	int sign;
	stored = (((unsigned short *)from)[3] >> 4) & k_double_special;
	sign = ((unsigned short *)from)[3] & k_long_double_sign;
	high = from->high & 0xfffff;
	low = from->low;
	switch (stored)
	{
	case k_double_special:
		exponent = k_long_double_special;
		break;
	case 0:
		if (high == 0 && low == 0)
		{
			to->high = 0;
			to->low = 0;
			to->exponent = 0;
			return;
		}
		exponent = stored + k_long_double_bias - k_double_bias + 1;
		implied = 0;
		break;
	default:
		exponent = stored + k_long_double_bias - k_double_bias;
		break;
	}
	to->high = implied | (high << 11) | (low >> 21);
	to->low = low << 11;
	while (!(to->high & 0x80000000))
	{
		to->high = (to->high << 1) | (to->low >> 31);
		to->low <<= 1;
		exponent--;
	}
	to->exponent = sign | exponent;
}

// The 17 decimal digits of a number, its sign and its exponent. Returns `number`; is_number is 0 for infinite ones and those
// that are no numbers, whose digits are a text such as "1#INF".
// @retail 0x329382
extern "C" s_decimal *__cdecl _fltout2(s_double_bits value, s_decimal *number, char *digits)
{
	s_long_double_10 wide;
	s_float_text text;
	__dtold(&wide, &value);
	number->is_number = $I10_OUTPUT(wide, k_double_digits, 0, &text);
	number->sign = text.sign;
	number->exponent = text.exponent;
	strcpy(digits, text.digits);
	number->digits = digits;
	return number;
}

// The digits of 0.
__forceinline int write_zero(s_float_text *out)
{
	out->digits[0] = '0';
	out->exponent = 0;
	out->sign = ' ';
	out->length = 1;
	out->digits[1] = 0;
	return 1;
}

// The decimal digits of a number of 80 bits: `digits` of them (21 at most), or with k_digits_are_decimals so many behind the
// decimal point; zeros at the end are left out. Returns 0 if it is infinite or no number, and gives a text such as "1#INF"
// then.
// @retail 0x329a30
extern "C" int __cdecl $I10_OUTPUT(s_long_double_10 value, int digits, unsigned int flags, s_float_text *out)
{
	unsigned char tenth[12] = { 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xfb, 0x3f };  // 0.1, as a u_long_double
	u_long_double number, copy;
	unsigned short sign, exponent;
	int result = 1;
	short power;
	int shift, i, n;
	char *p, round;
	exponent = value.exponent;
	sign = exponent & k_long_double_sign;
	exponent &= k_long_double_special;
	if (sign)
		out->sign = '-';
	else
		out->sign = ' ';
	if (exponent == 0 && value.high == 0 && value.low == 0)
		goto zero;
	if (exponent == k_long_double_special)
	{
		out->exponent = 1;
		if ((value.high != 0x80000000 || value.low != 0) && !(value.high & 0x40000000))
		{
			strcpy(out->digits, "1#SNAN");
			out->length = 6; result = 0;
		}
		else if (sign && value.high == 0xc0000000 && value.low == 0)
		{
			strcpy(out->digits, "1#IND");
			out->length = 5; result = 0;
		}
		else if (value.high == 0x80000000 && value.low == 0)
		{
			strcpy(out->digits, "1#INF");
			out->length = 5; result = 0;
		}
		else
		{
			strcpy(out->digits, "1#QNAN");
			out->length = 6; result = 0;
		}
	}
	else
	{
		// an estimate of the power of ten, from the exponent and the first bits: 0x4d10 / 65536 is the logarithm of 2
		power = (short)((int)(exponent * 0x4d10 + ((exponent >> 8) + (value.high >> 24) * 2) * 0x4d - 0x134312f4) >> 16);
		number.number.exponent = exponent;
		number.number.high = value.high;
		number.number.low = value.low;
		number.number.extra = 0;
		__multtenpow12(&number, -power, 1);
		if (number.number.exponent >= k_long_double_bias)
		{
			power++;
			__ld12mul(&number, (u_long_double *)tenth);
		}
		out->exponent = power;
		if (flags & k_digits_are_decimals)
		{
			digits += power;
			if (digits <= 0)
			{
zero:
				return write_zero(out);
			}
		}
		if (digits > k_max_printed_digits)
			digits = k_max_printed_digits;
		shift = number.number.exponent - (k_long_double_bias - 1);
		number.number.exponent = 0;
		for (i = 0; i < 8; i++)
			__shl_12(&number);
		if (shift < 0)
		{
			for (n = -shift & 0xff; n > 0; n--)
				__shr_12(&number);
		}
		p = out->digits;
		// each step multiplies by ten; the digit comes out in the highest byte
		for (i = digits + 1; i > 0; i--)
		{
			copy = number;
			__shl_12(&number);
			__shl_12(&number);
			__add_12(&number, &copy);
			__shl_12(&number);
			*p++ = number.bytes[11] + '0';
			number.bytes[11] = 0;
		}
		round = *--p;
		p--;
		if (round >= '5')
		{
			while (p >= out->digits && *p == '9')
				*p-- = '0';
			if (p < out->digits)
			{
				p++;
				out->exponent++;
			}
			++*p;
		}
		else
		{
			while (p >= out->digits && *p == '0')
				p--;
			if (p < out->digits)
				return write_zero(out);
		}
		out->length = (char)(p - (char *)out - 3);
		out->digits[out->length] = 0;
	}
	return result;
}
