// C runtime: rounds the digits of a number to the wanted length, double to 80 bits, and double to digits.
// @flags /O1
#include "crt_lib.h"
#include "crt_float.h"

// @symbol _memmove 0x320890
#pragma intrinsic(strlen, strcpy)

struct s_decimal                  // what _fltout2 fills in
{
	int sign;                     // '-' or ' '
	int exponent;                 // the decimal point stands behind so many digits
	int is_number;
	char *digits;
};

extern "C"
{
	int __cdecl $I10_OUTPUT(s_long_double_10, int digits, unsigned int flags, s_float_text *);
	void __cdecl _amsg_exit(int);
}

// the first character of the result is there for a carry; without one, the rest moves up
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

extern "C" void __cdecl __dtold(s_long_double_10 *to, s_double_bits *from)
{
	unsigned long high, low;
	unsigned long implied = 0x80000000;
	unsigned short exponent, stored;
	int sign;
	stored = (((unsigned short *)from)[3] >> 4) & 0x7ff;
	sign = ((unsigned short *)from)[3] & 0x8000;
	high = from->high & 0xfffff;
	low = from->low;
	switch (stored)
	{
	case 0x7ff:
		exponent = 0x7fff;
		break;
	case 0:
		if (high == 0 && low == 0)
		{
			to->high = 0;
			to->low = 0;
			to->exponent = 0;
			return;
		}
		exponent = stored + 0x3c01;
		implied = 0;
		break;
	default:
		exponent = stored + 0x3c00;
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

extern "C" s_decimal *__cdecl _fltout2(s_double_bits value, s_decimal *number, char *digits)
{
	s_long_double_10 wide;
	s_float_text text;
	__dtold(&wide, &value);
	number->is_number = $I10_OUTPUT(wide, 17, 0, &text);
	number->sign = text.sign;
	number->exponent = text.exponent;
	strcpy(digits, text.digits);
	number->digits = digits;
	return number;
}

void __cdecl function_3293e7()
{
	_amsg_exit(2);
}
