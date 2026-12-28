// From the ten numbers that a block brings to the filter whose gain gives the weights: begin with filter_from_indices.
// filter_weights.c goes on from there.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sqrt(double);
#pragma intrinsic(sqrt)

extern const float g_line_spectrum[k_filter_order][16];    // rows 0, 8 and 9 have only 8 entries
extern float g_root_mantissas[k_mantissas];
extern float g_root_exponents[k_exponents];

// Worded for the compiler: a product in parentheses. Without them it sorts sums of products another way.
#define TIMES(a, b) ((a) * (b))

// x ^ (-1/4), from the two tables of make_root_tables.
__forceinline float get_root(float x)
{
	long bits = *(long *)&x;

	return TIMES(g_root_mantissas[(bits >> 11) & 0xfff], g_root_exponents[(bits >> 23) & 0xff]);
}

// Stretches or shrinks the weights of the block before to the size of the current one, by repeating or leaving out some. Not for
// the first block of a frame.
// @retail 0x390887
void __stdcall channel_stretch_weights(s_codec *codec, s_channel *channel)
{
	long *values = (long *)channel->weights;   // floats, copied as integers
	long old_size = codec->this_frame.sizes[codec->block_index - 1];
	long size = codec->this_frame.sizes[codec->block_index];
	long ratio, i, j;

	if (old_size > size)
	{
		ratio = old_size / size;
		for (i = 0; i < codec->block_samples; i++)
			values[i] = values[i * ratio];
	}
	else if (old_size < size)
	{
		ratio = size / old_size;
		for (i = codec->block_samples / ratio - 1; i >= 0; i--)
			for (j = 0; j < ratio; j++)
				values[i * ratio + j] = values[i];
	}
}

// Joins the sum and the difference polynomial to the `count` coefficients of the filter. `count` must be even.
// @retail 0x391656
void __stdcall filter_from_polynomials(s_codec *codec, float *sums, float *differences, float *to, long count)
{
	long i;

	for (i = 1; i <= count / 2; i++)
	{
		to[i - 1] = -((differences[i] + sums[i]) * 0.5f);
		to[count - i] = -((sums[i] - differences[i]) * 0.5f);
	}
}

// Multiplies two symmetrical polynomials whose product has an odd number of coefficients, at most 199. Only one half is
// calculated, the other one is its mirror image. `count` gets the number of coefficients; `to` may be one of the factors.
// @retail 0x3916ae
void __stdcall polynomial_multiply_odd(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count)
{
	float product[100];
	long i, j, total;

	for (i = 0; i < a_count && i < b_count; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j <= i; j++)
			product[i] += a[j] * b[i - j];
	}
	total = a_count + b_count;
	for (i = a_count; i < total / 2; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j < a_count; j++)
			product[i] += a[j] * b[i - j];
	}
	*count = total - 1;
	for (i = 0; i < *count / 2; i++)
	{
		to[i] = product[i];
		to[*count - i - 1] = product[i];
	}
	to[*count / 2] = product[*count / 2];
}

// The same for an even number of coefficients.
// @retail 0x3917c1
void __stdcall polynomial_multiply_even(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count)
{
	float product[100];
	long i, j, total;

	for (i = 0; i < a_count && i < b_count; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j <= i; j++)
			product[i] += a[j] * b[i - j];
	}
	total = a_count + b_count;
	for (i = a_count; i < total / 2; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j < a_count; j++)
			product[i] += a[j] * b[i - j];
	}
	*count = total - 1;
	for (i = 0; i < *count / 2; i++)
	{
		to[i] = product[i];
		to[*count - i - 1] = product[i];
	}
}

// Makes the two polynomials of a line spectrum. Each of the `count` numbers chooses from a table a line's -2 * cos(frequency),
// which is a factor of three coefficients.
// @retail 0x3918c0
void __stdcall filter_make_polynomials(s_codec *codec, byte *indices, float *sums, float *differences, long count)
{
	float factor[3];
	float product[100];
	long i, half;
	long terms;

	factor[2] = 1.0f;
	factor[0] = 1.0f;
	product[1] = 1.0f;                        // begins with (1 + x)
	product[0] = 1.0f;
	terms = 2;
	for (i = 0; i < count; i += 2)
	{
		factor[1] = g_line_spectrum[i][indices[i]];
		polynomial_multiply_even(codec, factor, 3, product, terms, product, &terms);
	}
	half = count / 2;
	for (i = 1; i <= count / 2; i++)
		sums[i] = product[i];
	product[0] = 1.0f;
	product[1] = g_line_spectrum[1][indices[1]];
	product[2] = 1.0f;
	terms = 3;
	for (i = 3; i < count; i += 2)
	{
		factor[1] = g_line_spectrum[i][indices[i]];
		polynomial_multiply_odd(codec, factor, 3, product, terms, product, &terms);
	}
	for (i = 1; i <= half; i++)               // times (1 - x)
		differences[i] = product[i] - product[i - 1];
}

// Turns the numbers of a line spectrum into the coefficients of the filter.
// @retail 0x3919e6
void __stdcall filter_from_indices(s_codec *codec, byte *indices, float *to, long count)
{
	float sums[12];
	float differences[12];

	filter_make_polynomials(codec, indices, sums, differences, count);
	filter_from_polynomials(codec, sums, differences, to, count);
}

// Makes the tables of x ^ (-1/4), one for the mantissa and one for the exponent of a float. The first and the last exponent,
// those of 0 and of infinity, get no entry.
// @retail 0x391a1c
void __stdcall make_root_tables(s_codec *codec)
{
	union { float real; long bits; } value;
	long i;

	for (i = 0; i < k_mantissas; i++)
	{
		value.bits = (i | 0x7f000) << 11;     // a float from 1 to 2: the exponent of 1 and the upper bits of a mantissa
		g_root_mantissas[i] = (float)(1.0 / sqrt(sqrt(value.real)));
	}
	for (i = 1; i < k_exponents - 1; i++)
	{
		value.bits = i << 23;
		g_root_exponents[i] = (float)(1.0 / sqrt(sqrt(value.real)));
	}
}

// Calculates the weights at four lines, i, n - i, n + i and 2n - i, for which the same sines and cosines serve.
// @retail 0x391a77
void __stdcall filter_weights_at_four(long i, const float *filter, float *to, long n, float sine, float cosine)
{
	float difference, sum, a, b, c, d, f, g, h, k, l;
	float double_sine, double_cosine, plus, minus, real, imaginary, last;

	difference = cosine - sine;
	sum = sine + cosine;
	a = TIMES(difference, filter[2]) + TIMES(sum, filter[3]);
	b = TIMES(sum, filter[2]) - TIMES(difference, filter[3]);
	double_sine = TIMES(TIMES(sine, cosine), 2);
	double_cosine = 1.0f - TIMES(TIMES(sine, sine), 2);
	minus = double_cosine - double_sine;
	plus = double_cosine + double_sine;
	c = TIMES(plus, filter[1]) + TIMES(minus, filter[0]);
	d = TIMES(plus, filter[0]) - TIMES(minus, filter[1]);
	plus = TIMES(double_cosine, sine) + TIMES(double_sine, cosine);
	f = TIMES(double_cosine, cosine) - TIMES(double_sine, sine);
	difference = f - plus;
	sum = f + plus;
	g = TIMES(difference, filter[4]) + TIMES(sum, filter[5]);
	h = TIMES(sum, filter[4]) - TIMES(difference, filter[5]);
	k = filter[6] + filter[7];
	l = filter[6] - filter[7];

	real = (k + g + c + a) * 0.5f;
	imaginary = (l + h + d + b) * 0.5f;
	to[i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	real = TIMES(b - c - h + k, 0.5f);
	imaginary = TIMES(d + a - g - l, 0.5f);
	to[n - i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	real = (k - (c + b) + h) * 0.5f;
	imaginary = (a - d - g + l) * 0.5f;
	to[n + i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	imaginary = (h - d + b - l) * 0.5f;
	last = TIMES(c - a - g + k, 0.5f);
	to[n * 2 - i] = get_root(TIMES(last, last) + TIMES(imaginary, imaginary));
}
