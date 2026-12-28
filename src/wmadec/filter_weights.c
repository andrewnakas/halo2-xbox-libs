// The weights of all lines from a filter. A file of its own because its get_root is worded another way than the one of
// filter.c.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

extern const float g_root_mantissas[k_mantissas];
extern const float g_root_exponents[k_exponents];

#define k_root_2    1.414213538f
#define k_root_half 0.707106769f

// x ^ (-1/4), from the two tables of make_root_tables.
__forceinline float get_root(float x)
{
	long bits = *(long *)&x;

	return g_root_mantissas[(bits >> 11) & 0xfff] * g_root_exponents[(bits >> 23) & 0xff];
}

// Worded for the compiler: a product in parentheses. Without them it sorts sums of products another way. get_root must do without.
#define TIMES(a, b) ((a) * (b))

// Calculates the weight of each line from the ten coefficients of a filter: the square root of the filter's gain at that
// frequency. Each step of the loop makes sixteen of them. Without k_option_weights_by_block they are the weights for the lines
// of a whole frame, also if the block is smaller. The largest one of the block's lines goes to `divisor`. E_FAIL if all of
// these are 0.
// @retail 0x391ca6
long __stdcall filter_to_weights(s_codec *codec, float *values, s_channel *channel)
{
	float *weights = channel->weights_2;
	long count, shift, half, quarter, eighth, sixteenth, i;
	float a[k_filter_order];
	float filters[4][8];                                                // for filter_weights_at_four, each for four lines
	const float *table;
	float *to;
	float p, p2, p3, q, r, a2, s, t, u, v, w;
	float x0, x1, x2, x3, y1, y2, y3;
	float sine, cosine, old_sine, old_cosine, twice;                    // of the line, and one step before
	float sine2, cosine2, old_sine2, old_cosine2, twice2;               // of half the angle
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
		a[i] = -values[i];

	// first the lines at multiples of a sixteenth, whose sines are constants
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

	filter_weights_at_four(sixteenth, filters[1], weights, half, 0.195090324f, 0.980785251f);
	filter_weights_at_four(eighth, filters[2], weights, half, 0.382683426f, 0.923879504f);
	filter_weights_at_four(sixteenth + eighth, filters[3], weights, half, 0.555570245f, 0.831469595f);

	// then all others: sines and cosines come from an oscillator, each from the two before it
	old_sine = 0.0f;
	old_cosine = 1.0f;
	table = g_sines_by_size[count >> 7];
	sine = table[_sin_16];
	cosine = table[_cos_16];
	twice = TIMES(sine, 2);
	sine2 = table[_sin_4];
	cosine2 = table[_cos_4];
	twice2 = table[_twice_sin_4];
	old_sine2 = 0.0f;
	old_cosine2 = 1.0f;
	for (i = 1; i < sixteenth; i++)
	{
		difference = sine - cosine;
		sum = cosine + sine;
		double_sine = TIMES(TIMES(cosine, sine), 2);
		double_cosine = 1.0f - TIMES(TIMES(sine, sine), 2);
		minus = double_sine - double_cosine;
		plus = double_cosine + double_sine;
		x = old_cosine - TIMES(twice, sine);
		y = TIMES(twice, cosine) + old_sine;
		old_cosine = cosine;
		cosine = x;
		old_sine = sine;
		sine = y;

		ap = TIMES(plus, a[7]);
		bp = TIMES(sum, a[3]);
		filters[0][6] = ap + bp + 1.0f;
		am = TIMES(minus, a[7]);
		filters[1][6] = am + bp + 1.0f;
		bm = TIMES(difference, a[3]);
		less_p = 1.0f - ap;
		filters[2][6] = less_p - bm;
		less_m = 1.0f - am;
		filters[3][6] = less_m + bm;
		filters[3][7] = 1.0f + ap - bp;
		filters[2][7] = 1.0f + am - bp;
		filters[1][7] = less_p + bm;
		filters[0][7] = less_m - bm;

		ap = TIMES(plus, a[9]);
		bp = TIMES(sum, a[5]);
		filters[0][0] = ap + bp + a[1];
		am = TIMES(minus, a[9]);
		filters[1][0] = am + bp + a[1];
		bm = TIMES(difference, a[5]);
		less_p2 = a[1] - ap;
		filters[2][0] = less_p2 - bm;
		less_m2 = a[1] - am;
		filters[3][0] = less_m2 + bm;
		filters[3][1] = a[1] + ap - bp;
		filters[2][1] = a[1] + am - bp;
		filters[1][1] = less_p2 + bm;
		filters[0][1] = less_m2 - bm;

		ap = TIMES(plus, a[8]);
		bp = TIMES(sum, a[4]);
		filters[0][2] = ap + bp + a[0];
		am = TIMES(minus, a[8]);
		filters[1][2] = am + bp + a[0];
		bm = TIMES(difference, a[4]);
		x = a[0] - ap;
		filters[2][2] = x - bm;
		y = a[0] - am;
		filters[3][2] = y + bm;
		filters[3][3] = a[0] + ap - bp;
		filters[2][3] = a[0] + am - bp;
		filters[1][3] = x + bm;
		filters[0][3] = y - bm;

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

		filter_weights_at_four(i, filters[0], weights, half, sine2, cosine2);
		c1 = TIMES(cosine2, 0.382683426f);
		s2 = TIMES(sine2, 0.923879504f);
		c2 = TIMES(cosine2, 0.923879504f);
		s1 = TIMES(sine2, 0.382683426f);
		filter_weights_at_four(eighth - i, filters[1], weights, half, c1 - s2, s1 + c2);
		filter_weights_at_four(i + eighth, filters[2], weights, half, s2 + c1, c2 - s1);
		c1 = TIMES(cosine2, k_root_half);
		s1 = TIMES(sine2, k_root_half);
		filter_weights_at_four(quarter - i, filters[3], weights, half, c1 - s1, s1 + c1);
		x = old_cosine2 - TIMES(sine2, twice2);
		y = TIMES(twice2, cosine2) + old_sine2;
		old_cosine2 = cosine2;
		cosine2 = x;
		old_sine2 = sine2;
		sine2 = y;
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
