// Calculates the weights of all lines from a filter; the first lines of filter.c say what kind of filter it is. A file of its own,
// because its get_root is worded another way than the one of filter.c.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

extern const float g_root_mantissas[k_mantissas];
extern const float g_root_exponents[k_exponents];

#define k_root_2    1.414213538f
#define k_root_half 0.707106769f                // also the sine and the cosine of pi / 4

// The sines and cosines of 1, 2 and 3 * pi / 16.
#define k_sin_1 0.195090324f
#define k_cos_1 0.980785251f
#define k_sin_2 0.382683426f
#define k_cos_2 0.923879504f
#define k_sin_3 0.555570245f
#define k_cos_3 0.831469595f

// Returns x ^ (-1/4), from the two tables of make_root_tables. Not for 0.
__forceinline float get_root(float x)
{
	long bits = *(long *)&x;

	return g_root_mantissas[(bits >> 11) & 0xfff] * g_root_exponents[(bits >> 23) & 0xff];
}

// Worded for the compiler: a product in parentheses. Without them it sorts sums of products another way. get_root must do without.
#define TIMES(a, b) ((a) * (b))

// Adds up a group of three coefficients that lie four places apart, turned by 0, 4 and 8 times the angle of a line, for each of the four
// lines i, eighth - i, eighth + i and quarter - i of one step in filter_to_weights. The sum for the first of these lines goes to
// filters[0], that for the second one to filters[1] and so on: the real part plus the imaginary part to entry k, the real part less the
// imaginary part to entry k + 1. less_plus and less_minus are the variables for two sums that are needed twice; the compiler gives other
// code if the groups share them.
#define ADD_GROUP(c0, c4, c8, k, less_plus, less_minus) \
	c8_plus = TIMES(plus, c8); \
	c4_sum = TIMES(sum, c4); \
	filters[0][k] = c8_plus + c4_sum + c0; \
	c8_minus = TIMES(minus, c8); \
	filters[1][k] = c8_minus + c4_sum + c0; \
	c4_difference = TIMES(difference, c4); \
	less_plus = c0 - c8_plus; \
	filters[2][k] = less_plus - c4_difference; \
	less_minus = c0 - c8_minus; \
	filters[3][k] = less_minus + c4_difference; \
	filters[3][k + 1] = c0 + c8_plus - c4_sum; \
	filters[2][k + 1] = c0 + c8_minus - c4_sum; \
	filters[1][k + 1] = less_plus + c4_difference; \
	filters[0][k + 1] = less_minus - c4_difference;

// The same for the lines sixteenth, eighth and eighth + sixteenth, where four times the angle is pi / 4, pi / 2 and 3 * pi / 4, so that
// only the root of 2 is needed. The sums go to filters[1], [2] and [3]. `ends` gets c0 + c8.
#define ADD_GROUP_OF_SIXTEEN(c0, c4, c8, k, ends) \
	ends = c0 + c8; \
	turned = TIMES(c4, k_root_2); \
	filters[1][k] = turned + ends; \
	first_less_last = c0 - c8; \
	filters[2][k] = first_less_last + c4; \
	filters[3][k] = first_less_last; \
	filters[3][k + 1] = ends - turned; \
	filters[2][k + 1] = first_less_last - c4; \
	filters[1][k + 1] = first_less_last;

// Calculates the weight of each line from the ten coefficients of a filter: the square root of the filter's gain at the line's
// frequency. Without k_option_weights_by_block it calculates them for the lines of a whole frame, also if the block is smaller. The
// largest one of the block's lines goes to `divisor`. Returns 0, or E_FAIL if all of these are 0.
// The angle of line i is pi * i / count. To save sines and cosines it does sixteen lines in one step. Four calls of
// filter_weights_at_four do four lines each: i, eighth - i, eighth + i and quarter - i with their mirror images, for which one sine and
// cosine of the angle serve. And these four can share the sines of four times the angle, with which the coefficients are first added up
// in groups of every fourth.
// @retail 0x391ca6
long __stdcall filter_to_weights(s_codec *codec, float *coefficients, s_channel *channel)
{
	float *weights = channel->weights_2;
	long count, shift, half, quarter, eighth, sixteenth, i;
	float a[k_filter_order];                                            // the coefficients of A from the second on; the first one is 1
	float filters[4][8];                                                // the groups for each call of filter_weights_at_four
	const float *table;
	float *to;
	// Sums and differences of the coefficients that have these numbers in A; a[n] is coefficient n + 1.
	float sum_0_8, sum_2_10, sum_1_9, first_less_last, coefficient_3, sum_5_7, difference_5_7, sum_0_4_8, sum_0_8_less_4, sum_2_6_10;
	float turned;                                                       // coefficients that are turned by a multiple of pi / 4
	// the parts of A at the lines 0, quarter, half and half + quarter; at line 0 it is real
	float real_at_0, real_at_1, real_at_2, real_at_3, imaginary_at_1, imaginary_at_2, imaginary_at_3;
	float sine_4, cosine_4, old_sine_4, old_cosine_4, twice_4;          // of four times the angle of line i, and one step before
	float sine, cosine, old_sine, old_cosine, twice;                    // of the angle of line i, and one step before
	float difference, sum, double_sine, double_cosine, plus, minus;
	float c8_plus, c4_sum, c8_minus, c4_difference;
	float less_plus, less_minus, less_plus_2, less_minus_2, x, y;
	float c1, s1, c2, s2;
	float most, value;

	count = codec->has_weights_by_block ? codec->block_samples : codec->frame_samples;
	GET_LOG(shift, (0x800 / count));              // is not used
	half = count >> 1;
	quarter = half >> 1;
	eighth = quarter >> 1;
	sixteenth = eighth >> 1;
	for (i = 0; i < k_filter_order; i++)
		a[i] = -coefficients[i];

	// First the sixteen lines at multiples of `sixteenth`, whose sines are constants. filter_weights_at_four does twelve of them. The lines 0,
	// quarter, half and half + quarter are calculated one by one, because for i = 0 it would do line half twice and one line behind the end.
	ADD_GROUP_OF_SIXTEEN(1.0f, a[3], a[7], 6, sum_0_8)
	ADD_GROUP_OF_SIXTEEN(a[1], a[5], a[9], 0, sum_2_10)
	ADD_GROUP_OF_SIXTEEN(a[0], a[4], a[8], 2, sum_1_9)
	turned = TIMES(a[6], k_root_2);
	coefficient_3 = a[2];
	filters[1][4] = turned + coefficient_3;
	filters[2][4] = a[6] + coefficient_3;
	filters[3][4] = coefficient_3;
	filters[3][5] = coefficient_3 - turned;
	filters[2][5] = coefficient_3 - a[6];
	filters[1][5] = coefficient_3;

	// the lines 0, quarter, half and half + quarter
	sum_5_7 = a[4] + a[6];
	difference_5_7 = a[4] - a[6];
	sum_0_4_8 = sum_0_8 + a[3];
	sum_0_8_less_4 = sum_0_8 - a[3];
	sum_2_6_10 = a[5] + sum_2_10;
	real_at_0 = (sum_5_7 + coefficient_3 + sum_1_9) + sum_2_6_10 + sum_0_4_8;
	turned = TIMES(sum_1_9 - difference_5_7 - coefficient_3, k_root_half);
	real_at_1 = sum_0_8_less_4 + turned;
	real_at_2 = sum_0_4_8 - sum_2_6_10;
	real_at_3 = sum_0_8_less_4 - turned;
	turned = TIMES(sum_1_9 - sum_5_7 + coefficient_3, k_root_half);
	imaginary_at_3 = a[5] - sum_2_10 + turned;
	imaginary_at_2 = difference_5_7 + sum_1_9 - coefficient_3;
	to = weights;
	imaginary_at_1 = (sum_2_10 - a[5]) + turned;
	*to = (get_root(real_at_0 * real_at_0));
	to += quarter;
	*to = get_root(TIMES(imaginary_at_1, imaginary_at_1) + TIMES(real_at_1, real_at_1));
	to += quarter;
	*to = get_root(TIMES(imaginary_at_2, imaginary_at_2) + real_at_2 * real_at_2);
	to += quarter;
	*to = (get_root(TIMES(real_at_3, real_at_3) + TIMES(imaginary_at_3, imaginary_at_3)));

	// the other twelve
	filter_weights_at_four(sixteenth, filters[1], weights, half, k_sin_1, k_cos_1);
	filter_weights_at_four(eighth, filters[2], weights, half, k_sin_2, k_cos_2);
	filter_weights_at_four(sixteenth + eighth, filters[3], weights, half, k_sin_3, k_cos_3);

	// Then all others. Two oscillators give the sines and cosines, each one from the two before it (see s_oscillator).
	old_sine_4 = 0.0f;
	old_cosine_4 = 1.0f;
	table = g_sines_by_size[count >> 7];
	sine_4 = table[_sin_16];
	cosine_4 = table[_cos_16];
	twice_4 = TIMES(sine_4, 2);
	sine = table[_sin_4];
	cosine = table[_cos_4];
	twice = table[_twice_sin_4];
	old_sine = 0.0f;
	old_cosine = 1.0f;
	for (i = 1; i < sixteenth; i++)
	{
		// Sums and differences of the sine and the cosine of four and of eight times the angle, for the groups. The first oscillator goes on
		// to the next line here, the second one at the end of the loop.
		difference = sine_4 - cosine_4;
		sum = cosine_4 + sine_4;
		double_sine = TIMES(TIMES(cosine_4, sine_4), 2);
		double_cosine = 1.0f - TIMES(TIMES(sine_4, sine_4), 2);
		minus = double_sine - double_cosine;
		plus = double_cosine + double_sine;
		x = old_cosine_4 - TIMES(twice_4, sine_4);
		y = TIMES(twice_4, cosine_4) + old_sine_4;
		old_cosine_4 = cosine_4;
		cosine_4 = x;
		old_sine_4 = sine_4;
		sine_4 = y;

		ADD_GROUP(1.0f, a[3], a[7], 6, less_plus, less_minus)
		ADD_GROUP(a[1], a[5], a[9], 0, less_plus_2, less_minus_2)
		ADD_GROUP(a[0], a[4], a[8], 2, x, y)
		// the last group has only two coefficients
		c4_sum = TIMES(sum, a[6]);
		filters[0][4] = filters[1][4] = c4_sum + a[2];
		c4_difference = TIMES(difference, a[6]);
		x = a[2] - c4_difference;
		filters[2][4] = x;
		y = a[2] + c4_difference;
		filters[3][4] = y;
		filters[2][5] = filters[3][5] = a[2] - c4_sum;
		filters[1][5] = y;
		filters[0][5] = x;

		// the angles of the other three calls are pi / 8 or pi / 4, less or plus that of line i
		filter_weights_at_four(i, filters[0], weights, half, sine, cosine);
		c1 = TIMES(cosine, k_sin_2);
		s2 = TIMES(sine, k_cos_2);
		c2 = TIMES(cosine, k_cos_2);
		s1 = TIMES(sine, k_sin_2);
		filter_weights_at_four(eighth - i, filters[1], weights, half, c1 - s2, s1 + c2);
		filter_weights_at_four(i + eighth, filters[2], weights, half, s2 + c1, c2 - s1);
		c1 = TIMES(cosine, k_root_half);
		s1 = TIMES(sine, k_root_half);
		filter_weights_at_four(quarter - i, filters[3], weights, half, c1 - s1, s1 + c1);
		x = old_cosine - TIMES(sine, twice);
		y = TIMES(twice, cosine) + old_sine;
		old_cosine = cosine;
		cosine = x;
		old_sine = sine;
		sine = y;
	}

	most = 0.0f;
	for (i = 0; i < codec->block_samples; i++)
	{
		value = weights[i];
		if (value > most)
			most = value;
	}
	if (most == 0.0f)
		return E_FAIL;
	channel->divisor = most;
	return 0;
}
