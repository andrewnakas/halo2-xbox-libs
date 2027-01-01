// Dot products of real and complex vectors. The 16-bit versions accumulate in 64 bits, or in 32 bits for the scaled versions.
// The C version of src/xvoice/vector_sum_products.asm. The game calls only sum_products_float.
//
// The order of addition matters for float rounding and for pairs of 16-bit products summed in 32 bits.
// Keep the same starting alignment as the original to reproduce that order.
// Pass positive counts to the original sum_products_float, sum_products_short and sum_products_short_scaled.
// For empty vectors these C routines start with a zero sum before scaling.

#include <stdint.h>
#include "signal.h"

typedef struct s_complex_short
{
	int16_t re, im;
} s_complex_short;

typedef struct s_complex_long
{
	int32_t re, im;
} s_complex_long;

typedef struct s_complex_int64
{
	int64_t re, im;
} s_complex_int64;

// ---- float ----

// Sums a[i] * b[i] in eight lanes. Leading terms before the first 16-byte boundary of a and trailing terms go to x[0].
// Each full block of 16 sends four products at a time to x, y, x, y. The last full block uses x, y, y, x.
// Stands for sum_products_float (0x365ee0).
void sum_products_float(const float *a, const float *b, int count, float *sum)
{
	float x[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, y[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int i, k;

	for (i = 0; i < count && (uintptr_t)(a + i) % 16 != 0; i++)
	{
		x[0] += a[i] * b[i];
	}
	for (; count - i >= 16; i += 16)
	{
		int is_last = count - i < 32;
		int next_x = i + (is_last ? 12 : 8), next_y = i + (is_last ? 8 : 12);

		for (k = 0; k < 4; k++)
		{
			x[k] += a[i + k] * b[i + k];
			y[k] += a[i + 4 + k] * b[i + 4 + k];
			x[k] += a[next_x + k] * b[next_x + k];
			y[k] += a[next_y + k] * b[next_y + k];
		}
	}
	for (k = 0; k < 4; k++)
	{
		x[k] += y[k];
	}
	for (; i < count; i++)
	{
		x[0] += a[i] * b[i];
	}
	*sum = (x[1] + x[3]) + (x[0] + x[2]);
}

// Sums complex products without conjugating either input. The first subscript separates even and odd indices.
// The second separates real-real from imaginary-imaginary products in re and the two cross products in im.
// When either vector lacks 16-byte alignment, the last unpaired element swaps the cross product lanes.
// Stands for sum_products_complex (0x366020).
void sum_products_complex(const s_complex *a, const s_complex *b, int count, s_complex *sum)
{
	float re[2][2] = { { 0.0f, 0.0f }, { 0.0f, 0.0f } }, im[2][2] = { { 0.0f, 0.0f }, { 0.0f, 0.0f } };
	int is_aligned = ((uintptr_t)a | (uintptr_t)b) % 16 == 0, i;

	for (i = 0; i < count; i++)
	{
		int is_exchanged = !is_aligned && i % 2 == 0 && i == count - 1;

		re[i % 2][0] += a[i].re * b[i].re;
		re[i % 2][1] += a[i].im * b[i].im;
		im[i % 2][is_exchanged] += a[i].re * b[i].im;
		im[i % 2][!is_exchanged] += a[i].im * b[i].re;
	}
	sum->re = (re[0][0] + re[1][0]) - (re[0][1] + re[1][1]);
	sum->im = (im[0][0] + im[1][0]) + (im[0][1] + im[1][1]);
}

// Sums real times complex products in four lanes over complete groups of eight. The tail goes to the first lane.
// The original also multiplies the saved second lane by zero on each tail step. This matters for infinity and NaN.
// Stands for sum_products_real_complex (0x366120).
void sum_products_real_complex(const float *a, const s_complex *b, int count, s_complex *sum)
{
	s_complex partial[4] = { { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f } }, second;
	int i;

	for (i = 0; i < count / 8 * 8; i++)
	{
		partial[i % 4] = complex_sum(partial[i % 4], complex_scaled(b[i], a[i]));
	}
	second = partial[1];
	partial[0] = complex_sum(partial[0], partial[2]);
	partial[1] = complex_sum(partial[1], partial[3]);
	for (; i < count; i++)
	{
		partial[0] = complex_sum(partial[0], complex_scaled(b[i], a[i]));
		partial[1] = complex_sum(partial[1], complex_scaled(second, 0.0f));
	}
	*sum = complex_sum(partial[0], partial[1]);
}

// ---- 16 bits, with a sum of 32 bits ----

// Returns the signed product as an unsigned word so subsequent sums wrap modulo 2^32.
static uint32_t product(int16_t a, int16_t b)
{
	return (uint32_t)((int32_t)a * b);
}

static int32_t limited_to_16_bits(int32_t value)
{
	return value > INT16_MAX ? INT16_MAX : value < INT16_MIN ? INT16_MIN : value;
}

// Divides by 2 to the power of `bits` and rounds down.
static int32_t shifted_down(int32_t value, int bits)
{
	if (bits > 31)
	{
		return value < 0 ? -1 : 0;
	}
	// Inverting twice makes the shift fill negative values with ones.
	return value >= 0 ? value >> bits : ~(~value >> bits);
}

// Scales a 32-bit sum by 2^(-scale) and clips to signed 16 bits. Positive scales divide with ties to even.
// The rounding bias can wrap. At scale 32 or higher the result is the sign extended from sum - 1, so zero gives -1.
// Negative scales clip before multiplying too. The signed 16-bit multiplier is -32768 at -15 and zero below -15.
static int32_t scaled_sum(uint32_t sum, int scale)
{
	int32_t value = (int32_t)sum;

	if (scale > 0)
	{
		// A half goes up only if the result would be odd without it.
		uint32_t less_than_half = scale < 32 ? ((uint32_t)1 << (scale - 1)) - 1 : UINT32_MAX;
		uint32_t is_odd = scale < 32 ? sum >> scale & 1 : 0;

		value = shifted_down((int32_t)(sum + less_than_half + is_odd), scale);
	}
	else if (scale < 0)
	{
		int32_t power = 0;

		if (scale >= -15)
		{
			power = scale == -15 ? INT16_MIN : 1 << -scale;
		}

		value = limited_to_16_bits(value) * power;
	}
	return limited_to_16_bits(value);
}

// Sums products of signed 16-bit inputs modulo 2^32, then scales and clips the result.
// Stands for sum_products_short_scaled (0x366230).
void sum_products_short_scaled(const int16_t *a, const int16_t *b, int count, int32_t *sum, int scale)
{
	uint32_t result = 0;
	int i;

	for (i = 0; i < count; i++)
	{
		result += product(a[i], b[i]);
	}
	*sum = scaled_sum(result, scale);
}

// Sums complex products modulo 2^32. Scale and clip the real and imaginary sums separately.
// Stands for sum_products_complex_short_scaled (0x366370).
void sum_products_complex_short_scaled(const s_complex_short *a, const s_complex_short *b, int count, s_complex_long *sum, int scale)
{
	uint32_t re = 0, im = 0;
	int i;

	for (i = 0; i < count; i++)
	{
		re += product(a[i].re, b[i].re) - product(a[i].im, b[i].im);
		im += product(a[i].re, b[i].im) + product(a[i].im, b[i].re);
	}
	sum->re = scaled_sum(re, scale);
	sum->im = scaled_sum(im, scale);
}

// Sums real times complex products modulo 2^32. Scale and clip each component separately.
// Stands for sum_products_real_complex_short_scaled (0x366480).
void sum_products_real_complex_short_scaled(const int16_t *a, const s_complex_short *b, int count, s_complex_long *sum, int scale)
{
	uint32_t re = 0, im = 0;
	int i;

	for (i = 0; i < count; i++)
	{
		re += product(a[i], b[i].re);
		im += product(a[i], b[i].im);
	}
	sum->re = scaled_sum(re, scale);
	sum->im = scaled_sum(im, scale);
}

// ---- 16 bits, with a sum of 64 bits ----

// These sums are exact but for one case, a mistake of the original: most products are added in pairs first, in 32 bits. If both are (-32768)^2, their
// sum 2^31 does not fit and becomes -2^31, so the result is 2^32 too small, or too large where the pair is subtracted.

// Gives a * b + c * d in 32 bits.
static int32_t pair_of_products(int16_t a, int16_t b, int16_t c, int16_t d)
{
	return (int32_t)(product(a, b) + product(c, d));
}

// Calculates the sum of the products. The elements in front of a multiple of 8 bytes in `a` and those behind the last 16 are added one by one.
// Stands for sum_products_short (0x366590).
void sum_products_short(const int16_t *a, const int16_t *b, int count, int64_t *sum)
{
	int64_t result = 0;
	int i, end;

	for (i = 0; i < count && (uintptr_t)(a + i) % 8 != 0; i++)
	{
		result += (int32_t)a[i] * b[i];
	}
	for (end = i + (count - i) / 16 * 16; i < end; i += 2)
	{
		result += pair_of_products(a[i], b[i], a[i + 1], b[i + 1]);
	}
	for (; i < count; i++)
	{
		result += (int32_t)a[i] * b[i];
	}
	*sum = result;
}

// Sums real times complex products in 64 bits. Pair terms in complete groups of four, then add the tail individually.
// Stands for sum_products_real_complex_short (0x366680).
void sum_products_real_complex_short(const int16_t *a, const s_complex_short *b, int count, s_complex_int64 *sum)
{
	s_complex_int64 result = { 0, 0 };
	int i;

	for (i = 0; i < count / 4 * 4; i += 2)
	{
		result.re += pair_of_products(a[i], b[i].re, a[i + 1], b[i + 1].re);
		result.im += pair_of_products(a[i], b[i].im, a[i + 1], b[i + 1].im);
	}
	for (; i < count; i++)
	{
		result.re += (int32_t)a[i] * b[i].re;
		result.im += (int32_t)a[i] * b[i].im;
	}
	*sum = result;
}

// Sums complex products in 64 bits. Pair like terms across adjacent elements. Add an unpaired final element directly.
// Stands for sum_products_complex_short (0x366780).
void sum_products_complex_short(const s_complex_short *a, const s_complex_short *b, int count, s_complex_int64 *sum)
{
	s_complex_int64 result = { 0, 0 };
	int i;

	for (i = 0; i < count / 2 * 2; i += 2)
	{
		result.re += pair_of_products(a[i].re, b[i].re, a[i + 1].re, b[i + 1].re);
		result.re -= pair_of_products(a[i].im, b[i].im, a[i + 1].im, b[i + 1].im);
		result.im += pair_of_products(a[i].re, b[i].im, a[i + 1].re, b[i + 1].im);
		result.im += pair_of_products(a[i].im, b[i].re, a[i + 1].im, b[i + 1].re);
	}
	if (i < count)
	{
		result.re += (int64_t)((int32_t)a[i].re * b[i].re) - (int32_t)a[i].im * b[i].im;
		result.im += (int64_t)((int32_t)a[i].re * b[i].im) + (int32_t)a[i].im * b[i].re;
	}
	*sum = result;
}
