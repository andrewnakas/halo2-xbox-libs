// Low-rate speech codec: peaks of a spectrum.
// @flags /O2 /QIf
#include "nelly_lib.h"

void MagSq(const float *magnitude, const float *phase, int count, float *out);
void PeakPick(const float *values, int from, int to, int limit, int *peaks, int *count);
float QuadraticPeak(float before, float middle, float after, float *height);

void NellySTFTpeaks(const float *magnitude, const float *phase, float *envelope, float *heights, float *frequencies, int *count)
{
	int peaks[100];
	float frequency;
	int i, at;

	MagSq(magnitude, phase, 256, envelope);
	PeakPick(envelope, 0, 256, 100, peaks, count);
	for (i = 0; i < *count; i++)
	{
		at = peaks[i];
		frequencies[i] = at + QuadraticPeak(envelope[at - 1], envelope[at], envelope[at + 1], &heights[i]);
	}
	if (*count <= 3)
	{
		frequency = 7.0f;
		at = 7;
		for (i = 0; i < 36; i++)
		{
			frequencies[i] = frequency;
			heights[i] = envelope[at];
			frequency += 7.0f;
			at += 7;
		}
		*count = 36;
	}
}
