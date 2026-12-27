// Arithmetic with floating point numbers of 80 bits and 16 more of the fraction: sum, shifts, product, powers of ten, and
// digits to number. Used in both directions between number and text.
// @flags /O1
#include "crt_float.h"

#pragma auto_inline(off)

enum
{
	k_powers_per_digit = 7,         // the power is taken in digits of three bits; a table has the values 1..7 of each
	k_infinite_top = 0x7fff8000,    // the highest long of infinity
	k_minus_infinite_top = 0xffff8000
};

// Adds two longs. Returns the carry.
// @retail 0x3295f0
extern "C" int __cdecl __addl(unsigned long a, unsigned long b, unsigned long *sum)
{
	unsigned long result = a + b;
	int carry = 0;
	if (result < a || result < b)
		carry = 1;
	*sum = result;
	return carry;
}

// a += b over all 96 bits.
// @retail 0x329611
extern "C" void __cdecl __add_12(u_long_double *a, u_long_double *b)
{
	if (__addl(a->parts[0], b->parts[0], &a->parts[0]))
	{
		if (__addl(a->parts[1], 1, &a->parts[1]))
			a->parts[2]++;
	}
	if (__addl(a->parts[1], b->parts[1], &a->parts[1]))
		a->parts[2]++;
	__addl(a->parts[2], b->parts[2], &a->parts[2]);
}

// Shifts all 96 bits to the left by one.
// @retail 0x32966f
extern "C" void __cdecl __shl_12(u_long_double *a)
{
	unsigned long carry0 = a->parts[0] >> 31;
	unsigned long carry1 = a->parts[1] >> 31;
	a->parts[0] <<= 1;
	a->parts[1] = (a->parts[1] << 1) | carry0;
	a->parts[2] = (a->parts[2] << 1) | carry1;
}

// Shifts all 96 bits to the right by one.
// @retail 0x32969d
extern "C" void __cdecl __shr_12(u_long_double *a)
{
	unsigned long carry2 = a->parts[2] << 31;
	unsigned long carry1 = a->parts[1] << 31;
	a->parts[2] >>= 1;
	a->parts[1] = (a->parts[1] >> 1) | carry2;
	a->parts[0] = (a->parts[0] >> 1) | carry1;
}

// Turns decimal digits (0..9, not characters) into a number. They must not all be zero.
// @retail 0x3296ca
extern "C" void __cdecl __mtold12(const char *digits, unsigned int count, u_long_double *number)
{
	u_long_double other;
	unsigned short exponent = k_long_double_bias + 79;      // the number is counted in units of the lowest of 80 bits
	number->parts[0] = 0;
	number->parts[1] = 0;
	number->parts[2] = 0;
	for (; count > 0; count--, digits++)
	{
		other = *number;
		__shl_12(number);
		__shl_12(number);
		__add_12(number, &other);
		__shl_12(number);
		other.parts[0] = *digits;
		other.parts[1] = 0;
		other.parts[2] = 0;
		__add_12(number, &other);
	}
	while (number->parts[2] == 0)
	{
		number->parts[2] = number->parts[1] >> 16;
		number->parts[1] = (number->parts[0] >> 16) | (number->parts[1] << 16);
		number->parts[0] <<= 16;
		exponent -= 16;
	}
	while (!(number->parts[2] & 0x8000))                // until the highest bit of the 80 is set
	{
		__shl_12(number);
		exponent--;
	}
	number->words[5] = exponent;
}

// a *= b, rounded to 80 bits. What is too large becomes infinite, what is too small 0.
// @retail 0x329798
extern "C" void __cdecl __ld12mul(u_long_double *a, u_long_double *b)
{
	u_long_double product;
	int lost = 0;                 // bits that were shifted out
	int i, j, left;
	unsigned short exponent_a, exponent_b, sign, exponent;
	unsigned int count;
	unsigned char *p;
	product.parts[0] = 0;
	product.parts[1] = 0;
	product.parts[2] = 0;
	exponent_a = a->words[5];
	exponent_b = b->words[5];
	sign = (exponent_a ^ exponent_b) & k_long_double_sign;
	exponent_a &= k_long_double_special;
	exponent_b &= k_long_double_special;
	exponent = exponent_a + exponent_b;
	if (exponent_a >= k_long_double_special || exponent_b >= k_long_double_special || exponent > k_long_double_special + k_long_double_bias - 1)
	{
		a->parts[2] = sign ? k_minus_infinite_top : k_infinite_top;
		a->parts[1] = 0;
		a->parts[0] = 0;
		return;
	}
	if (exponent <= k_long_double_bias - 64)           // below that no bit is left
	{
		a->parts[2] = 0;
		a->parts[1] = 0;
		a->parts[0] = 0;
		return;
	}
	if (exponent_a == 0)
	{
		exponent++;
		if ((a->parts[2] & 0x7fffffff) == 0 && a->parts[1] == 0 && a->parts[0] == 0)
		{
			a->words[5] = 0;
			return;
		}
	}
	if (exponent_b == 0)
	{
		exponent++;
		if ((b->parts[2] & 0x7fffffff) == 0 && b->parts[1] == 0 && b->parts[0] == 0)
		{
			a->parts[2] = 0;
			a->parts[1] = 0;
			a->parts[0] = 0;
			return;
		}
	}
	i = 0;
	p = &product.bytes[4];
	for (left = 5; left > 0; left--)
	{
		int x = i << 1;
		int y = 8;
		for (j = left; j > 0; j--)
		{
			unsigned long part = (unsigned long)*(unsigned short *)&a->bytes[x] * (unsigned long)*(unsigned short *)&b->bytes[y];
			if (__addl(*(volatile unsigned long *)(p - 4), part, (unsigned long *)(p - 4)))
				++*(unsigned short *)p;
			x += 2;
			y -= 2;
		}
		p += 2;
		i++;
	}
	exponent -= k_long_double_bias - 1;
	while ((short)exponent > 0 && !(product.parts[2] & 0x80000000))
	{
		__shl_12(&product);
		exponent--;
	}
	if ((short)exponent <= 0)
	{
		exponent--;
		if ((short)exponent < 0)
		{
			count = (unsigned short)-exponent;
			exponent += count;
			do
			{
				if (product.bytes[0] & 1)
					lost++;
				__shr_12(&product);
			} while (--count);
			if (lost)
				product.words[0] |= 1;
		}
	}
	// the lowest 16 bits decide; from the middle to the even number
	bool round_up = product.words[0] > 0x8000 || (product.parts[0] & 0x1ffff) == 0x18000;
	if (round_up)
	{
		if (product.number.low == 0xffffffff)
		{
			product.number.low = 0;
			if (product.number.high == 0xffffffff)
			{
				product.number.high = 0;
				if (product.number.exponent == 0xffff)
				{
					product.number.exponent = 0x8000;
					exponent++;
				}
				else
					product.number.exponent++;
			}
			else
				product.number.high++;
		}
		else
			product.number.low++;
	}
	if (exponent >= k_long_double_special)
	{
		a->parts[2] = sign ? k_minus_infinite_top : k_infinite_top;
		a->parts[1] = 0;
		a->parts[0] = 0;
		return;
	}
	a->words[0] = product.words[1];
	a->number.low = product.parts[1];
	a->number.high = product.parts[2];
	a->words[5] = exponent | sign;
}

// Multiplies a number by a power of ten. Without `keep_extra` it is cut to 64 bits first.
// @retail 0x3299ba
extern "C" void __cdecl __multtenpow12(u_long_double *number, int power, unsigned int keep_extra)
{
	u_long_double *table = g_powers_of_ten - 8;         // so that table + digit is right after the first step
	u_long_double rounded;
	if (power == 0)
		return;
	if (power < 0)
	{
		power = -power;
		table = g_negative_powers_of_ten - 8;
	}
	if (!keep_extra)
		number->words[0] = 0;
	while (power != 0)
	{
		u_long_double *factor;
		int digit;
		table += k_powers_per_digit;
		digit = power & 7;
		power >>= 3;
		if (digit == 0)
			continue;
		factor = table + digit;
		if (factor->words[0] >= 0x8000)
		{
			// the table was rounded up here: take one off, so that number and extra bits fit together
			rounded = *factor;
			rounded.number.low--;
			factor = &rounded;
		}
		__ld12mul(number, factor);
	}
}
