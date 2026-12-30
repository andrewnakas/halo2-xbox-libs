// Turns the ten numbers that a block brings into the filter whose gain gives the weights. Begin with filter_from_indices;
// filter_to_weights (filter_weights.c) goes on from there and comes back here for filter_weights_at_four, which calculates four weights at
// a time with the tables of make_root_tables. A block without a filter of its own takes the old weights: channel_stretch_weights.
//
// The filter is one of linear prediction: each value that comes out is the one that goes in plus the ten that came out before it, each of
// these times a coefficient of its own, c1 to c10. Its gain at a frequency is 1 / |A|, where A = 1 - c1 * z - c2 * z ^ 2 ... - c10 * z ^ 10,
// and z is the complex number of size 1 whose angle stands for the frequency. The stream does not have the ten coefficients but a line
// spectrum: ten frequencies between 0 and half the sample rate, each as the number of an entry in a table. They are the zeros of two
// polynomials, the sum and the difference of A and its mirror image, so these can be made from them, and A is half the sum of the two. The
// mirror image has the coefficients of A in reverse order: that of z ^ n in A is that of z ^ (11 - n) there, and the one of z ^ 0 is 0.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sqrt(double);
#pragma intrinsic(sqrt)

// A row for each of the ten frequencies, with -2 * cos(frequency) for each number that the block can have; rows 0, 8 and 9 have only 8.
extern const float g_line_spectrum[k_filter_order][16];

// Stretches or shrinks the weights of the block before to the size of the current one, by repeating or leaving out some. Must not be
// called for the first block of a frame, because it looks for the block before in the same frame.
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

// Joins the sum and the difference polynomial to the `count` coefficients of the filter. Both have entries 1 to count / 2; the others
// follow from their symmetry. `count` must be even.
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

// The part that the next two functions have in common: calculates the first half of the coefficients and writes it forward to the beginning
// of `to` and backward to its end.
#define MULTIPLY_MIRRORED \
	for (i = 0; i < a_count && i < b_count; i++) \
	{ \
		product[i] = 0.0f; \
		for (j = 0; j <= i; j++) \
			product[i] += a[j] * b[i - j]; \
	} \
	total = a_count + b_count; \
	for (i = a_count; i < total / 2; i++) \
	{ \
		product[i] = 0.0f; \
		for (j = 0; j < a_count; j++) \
			product[i] += a[j] * b[i - j]; \
	} \
	*count = total - 1; \
	for (i = 0; i < *count / 2; i++) \
	{ \
		to[i] = product[i]; \
		to[*count - i - 1] = product[i]; \
	}

// Multiplies two symmetrical polynomials, given by their coefficients, whose product has an odd number of them, 199 at most. a_count must
// not be larger than b_count. `count` gets the number of coefficients; `to` may be one of the factors.
// @retail 0x3916ae
void __stdcall polynomial_multiply_odd(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count)
{
	float product[100];
	long i, j, total;

	MULTIPLY_MIRRORED
	to[*count / 2] = product[*count / 2];
}

// Multiplies two symmetrical polynomials whose product has an even number of coefficients, 200 at most, so there is none in the middle.
// a_count may be larger than b_count by 1. `count` gets the number of coefficients; `to` may be one of the factors.
// @retail 0x3917c1
void __stdcall polynomial_multiply_even(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count)
{
	float product[100];
	long i, j, total;

	MULTIPLY_MIRRORED
}

// Makes the sum and the difference polynomial of a line spectrum. Each of the `count` numbers in `indices` chooses a value v from a table,
// which stands for the factor 1 + v * x + x ^ 2. The numbers with an even index give the sum, together with the factor 1 + x, the others
// give the difference, with 1 - x. Only the coefficients 1 to count / 2 are written.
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

// Turns the `count` numbers of a line spectrum into as many coefficients of the filter. `count` must be k_filter_order here.
// @retail 0x3919e6
void __stdcall filter_from_indices(s_codec *codec, byte *indices, float *to, long count)
{
	float sums[12];
	float differences[12];

	filter_make_polynomials(codec, indices, sums, differences, count);
	filter_from_polynomials(codec, sums, differences, to, count);
}

// Makes the tables of x ^ (-1/4), one for the mantissa and one for the exponent of a float; get_root multiplies the two. The first and the
// last exponent, those of 0 and of infinity, get no entry.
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

// Calculates the weights at four lines, i, n - i, n + i and 2n - i, for which the same sines and cosines serve: `sine` and `cosine` are
// those of the angle of line i. The angle goes from 0 at line 0 to pi at line 2n. The weight is 1 / sqrt(|A|).
//
// `filter` has the coefficients of A, already added up in four groups of every fourth one (filter_to_weights): entries 0 and 1 are for the
// coefficients 2, 6 and 10, entries 2 and 3 for 1, 5 and 9, 4 and 5 for 3 and 7, 6 and 7 for 0, 4 and 8. The sum of a group is a complex
// number; its first entry is the real part plus the imaginary part, the second one the real part less the imaginary part.
//
// Here each group is turned by the angle times the number of its first coefficient. Adding and subtracting the two entries gives twice
// the real and the imaginary part, so real_1 and imaginary_1 are twice those of the group that begins with coefficient 1, and so on; the
// factors 0.5 below take that back.
// @retail 0x391a77
void __stdcall filter_weights_at_four(long i, const float *filter, float *to, long n, float sine, float cosine)
{
	float difference, sum, real_0, imaginary_0, real_1, imaginary_1, real_2, imaginary_2, real_3, imaginary_3;
	float double_sine, double_cosine, triple_cosine, plus, minus, real, imaginary, last_real;

	difference = cosine - sine;
	sum = sine + cosine;
	real_1 = TIMES(difference, filter[2]) + TIMES(sum, filter[3]);
	imaginary_1 = TIMES(sum, filter[2]) - TIMES(difference, filter[3]);
	double_sine = TIMES(TIMES(sine, cosine), 2);
	double_cosine = 1.0f - TIMES(TIMES(sine, sine), 2);
	minus = double_cosine - double_sine;
	plus = double_cosine + double_sine;
	real_2 = TIMES(plus, filter[1]) + TIMES(minus, filter[0]);
	imaginary_2 = TIMES(plus, filter[0]) - TIMES(minus, filter[1]);
	plus = TIMES(double_cosine, sine) + TIMES(double_sine, cosine);      // the sine of three times the angle
	triple_cosine = TIMES(double_cosine, cosine) - TIMES(double_sine, sine);
	difference = triple_cosine - plus;
	sum = triple_cosine + plus;
	real_3 = TIMES(difference, filter[4]) + TIMES(sum, filter[5]);
	imaginary_3 = TIMES(sum, filter[4]) - TIMES(difference, filter[5]);
	real_0 = filter[6] + filter[7];
	imaginary_0 = filter[6] - filter[7];

	real = (real_0 + real_3 + real_2 + real_1) * 0.5f;
	imaginary = (imaginary_0 + imaginary_3 + imaginary_2 + imaginary_1) * 0.5f;
	to[i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	real = TIMES(imaginary_1 - real_2 - imaginary_3 + real_0, 0.5f);
	imaginary = TIMES(imaginary_2 + real_1 - real_3 - imaginary_0, 0.5f);
	to[n - i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	real = (real_0 - (real_2 + imaginary_1) + imaginary_3) * 0.5f;
	imaginary = (real_1 - imaginary_2 - real_3 + imaginary_0) * 0.5f;
	to[n + i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	imaginary = (imaginary_3 - imaginary_2 + imaginary_1 - imaginary_0) * 0.5f;
	last_real = TIMES(real_2 - real_1 - real_3 + real_0, 0.5f);
	to[n * 2 - i] = get_root(TIMES(last_real, last_real) + TIMES(imaginary, imaginary));
}
