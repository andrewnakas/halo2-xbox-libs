// C runtime: the decimal digits of a number of 80 bits.
// @flags /O1
#include "crt_lib.h"
#include "crt_float.h"

#pragma intrinsic(strcpy)

extern "C"
{
	void __cdecl __add_12(u_long_double *, u_long_double *);
	void __cdecl __shl_12(u_long_double *);
	void __cdecl __shr_12(u_long_double *);
	void __cdecl __ld12mul(u_long_double *, u_long_double *);
	void __cdecl __multtenpow12(u_long_double *, int power, unsigned int keep_extra);
}

enum { MAX_DIGITS = 21, DIGITS_ARE_DECIMALS = 1 };

__forceinline int write_zero(s_float_text *out)
{
	out->digits[0] = '0';
	out->exponent = 0;
	out->sign = ' ';
	out->length = 1;
	out->digits[1] = 0;
	return 1;
}

// `digits` of them, or so many behind the decimal point; returns 0 if this is no finite number
extern "C" int __cdecl $I10_OUTPUT(s_long_double_10 value, int digits, unsigned int flags, s_float_text *out)
{
	unsigned char tenth[12] = { 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xfb, 0x3f };
	u_long_double number, copy;
	unsigned short sign, exponent;
	int result = 1;
	short power;
	int shift, i, n;
	char *p, round;
	exponent = value.exponent;
	sign = exponent & 0x8000;
	exponent &= 0x7fff;
	if (sign)
		out->sign = '-';
	else
		out->sign = ' ';
	if (exponent == 0 && value.high == 0 && value.low == 0)
		goto zero;
	if (exponent == 0x7fff)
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
		// an estimate of the power of ten, from the exponent and the first bits
		power = (short)((int)(exponent * 0x4d10 + ((exponent >> 8) + (value.high >> 24) * 2) * 0x4d - 0x134312f4) >> 16);
		number.number.exponent = exponent;
		number.number.high = value.high;
		number.number.low = value.low;
		number.number.extra = 0;
		__multtenpow12(&number, -power, 1);
		if (number.number.exponent >= 0x3fff)
		{
			power++;
			__ld12mul(&number, (u_long_double *)tenth);
		}
		out->exponent = power;
		if (flags & DIGITS_ARE_DECIMALS)
		{
			digits += power;
			if (digits <= 0)
			{
zero:
				return write_zero(out);
			}
		}
		if (digits > MAX_DIGITS)
			digits = MAX_DIGITS;
		shift = number.number.exponent - 0x3ffe;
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
