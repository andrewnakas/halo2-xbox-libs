// Arithmetic with numbers in the long form of crt_float.h, for both directions between number and text. Begin with __mtold12, which makes
// a number from decimal digits, and __multtenpow12, which multiplies one by a power of ten. The functions in front of them add and shift
// all 96 bits as one whole number.
// @flags /O1
#include "crt_float.h"

enum
{
	k_powers_per_digit = 7,         // the tables have seven numbers for each digit of the power, see __multtenpow12

	// __ld12mul rounds away the lowest 16 bits of a product
	k_rounding_middle = 0x8000,     // these 16 bits, exactly in the middle between two numbers
	k_rounding_mask = 0x1ffff,      // they and the lowest bit that stays
	k_rounding_middle_odd = 0x18000 // in the middle, and the number that stays is odd
};
enum                              // the highest long of an infinite number: exponent and first bits of the fraction
{
	k_infinite_top = 0x7fff8000,
	k_minus_infinite_top = 0xffff8000
};

// Stores a + b in *sum. Returns the carry, 1 or 0.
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

// Adds b to a, over all 96 bits. A carry out of the highest one is lost.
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

// Turns `count` decimal digits (numbers, not characters) into a number in the long form. There may be 24 of them, which fit in the 80 bits
// of the fraction. The last one can be 10, because __strgtold12 rounds it up without a carry. They must not all be zero, or the function
// does not come back.
// @retail 0x3296ca
extern "C" void __cdecl __mtold12(const char *digits, unsigned int count, u_long_double *number)
{
	u_long_double other;
	unsigned short exponent = k_long_double_bias + 79;      // of a whole number in the 80 bits of the fraction, before it is moved up
	number->parts[0] = 0;
	number->parts[1] = 0;
	number->parts[2] = 0;
	for (; count > 0; count--, digits++)               // ten times the number, plus the digit
	{
		times_ten(number, &other);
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

// Multiplies a by b, with a fraction rounded to 80 bits. A result that is too large becomes infinite, one that is too small 0.
//
// Both fractions are taken as five words of 16 bits. A word of a is multiplied with one of b, and the product is added at its place in
// `product`, whose 96 bits are all fraction. Of the 25 pairs only 15 count. The product of the others would begin below these 96 bits: it
// is left out, though its upper half or a carry from it could still change how the result is rounded.
// The outer loop goes from the lowest place up. There five pairs meet: the lowest word of a with the highest of b, and so on; at each
// place above it is one pair less.
// @retail 0x329798
extern "C" void __cdecl __ld12mul(u_long_double *a, u_long_double *b)
{
	u_long_double product;
	int lost = 0;                 // bits that were 1 and were shifted out
	int first_word, j, pairs;
	unsigned short exponent_a, exponent_b, sign, exponent;
	unsigned int count;
	unsigned char *carry_word;    // the place in `product` after that of the four bytes being added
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
	// so small that none of the upper 64 bits would be left. The 16 below them are not counted, but no float or double could hold
	// such a number
	if (exponent <= k_long_double_bias - 64)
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
	// The five passes add 5, 4, 3, 2 and 1 products. Each pass starts one 16-bit word higher in product.
	first_word = 0;               // of a
	carry_word = &product.bytes[4];
	for (pairs = 5; pairs > 0; pairs--)
	{
		int a_byte = first_word << 1;
		int b_byte = 8;           // Start at the high word of b's fraction. Walk down b as we walk up a.
		for (j = pairs; j > 0; j--)
		{
			unsigned long part = (unsigned long)*(unsigned short *)&a->bytes[a_byte] * (unsigned long)*(unsigned short *)&b->bytes[b_byte];
			if (__addl(*(volatile unsigned long *)(carry_word - 4), part, (unsigned long *)(carry_word - 4)))
				++*(unsigned short *)carry_word;
			a_byte += 2;
			b_byte -= 2;
		}
		carry_word += 2;
		first_word++;
	}
	// move the product until its highest bit is 1; or down, if the exponent is too small to be stored
	exponent -= k_long_double_bias - 1;
	while ((short)exponent > 0 && !(product.parts[2] & k_fraction_top_bit))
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
				product.words[0] |= 1;               // for the rounding: not exactly in the middle
		}
	}
	// Round the upper 80 bits using product.words[0], with ties going to even. A carry can reach product.number.exponent,
	// which still holds the top 16 fraction bits. If those overflow, the fraction becomes 1.0 and the separate exponent
	// increases by one.
	bool round_up = product.words[0] > k_rounding_middle || (product.parts[0] & k_rounding_mask) == k_rounding_middle_odd;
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
	a->words[0] = product.words[1];          // Discard word 0. Words 1 through 5 become the fraction in a.
	a->number.low = product.parts[1];
	a->number.high = product.parts[2];
	a->words[5] = exponent | sign;            // Only now does the high word hold the exponent and sign.
}

// Multiplies a number in the long form by 10 to the power of `power`. If `keep_extra` is 0, its fraction is cut to 64 bits first; but with
// power 0 nothing at all happens.
//
// The power is taken as a number in base 8, from the lowest digit on. For each digit a table has the seven numbers that the values 1..7
// stand for: 10 to the powers 1..7, then 8, 16, .. 56, then 64, .. 448, then 512, .. 3584, and at last only 4096. The absolute value of
// the power must be below 8192, which is not checked. There is one table for powers above 0 and one for those below.
// @retail 0x3299ba
extern "C" void __cdecl __multtenpow12(u_long_double *number, int power, unsigned int keep_extra)
{
	// Eight places in front, so that table + digit is right after the first step. As in the original the pointer lies outside of the table
	// until then, here and below; that does no harm, because nothing is read there.
	u_long_double *table = g_powers_of_ten - 8;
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
			// the 64 bits of the table are rounded up here, although the 16 below them are there too: take one off
			rounded = *factor;
			rounded.number.low--;
			factor = &rounded;
		}
		__ld12mul(number, factor);
	}
}
