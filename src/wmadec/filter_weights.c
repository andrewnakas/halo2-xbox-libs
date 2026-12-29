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
// lines of one step in filter_to_weights. The two results for line number n go to filters[n][k] and [k + 1]. less_p and less_m are the
// variables for two sums that are needed twice; the compiler gives other code if the groups share them.
#define ADD_GROUP(c0, c4, c8, k, less_p, less_m) \
	ap = TIMES(plus, c8); \
	bp = TIMES(sum, c4); \
	filters[0][k] = ap + bp + c0; \
	am = TIMES(minus, c8); \
	filters[1][k] = am + bp + c0; \
	bm = TIMES(difference, c4); \
	less_p = c0 - ap; \
	filters[2][k] = less_p - bm; \
	less_m = c0 - am; \
	filters[3][k] = less_m + bm; \
	filters[3][k + 1] = c0 + ap - bp; \
	filters[2][k + 1] = c0 + am - bp; \
	filters[1][k + 1] = less_p + bm; \
	filters[0][k + 1] = less_m - bm;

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
	float p, p2, p3, q, r, a2, s, t, u, v, w;
	float x0, x1, x2, x3, y1, y2, y3;
	float sine_4, cosine_4, old_sine_4, old_cosine_4, twice_4;          // of four times the angle of line i, and one step before
	float sine, cosine, old_sine, old_cosine, twice;                    // of the angle of line i, and one step before
	float difference, sum, double_sine, double_cosine, plus, minus;
	float ap, bp, am, bm;
	float less_p, less_m, less_p2, less_m2, x, y;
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

	// First the sixteen lines at multiples of `sixteenth`, whose sines are constants: the groups ...
	p = a[7] + 1.0f;
	r = TIMES(a[3], k_root_2);
	filters[1][6] = r + p;
	q = 1.0f - a[7];
	filters[2][6] = q + a[3];
	filters[3][6] = q;
	filters[3][7] = p - r;
	filters[2][7] = q - a[3];
	filters[1][7] = q;

	p2 = a[1] + a[9];
	r = TIMES(a[5], k_root_2);
	filters[1][0] = r + p2;
	q = a[1] - a[9];
	filters[2][0] = q + a[5];
	filters[3][0] = q;
	filters[3][1] = p2 - r;
	filters[2][1] = q - a[5];
	filters[1][1] = q;

	p3 = a[0] + a[8];
	r = TIMES(a[4], k_root_2);
	filters[1][2] = r + p3;
	q = a[0] - a[8];
	filters[2][2] = q + a[4];
	filters[3][2] = q;
	filters[3][3] = p3 - r;
	filters[2][3] = q - a[4];
	filters[1][3] = q;

	r = TIMES(a[6], k_root_2);
	a2 = a[2];
	filters[1][4] = r + a2;
	filters[2][4] = a[6] + a2;
	filters[3][4] = a2;
	filters[3][5] = a2 - r;
	filters[2][5] = a2 - a[6];
	filters[1][5] = a2;

	// ... the lines 0, quarter, half and half + quarter ...
	s = a[4] + a[6];
	t = a[4] - a[6];
	u = p + a[3];
	v = p - a[3];
	w = a[5] + p2;
	x0 = (s + a2 + p3) + w + u;
	r = TIMES(p3 - t - a2, k_root_half);
	x1 = v + r;
	x2 = u - w;
	x3 = v - r;
	r = TIMES(p3 - s + a2, k_root_half);
	y3 = a[5] - p2 + r;
	y2 = t + p3 - a2;
	to = weights;
	y1 = (p2 - a[5]) + r;
	*to = (get_root(x0 * x0));
	to += quarter;
	*to = get_root(TIMES(y1, y1) + TIMES(x1, x1));
	to += quarter;
	*to = get_root(TIMES(y2, y2) + x2 * x2);
	to += quarter;
	*to = (get_root(TIMES(x3, x3) + TIMES(y3, y3)));

	// ... and the other twelve.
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
		// the first one goes on to the next line here, the second one at the end of the loop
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

		ADD_GROUP(1.0f, a[3], a[7], 6, less_p, less_m)
		ADD_GROUP(a[1], a[5], a[9], 0, less_p2, less_m2)
		ADD_GROUP(a[0], a[4], a[8], 2, x, y)
		// the last group has only two coefficients
		bp = TIMES(sum, a[6]);
		filters[0][4] = filters[1][4] = bp + a[2];
		bm = TIMES(difference, a[6]);
		x = a[2] - bm;
		filters[2][4] = x;
		y = a[2] + bm;
		filters[3][4] = y;
		filters[2][5] = filters[3][5] = a[2] - bp;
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
