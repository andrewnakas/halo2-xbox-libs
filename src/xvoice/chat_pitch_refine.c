// Chat codec: a finer value of the pitch, from the correlation of the samples (pitch_refine_in_time) or from the peaks of the spectrum
// and their distances (pitch_refine_in_spectrum).
// @flags /O2 /QIf
#include "chat_codec.h"

double sqrt(double);

#define MIN(a, b) ((a) > (b) ? (b) : (a))

// Returns a refined pitch from `count` samples. It tries whole periods within `share` of the given pitch, up to 4 samples
// away, and takes the one with the largest sum of products of samples one period apart. If that has a neighbor on each side,
// a parabola through the three sums gives the pitch between samples.
// `peak` gets the largest sum divided by the square root of the product of both energies: how similar the pieces are, about 1 if they
// are identical and 0 if they have nothing in common. With a `share` of 0 it only measures the given pitch, rounded to whole samples.
// @retail 0x34a160
float pitch_refine_in_time(const float *samples, int count, float pitch, float *peak, float share)
{
	float near_peak[3];         // before the peak, the last one, after the peak
	float x, width, best, value, result, energy;
	int range, first, end, i, best_i, lag;

	// the whole lags to try
	x = pitch * share;
	ROUND(range, x)
	if (range > 4)
		range = 4;
	width = (float)range;
	x = pitch - width;
	ROUND(first, x)
	x = width + pitch;
	ROUND(end, x)
	if (first < (int)k_pitch_minimum)
		first = (int)k_pitch_minimum;
	if (end > (int)k_pitch_maximum)
		end = (int)k_pitch_maximum;
	// the best one, with the values of its two neighbors
	best = -3.402823466e+38f;
	best_i = 0;
	near_peak[0] = near_peak[1] = near_peak[2] = 0.0f;
	lag = first;
	i = 0;
	do
	{
		value = vector_dot_product(samples, samples + lag, count - lag);
		if (value > best)
		{
			best = value;
			best_i = i;
			near_peak[0] = near_peak[1];
		}
		else if (best_i == i - 1)
			near_peak[2] = value;
		near_peak[1] = value;
		i++;
		lag++;
	} while (lag <= end);
	// between whole samples: the top of a parabola through the three values
	lag = best_i + first;
	if (lag > first && lag < end)
		result = lag + parabola_find_peak(near_peak[0], best, near_peak[2], peak);
	else
	{
		result = (float)lag;
		*peak = best;
	}
	// divided by the energies of both pieces
	energy = vector_dot_product(samples, samples, count - lag);
	*peak = *peak / (float)sqrt(vector_dot_product(samples + lag, samples + lag, count - lag) * energy + 1e-06f);
	return result;
}

// A round of pitch_refine_in_spectrum: tries the pitches `width` times the spacing around `center`, in steps of `fine` times the spacing.
#define SEARCH_AROUND(fine, width) \
	step = spacing * fine; \
	range = spacing * width; \
	low = center - range; \
	if (low < k_pitch_minimum) \
		low = k_pitch_minimum; \
	high = center + range; \
	if (high > k_pitch_maximum) \
		high = k_pitch_maximum; \
	pitch_search(step, low, high, &best, count, heights, total, fixed, &center);

// Tries pitches around the given one in two rounds, the second one finer. The peaks have a height and a frequency, a place in the
// spectrum. `refined` gets the best pitch, `explained` how much of the heights it explains, 0 to 1, and `sum` the sum of all
// heights (and 1e-10, so that it is never 0). Returns 0.
// @retail 0x3571e0
short pitch_refine_in_spectrum(float pitch, const float *heights, const float *frequencies, int count, float *sum, float *refined,
	float *explained)
{
	int fixed[k_max_peaks];
	const float *table;
	int table_count;
	float spacing, total, best, low, high, range, step;
	int i;
	unsigned int at;
	float center;

	for (i = 0; i < count; i++)
		fixed[i] = round_to_int(frequencies[i] * k_peak_scale + 0.001f);
	// `spacing`: how far the pitches of the table lie apart here
	pitch_get_table(&table, &table_count);
	center = pitch;
	at = table_find_nearest(center, table, table_count);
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
	SEARCH_AROUND(0.375f, 0.75f)
	SEARCH_AROUND(0.125f, 0.25f)
	*sum = total;
	best *= 0.5f;               // twice the sum would be a perfect score
	*explained = best / total;
	*refined = center;
	return 0;
}

// Adds the distances between peaks that are `apart` places from each other in the list, see peaks_add_differences.
#define ADD_DISTANCES(apart) \
	last = MIN(count - apart, k_max_peaks - n); \
	for (i = 0; i < last; i++) \
	{ \
		out_heights[n] = heights[i] * heights[i + apart]; \
		out_frequencies[n] = frequencies[i + apart] - frequencies[i]; \
		n++; \
	}

// Copies the peaks and adds the distances between neighbors and next neighbors as if they were peaks, so that a missing
// fundamental does no harm. The height of such a distance is the product of both heights. If there are ten or more in all, only
// those with a height above 0.05 stay, real peaks too. As in the original `limit` is not used, so that the value that
// voicing_find gives for it, 54.4, has no effect. At most k_max_peaks come out.
// @retail 0x357440
void peaks_add_differences(const float *heights, const float *frequencies, int count, float limit, float *out_heights,
	float *out_frequencies, int *out_count)
{
	int n = 0;
	int last, i, k;

	last = MIN(count, k_max_peaks);
	for (i = 0; i < last; i++)
	{
		out_heights[n] = heights[i];
		out_frequencies[n] = frequencies[i];
		n++;
	}
	ADD_DISTANCES(1)
	ADD_DISTANCES(2)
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
