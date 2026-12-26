// C runtime: reads a decimal number, as far as it goes, into the inner form of 80 bits and more.
// @flags /O1
#include "crt_lib.h"
#include "crt_float.h"
#include <ctype.h>

#define IS_CLASS(c, bits) (data_462388 > 1 ? _isctype(c, bits) : (data_462380[c] & (bits)))
#define IS_DIGIT(c) IS_CLASS((unsigned char)(c), _DIGIT)

extern "C"
{
	extern char data_46238c;                            // the decimal point
	void __cdecl __mtold12(const char *digits, unsigned int count, s_long_double *);
	void __cdecl __multtenpow12(s_long_double *, int exponent, unsigned int multiply);
}

enum number_state
{
	AT_START, AFTER_ZERO, AFTER_SIGN, IN_NUMBER, IN_DECIMALS, AFTER_POINT, AFTER_E, AFTER_E_SIGN, AFTER_E_ZERO,
	IN_EXPONENT, AT_END, AFTER_DIGITS_SIGN
};

enum
{
	MAX_DIGITS = 25,                  // the last one only rounds
	MAX_EXPONENT = 5200,
	NUMBER_UNDERFLOW = 1,
	NUMBER_OVERFLOW = 2,
	NO_NUMBER = 4
};

// scale: added to the exponent if the text has none; decimals: how many of the digits stand behind the point if the text
// has none; short_exponent: the sign alone starts an exponent
extern "C" unsigned int __cdecl __strgtold12(s_long_double *number, const char **end, const char *text, int multiply,
	int scale, int decimals, int short_exponent)
{
	char digits[MAX_DIGITS];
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
	int state = AT_START;
	unsigned short extra, top;
	unsigned long low, high;
	char c;

	start = p = text;
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
		p++;
	while (state != AT_END)
	{
		c = *p++;
		switch (state)
		{
		case AT_START:
			if (c >= '1' && c <= '9')
			{
				state = IN_NUMBER;
				p--;
			}
			else if (c == data_46238c)
				state = AFTER_POINT;
			else
			{
				switch (c)
				{
				case '+':
					state = AFTER_SIGN;
					sign = 0;
					break;
				case '-':
					state = AFTER_SIGN;
					sign = 0x8000;
					break;
				case '0':
					state = AFTER_ZERO;
					break;
				default:
					state = AT_END;
					p--;
					break;
				}
			}
			break;

		case AFTER_ZERO:
			any_digits = 1;
			if (c >= '1' && c <= '9')
			{
				state = IN_NUMBER;
				p--;
			}
			else if (c == data_46238c)
				state = IN_DECIMALS;
			else
			{
				switch (c)
				{
				case '+':
				case '-':
					p--;
					state = AFTER_DIGITS_SIGN;
					break;
				case '0':
					state = AFTER_ZERO;
					break;
				case 'D':
				case 'E':
				case 'd':
				case 'e':
					state = AFTER_E;
					break;
				default:
					state = AT_END;
					p--;
					break;
				}
			}
			break;

		case AFTER_SIGN:
			if (c >= '1' && c <= '9')
			{
				state = IN_NUMBER;
				p--;
			}
			else if (c == data_46238c)
				state = AFTER_POINT;
			else if (c == '0')
				state = AFTER_ZERO;
			else
			{
				state = AT_END;
				p = start;
			}
			break;

		case IN_NUMBER:
			any_digits = 1;
			for (; IS_DIGIT(c); c = *p++)
			{
				if (digit_count < MAX_DIGITS)
				{
					digit_count++;
					*digit++ = c - '0';
				}
				else
					shift++;
			}
			if (c == data_46238c)
				state = IN_DECIMALS;
			else
			{
				switch (c)
				{
				case '+':
				case '-':
					p--;
					state = AFTER_DIGITS_SIGN;
					break;
				case 'D':
				case 'E':
				case 'd':
				case 'e':
					state = AFTER_E;
					break;
				default:
					state = AT_END;
					p--;
					break;
				}
			}
			break;

		case IN_DECIMALS:
			any_digits = 1;
			has_point = 1;
			if (digit_count == 0)
			{
				for (; c == '0'; c = *p++)
					shift--;
			}
			for (; IS_DIGIT(c); c = *p++)
			{
				if (digit_count < MAX_DIGITS)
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
				state = AFTER_DIGITS_SIGN;
				break;
			case 'D':
			case 'E':
			case 'd':
			case 'e':
				state = AFTER_E;
				break;
			default:
				state = AT_END;
				p--;
				break;
			}
			break;

		case AFTER_POINT:
			has_point = 1;
			if (IS_DIGIT(c))
			{
				state = IN_DECIMALS;
				p--;
			}
			else
			{
				state = AT_END;
				p = start;
			}
			break;

		case AFTER_E:
			start = p - 2;
			if (c >= '1' && c <= '9')
			{
				state = IN_EXPONENT;
				p--;
			}
			else
			{
				switch (c)
				{
				case '+':
					state = AFTER_E_SIGN;
					break;
				case '-':
					state = AFTER_E_SIGN;
					exponent_sign = -1;
					break;
				case '0':
					state = AFTER_E_ZERO;
					break;
				default:
					state = AT_END;
					p = start;
					break;
				}
			}
			break;

		case AFTER_E_ZERO:
			has_exponent = 1;
			while (c == '0')
				c = *p++;
			if (c >= '1' && c <= '9')
			{
				state = IN_EXPONENT;
				p--;
			}
			else
			{
				state = AT_END;
				p--;
			}
			break;

		case AFTER_E_SIGN:
			if (c >= '1' && c <= '9')
			{
				state = IN_EXPONENT;
				p--;
			}
			else if (c == '0')
				state = AFTER_E_ZERO;
			else
			{
				state = AT_END;
				p = start;
			}
			break;

		case IN_EXPONENT:
			{
				int value;
				has_exponent = 1;
				value = 0;
				for (; IS_DIGIT(c); c = *p++)
				{
					value = value * 10 + (c - '0');
					if (value > MAX_EXPONENT)
					{
						value = MAX_EXPONENT + 1;
						break;
					}
				}
				exponent = value;
				while (IS_DIGIT(c))
					c = *p++;
				state = AT_END;
				p--;
			}
			break;

		case AFTER_DIGITS_SIGN:
			if (short_exponent)
			{
				start = p - 1;
				switch (c)
				{
				case '+':
					state = AFTER_E_SIGN;
					break;
				case '-':
					state = AFTER_E_SIGN;
					exponent_sign = -1;
					break;
				default:
					state = AT_END;
					p = start;
					break;
				}
			}
			else
			{
				state = AT_END;
				p--;
			}
			break;
		}
	}
	*end = p;

	if (any_digits)
	{
		if (digit_count > MAX_DIGITS - 1)
		{
			if (digits[MAX_DIGITS - 2] >= 5)
				digits[MAX_DIGITS - 2]++;
			digit_count = MAX_DIGITS - 1;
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
			__mtold12(digits, digit_count, &parsed);
			if (exponent_sign < 0)
				exponent = -exponent;
			exponent += shift;
			if (!has_exponent)
				exponent += scale;
			if (!has_point)
				exponent -= decimals;
			if (exponent > MAX_EXPONENT)
				overflow = 1;
			else if (exponent < -MAX_EXPONENT)
				underflow = 1;
			else
			{
				__multtenpow12(&parsed, exponent, multiply);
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
		result = NO_NUMBER;
		extra = 0;
		top = 0;
		high = 0;
		low = 0;
	}
	if (overflow)
	{
		top = 0x7fff;
		high = 0x80000000;
		low = 0;
		extra = 0;
		result = NUMBER_OVERFLOW;
	}
	else if (underflow)
	{
		result = NUMBER_UNDERFLOW;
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
