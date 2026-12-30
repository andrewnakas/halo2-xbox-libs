// Sums of the products of two vectors: two real ones, two complex ones, or a real and a complex one.
//
// The C version of src/xvoice/vector_sum_products.asm. There are three groups: float; elements of 16 bits with a sum of 64 bits (short); and
// elements of 16 bits with a sum of 32 bits, which is `scaled` at the end. This program calls only sum_products_float. Without elements the sum is
// 0, before it is scaled. (With a count of 0 three functions of the original multiply an element or two all the same: sum_products_float if `a` is at
// no multiple of 16 bytes, sum_products_short and sum_products_short_scaled if it is at no multiple of 8.)
//
// The original adds several products at the same time. That shows in a result: floats are rounded after each addition, so their order counts, and two
// products of shorts may be too large together. So these functions add in the same order; where it depends on the address of a vector, it does here.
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

// Calculates the sum of a[i] * b[i]. There are eight partial sums, x[0] to x[3] and y[0] to y[3]. x[0] gets the elements in front of a multiple of 16
// bytes in `a`, and those behind the last 16. In between, of 16 elements the first four go to x, the next four to y, then x and y again; but at the
// end of the last 16 it is y and x.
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
		int is_last = count - i < 32, third = i + (is_last ? 12 : 8), fourth = i + (is_last ? 8 : 12);

		for (k = 0; k < 4; k++)
		{
			x[k] += a[i + k] * b[i + k];
			y[k] += a[i + 4 + k] * b[i + 4 + k];
			x[k] += a[third + k] * b[third + k];
			y[k] += a[fourth + k] * b[fourth + k];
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

// The same for two complex vectors. The elements with even and those with odd index have partial sums of their own, for each of the four products of
// parts: re[..][0] adds up re * re and re[..][1] im * im, im[..][0] re * im and im[..][1] im * re. If one of the vectors is at no multiple of 16
// bytes, a last element without a partner has the latter two exchanged.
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

// The same for a real and a complex vector: four partial sums, which take the elements in turn as long as there are eight. The first gets the rest.
// With each element of the rest the original also adds 0 times the second sum as it was before; if that was infinite, a NaN comes of it.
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

// Gives the product of two elements as a number without sign. The sums may overflow, and C says only for numbers without sign that they wrap around
// then, as those of the original do.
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
	return bits > 31 ? -(value < 0) : value >= 0 ? value >> bits : ~(~value >> bits);
}

// Multiplies a sum by 2 to the power of -scale and limits it to 16 bits.
// scale above 0 divides: a half is rounded to the even neighbor. As in the original the addition for the rounding may overflow, so that a sum just
// below 2^31 becomes negative; and for a scale of 32 or more only the sign of sum - 1 is left, so that 0 becomes -1.
// scale below 0 multiplies: the sum is limited before and after. As in the original -15 changes the sign, because 2^15 is negative in 16 bits, and
// with less all becomes 0.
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
		int32_t power = scale > -15 ? 1 << -scale : scale == -15 ? INT16_MIN : 0;

		value = limited_to_16_bits(value) * power;
	}
	return limited_to_16_bits(value);
}

// Calculates the sum of the products, scaled.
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

// The same for two complex vectors, each part scaled.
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

// The same for a real and a complex vector.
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

// The same for a real and a complex vector. The elements behind the last 4 are added one by one.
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

// The same for two complex vectors. The pairs are products of the same parts of two elements; a last element without a partner is added alone.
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
