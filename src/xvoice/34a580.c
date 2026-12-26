// Low-rate speech codec: envelope of a spectrum through its peaks, one for each harmonic.
// @flags /O2
#include "nelly_lib.h"

void *memset(void *, int, unsigned int);

float fInvLog2(float value);
float fLog2(float value);

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

// the highest peak near each harmonic
static int function_34a580(const float *envelope, const float *heights, const float *frequencies, int count, float spacing, float *out_heights,
	float *out_frequencies)
{
	float half = spacing * 0.5f;
	float low = half;
	float high = half + spacing;
	float limit, best;
	int number = 0;
	int k = 0;
	int i;

	while (frequencies[k] < half && k < count)
		k++;
	limit = 256.0f - half;
	while (low < limit)
	{
		if (number >= 100)
			break;
		best = 0.0f;
		if (k < count)
		{
			for (i = k; frequencies[i] < high && i < count; i++)
			{
				if (heights[i] > best)
				{
					k = i;
					best = heights[i];
				}
			}
		}
		if (best > 0.0f)
		{
			*out_heights = best;
			*out_frequencies = frequencies[k];
		}
		else
		{
			i = round_to_int((high + low) * 0.5f);
			*out_heights = envelope[i] + 1e-06f;
			*out_frequencies = (float)i;
		}
		low = half + *out_frequencies;
		high = low + spacing;
		if (high > 256.0f)
			high = 256.0f;
		number++;
		out_heights++;
		out_frequencies++;
		while (frequencies[k] < low && k < count)
			k++;
	}
	return number;
}

void NellySeevocFlattop(const float *in, const float *heights, const float *frequencies, int count, float *out, float spacing)
{
	float peak_heights[100];
	float peak_frequencies[256];
	float level, before, now;
	int number, from, at, i;

	memset(peak_heights, 0, 100 * sizeof(float));
	memset(peak_frequencies, 0, 100 * sizeof(float));
	number = function_34a580(in, heights, frequencies, count, spacing, peak_heights, peak_frequencies);
	from = 0;
	at = 0;
	level = fLog2(peak_heights[0]) - 0.05f;
	level = fInvLog2(level);
	before = 0.0f;
	for (i = 0; i < number; i++)
	{
		from = at;
		now = peak_frequencies[i];
		at = round_to_int((now + before) * 0.5f);
		for (; from < at; from++)
			out[from] = level;
		level = peak_heights[i];
		before = now;
	}
	at += (int)spacing;
	if (at > 256)
		at = 256;
	for (; from < at; from++)
		out[from] = level;
	for (i = at; i < 256; i++)
		out[i] = out[i - 1] * 0.999000013f;
}
