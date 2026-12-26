// Low-rate speech codec: a finer value of the pitch, from the peaks of the spectrum and their distances.
// @flags /O2 /QIf
#include "nelly_lib.h"

void GetPitchTable(const float **table, int *count);
int ScalarQuant(float value, const float *table, int count);
void corrfunc(float step, float low, float high, float *best, int count, const float *heights, float total, const int *frequencies, float *pitch);

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

short NellyRefineC0(float pitch, const float *heights, const float *frequencies, int count, float *sum, float *refined, float *error)
{
	int fixed[100];
	const float *table;
	int table_count;
	float spacing, total, best, low, high, range, step;
	int i;
	unsigned int at;
	float center;

	for (i = 0; i < count; i++)
		fixed[i] = round_to_int(frequencies[i] * 2048.0f + 0.001f);
	GetPitchTable(&table, &table_count);
	center = pitch;
	at = ScalarQuant(center, table, table_count);
	if (at >= 1)
	{
		spacing = table[at] - table[at - 1];
		if (at < table_count - 1)
			spacing = (table[at + 1] - table[at - 1]) * 0.5f;
	}
	else
		spacing = table[at + 1] - table[at];
	total = 1e-10f;
	for (i = 0; i < count; i++)
		total += heights[i];
	best = 0.0f;
	step = spacing * 0.375f;
	range = spacing * 0.75f;
	low = center - range;
	if (low < 8.0f)
		low = 8.0f;
	high = center + range;
	if (high > 160.0f)
		high = 160.0f;
	corrfunc(step, low, high, &best, count, heights, total, fixed, &center);
	step = spacing * 0.125f;
	range = spacing * 0.25f;
	low = center - range;
	if (low < 8.0f)
		low = 8.0f;
	high = center + range;
	if (high > 160.0f)
		high = 160.0f;
	corrfunc(step, low, high, &best, count, heights, total, fixed, &center);
	*sum = total;
	best *= 0.5f;
	*error = best / total;
	*refined = center;
	return 0;
}

#define MAX_PEAKS 100
#define MIN(a, b) ((a) > (b) ? (b) : (a))

void NellySquareLawPeaks(const float *heights, const float *frequencies, int count, float limit, float *out_heights, float *out_frequencies,
	int *out_count)
{
	int n = 0;
	int last, i, k;

	last = MIN(count, MAX_PEAKS);
	for (i = 0; i < last; i++)
	{
		out_heights[n] = heights[i];
		out_frequencies[n] = frequencies[i];
		n++;
	}
	last = MIN(count - 1, MAX_PEAKS - n);
	for (i = 0; i < last; i++)
	{
		out_heights[n] = heights[i] * heights[i + 1];
		out_frequencies[n] = frequencies[i + 1] - frequencies[i];
		n++;
	}
	last = MIN(count - 2, MAX_PEAKS - n);
	for (i = 0; i < last; i++)
	{
		out_heights[n] = heights[i] * heights[i + 2];
		out_frequencies[n] = frequencies[i + 2] - frequencies[i];
		n++;
	}
	*out_count = n;
	if (n >= 10)
	{
		k = 0;
		for (i = 0; i < n; i++)
		{
			if (out_heights[i] > 0.05f)
			{
				out_heights[k] = out_heights[i];
				out_frequencies[k] = out_frequencies[i];
				k++;
			}
		}
		*out_count = k;
	}
}
