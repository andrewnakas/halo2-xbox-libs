// The weights of a frame out of ten coefficients of a filter: its response is taken at every line, eight or four lines at a time;
// and the reader of the code trees.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

extern const float *const data_39b200[];
extern const float data_55f560[0x1000];
extern const float data_55f160[0x100];

// the number of the highest bit
#define GET_LOG(log, value) for (log = 0; (dword)(value) >> log > 1; log++)

#define ROOT_2 1.414213538f
#define ROOT_HALF 0.707106769f

// x^(-1/4)
__forceinline float get_root(float x)
{
	long bits = *(long *)&x;

	return data_55f560[(bits >> 11) & 0xfff] * data_55f160[(bits >> 23) & 0xff];
}

long __stdcall function_391ca6(s_codec *codec, float *values, s_channel *channel)
{
	float *weights = (float *)channel->field_68;
	long count, shift, half, quarter, eighth, sixteenth, i;
	float a[10];
	float filters[4][8];
	const float *table;
	float *to;
	float p, q, r, p2, p3, a2, s, t, u, v, w, k;
	float x0, x1, x2, x3, y1, y2, y3;
	float sine, cosine, old_sine, old_cosine, twice, next_sine, next_cosine;
	float sine2, cosine2, old_sine2, old_cosine2, twice2;
	float plus, minus, sum, difference, double_sine, double_cosine;
	float ap, am, bp, bm, x, y;
	float c1, c2, s1, s2;
	float most, value;

	count = codec->field_6c ? codec->block_samples : codec->frame_samples;
	GET_LOG(shift, 0x800 / count);
	half = count >> 1;
	quarter = half >> 1;
	eighth = quarter >> 1;
	sixteenth = eighth >> 1;
	for (i = 0; i < 10; i++)
		a[i] = -values[i];

	p = a[7] + 1.0f;
	r = a[3] * ROOT_2;
	filters[1][6] = r + p;
	q = 1.0f - a[7];
	filters[2][6] = a[3] + q;
	filters[3][6] = q;
	filters[3][7] = p - r;
	filters[2][7] = q - a[3];
	filters[1][7] = q;

	p2 = a[9] + a[1];
	r = a[5] * ROOT_2;
	filters[1][0] = p2 + r;
	q = a[1] - a[9];
	filters[2][0] = a[5] + q;
	filters[3][0] = q;
	filters[3][1] = p2 - r;
	filters[2][1] = q - a[5];
	filters[1][1] = q;

	p3 = a[8] + a[0];
	r = a[4] * ROOT_2;
	filters[1][2] = p3 + r;
	q = a[0] - a[8];
	filters[2][2] = a[4] + q;
	filters[3][2] = q;
	filters[3][3] = p3 - r;
	filters[2][3] = q - a[4];
	filters[1][3] = q;

	r = a[6] * ROOT_2;
	a2 = a[2];
	filters[1][4] = r + a2;
	filters[2][4] = a[6] + a2;
	filters[3][4] = a2;
	filters[3][5] = a2 - r;
	filters[2][5] = a2 - a[6];
	filters[1][5] = a2;

	s = a[6] + a[4];
	t = a[4] - a[6];
	u = a[3] + p;
	v = p - a[3];
	w = a[5] + p2;
	x0 = s + a2 + p3 + w + u;
	k = (p3 - t - a2) * ROOT_HALF;
	x1 = v + k;
	x2 = u - w;
	x3 = v - k;
	k = (p3 - s + a2) * ROOT_HALF;
	y3 = a[5] - p2 + k;
	y2 = t + p3 - a2;
	y1 = p2 - a[5] + k;
	to = weights;
	*to = get_root(x0 * x0);
	to += quarter;
	*to = get_root(y1 * y1 + x1 * x1);
	to += quarter;
	*to = get_root(y2 * y2 + x2 * x2);
	to += quarter;
	*to = get_root(y3 * y3 + x3 * x3);

	function_391a77(sixteenth, filters[1], weights, half, 0.195090324f, 0.980785251f);
	function_391a77(eighth, filters[2], weights, half, 0.382683426f, 0.923879504f);
	function_391a77(sixteenth + eighth, filters[3], weights, half, 0.555570245f, 0.831469595f);

	old_sine = 0.0f;
	old_cosine = 1.0f;
	table = data_39b200[count >> 7];
	sine = table[11];
	cosine = table[12];
	twice = sine * 2;
	sine2 = table[4];
	cosine2 = table[5];
	twice2 = table[10];
	old_sine2 = 0.0f;
	old_cosine2 = 1.0f;
	for (i = 1; i < sixteenth; i++)
	{
		difference = sine - cosine;
		sum = cosine + sine;
		double_sine = cosine * sine * 2;
		double_cosine = 1.0f - sine * sine * 2;
		minus = double_sine - double_cosine;
		plus = double_cosine + double_sine;
		next_cosine = old_cosine - twice * sine;
		next_sine = twice * cosine + old_sine;
		old_cosine = cosine;
		cosine = next_cosine;
		old_sine = sine;
		sine = next_sine;

		ap = plus * a[7];
		bp = sum * a[3];
		filters[0][6] = ap + bp + 1.0f;
		am = minus * a[7];
		filters[1][6] = am + bp + 1.0f;
		bm = difference * a[3];
		x = 1.0f - ap;
		filters[2][6] = x - bm;
		y = 1.0f - am;
		filters[3][6] = y + bm;
		filters[3][7] = ap + 1.0f - bp;
		filters[2][7] = am + 1.0f - bp;
		filters[1][7] = x + bm;
		filters[0][7] = y - bm;

		ap = plus * a[9];
		bp = sum * a[5];
		filters[0][0] = bp + ap + a[1];
		am = minus * a[9];
		filters[1][0] = am + bp + a[1];
		bm = difference * a[5];
		x = a[1] - ap;
		filters[2][0] = x - bm;
		y = a[1] - am;
		filters[3][0] = y + bm;
		filters[3][1] = ap + a[1] - bp;
		filters[2][1] = am + a[1] - bp;
		filters[1][1] = x + bm;
		filters[0][1] = y - bm;

		ap = plus * a[8];
		bp = sum * a[4];
		filters[0][2] = bp + ap + a[0];
		am = minus * a[8];
		filters[1][2] = am + bp + a[0];
		bm = difference * a[4];
		x = a[0] - ap;
		filters[2][2] = x - bm;
		y = a[0] - am;
		filters[3][2] = bm + y;
		filters[3][3] = ap + a[0] - bp;
		filters[2][3] = am + a[0] - bp;
		filters[1][3] = bm + x;
		filters[0][3] = y - bm;

		bp = sum * a[6];
		filters[0][4] = filters[1][4] = bp + a[2];
		bm = difference * a[6];
		filters[2][4] = a[2] - bm;
		filters[3][4] = bm + a[2];
		filters[2][5] = filters[3][5] = a[2] - bp;
		filters[1][5] = filters[3][4];
		filters[0][5] = filters[2][4];

		function_391a77(i, filters[0], weights, half, sine2, cosine2);
		c1 = cosine2 * 0.382683426f;
		s2 = sine2 * 0.923879504f;
		c2 = cosine2 * 0.923879504f;
		s1 = sine2 * 0.382683426f;
		function_391a77(eighth - i, filters[1], weights, half, c1 - s2, s1 + c2);
		function_391a77(i + eighth, filters[2], weights, half, s2 + c1, c2 - s1);
		c1 = cosine2 * ROOT_HALF;
		s1 = sine2 * ROOT_HALF;
		function_391a77(quarter - i, filters[3], weights, half, c1 - s1, s1 + c1);
		next_cosine = old_cosine2 - twice2 * sine2;
		next_sine = twice2 * cosine2 + old_sine2;
		old_cosine2 = cosine2;
		cosine2 = next_cosine;
		old_sine2 = sine2;
		sine2 = next_sine;
	}

	most = 0.0f;
	for (i = 0; i < codec->block_samples; i++)
	{
		value = weights[i];
		if (value > most)
			most = value;
	}
	if (most == 0.0f)
		return 0x80004005;
	channel->field_6c = most;
	return 0;
}

// Reads one code. An entry of the tree is a step to the next branch (two bits at a time for the first eight levels), or, with the
// highest bit set, a value with the length of its code; values from 0x3fc on stand behind the entry.
long __stdcall function_392447(const word *tree, s_bit_reader *bits, dword *length, dword *value, dword *rest)
{
	dword data, left, entry;
	const word *branch = tree;
	long result, i;

	result = bits->get_bits(bits, 23, &data);
	if (result < 0)
		goto done;
	left = data;
	for (i = 5; i > 0; i--)
	{
		branch += left >> 30;
		entry = *branch;
		if (entry & 0x8000)
			goto found;
		left <<= 2;
		branch += entry;
	}
	for (i = 3; i > 0; i--)
	{
		branch += left >> 30;
		entry = *branch;
		if (entry & 0x8000)
			goto found;
		left <<= 2;
		branch += entry;
	}
	for (i = 6; i > 0; i--)
	{
		branch += left >> 31;
		entry = *branch;
		if (entry & 0x8000)
			goto found;
		left <<= 1;
		branch += entry;
	}
found:
	*length = (entry >> 10) & 0x1f;
	*value = entry & 0x3ff;
	if (*value >= 0x3fc)
		*value = branch[(*value & 3) + 1];
	if (rest != 0)
		*rest = data << *length;
done:
	return result;
}
