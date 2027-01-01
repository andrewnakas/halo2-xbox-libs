// Text from floating point numbers, for printf. Begin with _cfltcvt. It gets the decimal digits with _fltout2, whose work is done in
// $I10_OUTPUT, at the end. (_fassign, among the small helpers, is for scanf.) The words are explained in crt_float.h.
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
	k_double_digits = 17,           // this many tell every double from its neighbors
	k_digits_are_decimals = 1,
	k_digits_room = 24,             // characters that _fltout2 gets for the digits

	// for the estimate of a power of ten, in units of 1/65536
	k_log_of_2 = 0x4d10,            // the decimal logarithm of 2: ten to this power is 2
	k_log_of_2_rest = 0x4d,         // what k_log_of_2 lacks, in 1/256 of a unit
	k_estimate_offset = 0x134312f4  // takes off k_long_double_bias, and makes the estimate right or one too low; never too high for a double
};

// ---- small helpers of printf and scanf, reached through the pointers of install_float_conversions

// Puts a decimal point after the digits of a text, in front of an exponent.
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

// Removes the zeros at the end of the decimals from a text, and a decimal point that has nothing after it then.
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

// Returns 1 if the number is 0 or more, else 0.
// @retail 0x327a08
extern "C" int __cdecl _positive(double *value)
{
	return *value >= 0.0;
}

// Stores the number at the start of a text in *to, as a double, or as a float if `is_double` is 0.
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

// Makes d.ddde+ddd from the digits in the buffer: adds the sign, the point and the exponent. Returns the buffer. The caller has left room
// for a minus sign. For %e it has left room for the point too, and `precision` is the number of decimals. For %g `in_place` is not 0:
// there is no room for the point yet, and `precision` counts all digits.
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
	// the digits of the exponent are added to these zeros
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

// Prints a number as d.ddde+ddd with `precision` decimals, or with E if `upper_case` is not 0. Returns the buffer.
// @retail 0x327b2c
extern "C" char *__cdecl _cftoe(s_double_bits *value, char *buffer, int precision, int upper_case)
{
	s_decimal number;
	char digits[k_digits_room];
	_fltout2(*value, &number, digits);
	_fptostr(buffer + (number.sign == '-') + (precision > 0), precision + 1, &number);
	finish_exponent_form(buffer, precision, upper_case, &number, 0);
	return buffer;
}

// Makes ddd.ddd from the digits in the buffer: adds the sign, the point, and for a number below 1 the zeros in front of the digits.
// Returns the buffer. The caller has left room for a minus sign. For %f `precision` is the number of decimals. For %g `in_place` is not
// 0: `precision` counts all digits, and there are as many zeros as it takes.
// @retail 0x327b8a
static char *__cdecl finish_decimal_form(char *buffer, int precision, s_decimal *number, char in_place)
{
	char *p;
	int exponent = number->exponent - 1;
	if (in_place && exponent == precision)             // never: _cftog takes the other form then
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
			// the zeros behind the point, but not more than there are decimals
			int zeros = -exponent;
			if (in_place || precision >= zeros)
				precision = zeros;
			shift_text(p, precision);
			memset(p, '0', precision);
		}
	}
	return buffer;
}

// Prints a number as ddd.ddd with `precision` decimals. Returns the buffer.
// @retail 0x327c31
extern "C" char *__cdecl _cftof(s_double_bits *value, char *buffer, int precision)
{
	s_decimal number;
	char digits[k_digits_room];
	_fltout2(*value, &number, digits);
	_fptostr(buffer + (number.sign == '-'), number.exponent + precision, &number);
	finish_decimal_form(buffer, precision, &number, 0);
	return buffer;
}

// Prints a number with `precision` digits in all: as d.ddde+ddd if the exponent in that form, after rounding, is below -4 or not smaller
// than the precision, else as ddd.ddd. That exponent is one less than number.exponent. Returns the buffer.
// @retail 0x327c83
extern "C" char *__cdecl _cftog(s_double_bits *value, char *buffer, int precision, int upper_case)
{
	s_decimal number;
	char digits[k_digits_room];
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
	if (grown)                    // rounding has made one digit more, as from 9.99 to 10.0: drop the last one
	{
		while (*p++)
			;
		*(p - 2) = 0;
	}
	return finish_decimal_form(buffer, precision, &number, 1);
}

// Prints a double into a buffer in the form that `format`, a letter of printf, asks for: e, f, or for any other letter g. Returns the
// buffer.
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

// Copies `count` digits of a number and rounds the last one; if there are fewer, zeros follow. In front of them is a 0 for a carry. If
// that becomes 1 the exponent grows by one; else the digits move one to the front. With a `count` of 0 only the carry can come out, and
// with one below 0 the text is empty. As in the original the text of an infinite number is rounded like digits, since nothing looks at
// is_number: "%.2f" makes 1.#J of 1#INF.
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

// Turns a double into a number of 80 bits. No bit of the fraction is lost. As in the original -0.0 becomes 0, so that printf
// shows it without a minus.
// @retail 0x3292c8
extern "C" void __cdecl __dtold(s_long_double_10 *to, s_double_bits *from)
{
	unsigned long high, low;
	unsigned long implied = k_fraction_top_bit;         // a double does not store this bit, because it is 1 in every normal number
	unsigned short exponent, stored;
	int sign;
	stored = (TOP_WORD(*from) >> k_double_exponent_shift) & k_double_special;
	sign = TOP_WORD(*from) & k_long_double_sign;
	high = from->high & k_double_high_fraction;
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
		exponent = stored + k_long_double_bias - k_double_bias + 1;       // a denormal number: the loop below makes it a normal one
		implied = 0;
		break;
	default:
		exponent = stored + k_long_double_bias - k_double_bias;
		break;
	}
	// the fraction moves up to the highest bits: it has 11 bits fewer than there is room for
	to->high = implied | (high << 11) | (low >> 21);
	to->low = low << 11;
	while (!(to->high & k_fraction_top_bit))
	{
		to->high = (to->high << 1) | (to->low >> 31);
		to->low <<= 1;
		exponent--;
	}
	to->exponent = sign | exponent;
}

// Finds up to 17 decimal digits of a double, its sign and its exponent. `digits` is memory for them, to which number->digits points
// afterward. Returns `number`. For an infinite number or a NaN is_number is 0, and the digits are a text such as "1#INF".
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

// Stores the digits of 0. Returns 1.
__forceinline int write_zero(s_float_text *out)
{
	out->digits[0] = '0';
	out->exponent = 0;
	out->sign = ' ';
	out->length = 1;
	out->digits[1] = 0;
	return 1;
}

// Finds the decimal digits of a number of 80 bits: `digits` of them, or with k_digits_are_decimals in `flags` that many after the decimal
// point, but never more than 21. Zeros at the end are left out. Returns 1. For an infinite number or a NaN returns 0 and gives a text
// such as "1#INF".
//
// The number is multiplied by the power of ten that brings it below 1. Then each multiplication by ten moves the next digit in front of
// the point. One digit more than asked for is made, to round the last one. If k_digits_are_decimals leaves no digit in front of the wanted
// decimal places or among them, the result is 0, without rounding.
// @retail 0x329a30
extern "C" int __cdecl $I10_OUTPUT(s_long_double_10 value, int digits, unsigned int flags, s_float_text *out)
{
	unsigned char tenth[12] = { 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xfb, 0x3f };  // 0.1 in the long form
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
	bool is_zero = false;                                   // the text is that of 0
	if (exponent == 0 && value.high == 0 && value.low == 0)
		is_zero = true;
	else if (exponent == k_long_double_special)
	{
		// no number, or an infinite one
		out->exponent = 1;
		if ((value.high != k_fraction_top_bit || value.low != 0) && !(value.high & k_fraction_quiet_bit))
		{
			strcpy(out->digits, "1#SNAN");
			out->length = 6;
			result = 0;
		}
		else if (sign && value.high == (k_fraction_top_bit | k_fraction_quiet_bit) && value.low == 0)
		{
			strcpy(out->digits, "1#IND");
			out->length = 5;
			result = 0;
		}
		else if (value.high == k_fraction_top_bit && value.low == 0)
		{
			strcpy(out->digits, "1#INF");
			out->length = 5;
			result = 0;
		}
		else
		{
			strcpy(out->digits, "1#QNAN");
			out->length = 6;
			result = 0;
			goto done;                                      // the end comes anyway: a jump only for the compiler (docs/STEERED.md)
		}
	}
	else
	{
		// an estimate of the power of ten: the power of two times the logarithm of 2. A fraction 1.xxx counts as that much of a power of
		// two; its first 8 bits are enough
		power = (short)((int)(exponent * k_log_of_2 + ((exponent >> 8) + (value.high >> 24) * 2) * k_log_of_2_rest - k_estimate_offset) >> 16);
		number.number.exponent = exponent;
		number.number.high = value.high;
		number.number.low = value.low;
		number.number.extra = 0;
		__multtenpow12(&number, -power, 1);
		if (number.number.exponent >= k_long_double_bias)       // 1 or more: the estimate was one too low
		{
			power++;
			__ld12mul(&number, (u_long_double *)tenth);
		}
		out->exponent = power;
		if (flags & k_digits_are_decimals)
		{
			digits += power;
			if (digits <= 0)
				is_zero = true;
		}
	}
	if (is_zero)
		return write_zero(out);
	if (result)
	{
		if (digits > k_max_printed_digits)
			digits = k_max_printed_digits;
		// The exponent is taken out and its place used for the digits: the fraction moves up until the point is below the highest byte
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
		for (i = digits + 1; i > 0; i--)
		{
			times_ten(&number, &copy);
			*p++ = number.bytes[11] + '0';
			number.bytes[11] = 0;
		}
		// rounds the last digit; then the zeros at the end go
		round = *--p;                                           // the digit too many
		p--;
		if (round >= '5')
		{
			while (p >= out->digits && *p == '9')
				*p-- = '0';
			if (p < out->digits)                                // all were 9: a single 1 is left, and the exponent grows by one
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
		out->length = (char)(p - out->digits + 1);
		out->digits[out->length] = 0;
	}
done:               // A quiet NaN already has its spelling and skips the decimal conversion.
	return result;
}
