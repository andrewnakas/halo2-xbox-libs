// Low-rate speech codec: refines the pitch with the correlation of the samples.
// @flags /O2 /QIf
#include "nelly_lib.h"

double sqrt(double);

float ippNellyDotProd(const float *a, const float *b, int count);
float QuadraticPeak(float before, float middle, float after, float *height);

// to the nearest integer
#define ROUND(to, from) \
	__asm fld from \
	__asm fistp to

float TDPitchRefine(const float *samples, int count, float pitch, float *peak, float share)
{
	float width, best, before, after, last, value, result, energy;
	int range, first, end, i, best_i, lag, left;
	const float *at;

	share = pitch * share;
	ROUND(range, share)
	if (range > 4)
		range = 4;
	width = (float)range;
	share = pitch - width;
	ROUND(first, share)
	share = width + pitch;
	ROUND(end, share)
	if (first < 8)
		first = 8;
	if (end > 160)
		end = 160;
	best = -3.402823466e+38f;
	best_i = 0;
	after = 0.0f;
	last = 0.0f;
	before = 0.0f;
	at = samples + first;
	left = count - first;
	i = 0;
	do
	{
		value = ippNellyDotProd(samples, at, left);
		if (value > best)
		{
			best = value;
			best_i = i;
			before = last;
		}
		else if (best_i + 1 == i)
			after = value;
		last = value;
		i++;
		left--;
		at++;
	} while (i + first <= end);
	lag = best_i + first;
	if (lag > first && lag < end)
		result = lag + QuadraticPeak(before, best, after, peak);
	else
	{
		result = (float)lag;
		*peak = best;
	}
	energy = ippNellyDotProd(samples, samples, count - lag);
	*peak = *peak / (float)sqrt(ippNellyDotProd(samples + lag, samples + lag, count - lag) * energy + 1e-06f);
	return result;
}
