// C runtime: arithmetic with numbers of 80 bits and more: sum, shifts, product, powers of ten, digits to number.
// @flags /O1
#include "crt_float.h"

#pragma auto_inline(off)

extern "C"
{
	int __cdecl __addl(unsigned long, unsigned long, unsigned long *);
	void __cdecl __add_12(u_long_double *, u_long_double *);
	void __cdecl __shl_12(u_long_double *);
	void __cdecl __shr_12(u_long_double *);
	void __cdecl __ld12mul(u_long_double *, u_long_double *);
	extern u_long_double data_462a00[];                 // powers of ten: 7 for each digit to the base of eight
	extern u_long_double data_462b60[];                 // the same for negative powers
}

// returns the carry
extern "C" int __cdecl __addl(unsigned long a, unsigned long b, unsigned long *sum)
{
	unsigned long result = a + b;
	int carry = 0;
	if (result < a || result < b)
		carry = 1;
	*sum = result;
	return carry;
}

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

extern "C" void __cdecl __shl_12(u_long_double *a)
{
	unsigned long carry0 = a->parts[0] >> 31;
	unsigned long carry1 = a->parts[1] >> 31;
	a->parts[0] <<= 1;
	a->parts[1] = (a->parts[1] << 1) | carry0;
	a->parts[2] = (a->parts[2] << 1) | carry1;
}

extern "C" void __cdecl __shr_12(u_long_double *a)
{
	unsigned long carry2 = a->parts[2] << 31;
	unsigned long carry1 = a->parts[1] << 31;
	a->parts[2] >>= 1;
	a->parts[1] = (a->parts[1] >> 1) | carry2;
	a->parts[0] = (a->parts[0] >> 1) | carry1;
}

extern "C" void __cdecl __mtold12(const char *digits, unsigned int count, u_long_double *number)
{
	u_long_double other;
	unsigned short exponent = 0x404e;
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
	while (!(number->parts[2] & 0x8000))
	{
		__shl_12(number);
		exponent--;
	}
	number->words[5] = exponent;
}

// a *= b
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
	sign = (exponent_a ^ exponent_b) & 0x8000;
	exponent_a &= 0x7fff;
	exponent_b &= 0x7fff;
	exponent = exponent_a + exponent_b;
	if (exponent_a >= 0x7fff || exponent_b >= 0x7fff || exponent > 0xbffd)
	{
		a->parts[2] = sign ? 0xffff8000 : 0x7fff8000;
		a->parts[1] = 0;
		a->parts[0] = 0;
		return;
	}
	if (exponent <= 0x3fbf)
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
	exponent -= 0x3ffe;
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
	if (exponent >= 0x7fff)
	{
		a->parts[2] = sign ? 0xffff8000 : 0x7fff8000;
		a->parts[1] = 0;
		a->parts[0] = 0;
		return;
	}
	a->words[0] = product.words[1];
	a->number.low = product.parts[1];
	a->number.high = product.parts[2];
	a->words[5] = exponent | sign;
}

extern "C" void __cdecl __multtenpow12(u_long_double *number, int power, unsigned int keep_extra)
{
	u_long_double *table = data_462a00 - 8;
	u_long_double rounded;
	if (power == 0)
		return;
	if (power < 0)
	{
		power = -power;
		table = data_462b60 - 8;
	}
	if (!keep_extra)
		number->words[0] = 0;
	while (power != 0)
	{
		u_long_double *factor;
		int digit;
		table += 7;
		digit = power & 7;
		power >>= 3;
		if (digit == 0)
			continue;
		factor = table + digit;
		if (factor->words[0] >= 0x8000)
		{
			rounded = *factor;
			rounded.number.low--;
			factor = &rounded;
		}
		__ld12mul(number, factor);
	}
}
