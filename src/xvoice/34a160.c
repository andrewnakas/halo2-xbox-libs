// Low-rate speech codec: refines the pitch with the correlation of the samples.
// @flags /O2 /QIf
#include "nelly_lib.h"

double sqrt(double);

float ippNellyDotProd(const float *a, const float *b, int count);
float QuadraticPeak(float before, float middle, float after, float *height);

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

float TDPitchRefine(const float *samples, int count, float pitch, float *peak, float share)
{
	int range = round_to_int(pitch * share);
	float width, best, before, after, last, value, result, energy;
	int low, high, i, best_i, lag;

	if (range > 4)
		range = 4;
	width = (float)range;
	low = round_to_int(pitch - width);
	high = round_to_int(width + pitch);
	if (low < 8)
		low = 8;
	if (high > 160)
		high = 160;
	best = -3.402823466e+38f;
	best_i = 0;
	after = 0.0f;
	last = 0.0f;
	before = 0.0f;
	i = 0;
	do
	{
		value = ippNellyDotProd(samples, samples + low + i, count - low - i);
		if (value > best)
		{
			best = value;
			best_i = i;
			before = last;
		}
		else if (best_i == i - 1)
			after = value;
		last = value;
		i++;
	} while (low + i <= high);
	lag = best_i + low;
	if (lag > low && lag < high)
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
