// Low-rate speech codec: how voiced a frame is, from the peaks of its spectrum.
// @flags /O2
#include "nelly_lib.h"

double log10(double);

int __stdcall ippsMinIndx_32f(const float *values, int count, float *value, int *index);
void ScaleAndCompress(const float *in, int count, float scale, float *out);
void NellySquareLawPeaks(float *heights, float *frequencies, int count, float limit, float *peak_heights, float *peak_frequencies, int *peak_count);
void NellyRefineC0(float pitch, float *heights, float *frequencies, int count, float *, float *refined, float *error);

static __inline float square(float value)
{
	return value * value;
}

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

// 0 to 1 for a signal to noise ratio between two limits
static float function_349d00(float low, float high, float error)
{
	float ratio;

	if (error <= 0.0f)
		error = 1e-06f;
	else if (error >= 1.0f)
		error = 0.999998987f;
	ratio = (float)log10(1.0f - error) * -10.0f;
	if (ratio < low)
		return 0.0f;
	if (ratio > high)
		return 1.0f;
	return (ratio - low) / (high - low);
}

float ModifyPv(float peak, float voicing, float previous_voicing, float pitch, float previous_pitch)
{
	float result;

	if (peak <= 0.01f)
		result = 0.0f;
	else
		result = voicing;
	if (peak >= 0.449999988f)
	{
		peak -= 0.449999988f;
		if (peak * (pitch * 0.5f) < 1.0f)
			peak += 0.071428575f;
		if (peak > result)
			result = peak;
	}
	if (previous_voicing > result && previous_voicing >= 0.071428575f)
	{
		if (previous_pitch * 1.25f > pitch && previous_pitch * 0.8f < pitch)
			result = result * 0.7f + previous_voicing * 0.3f;
		if (result < 0.071428575f)
			result += 0.071428575f;
	}
	return result;
}

void NellySTCVoicing(float *state, float *envelope, float *pitch, float *voicing, float *heights, float *frequencies, int count)
{
	float peak_frequencies[100];
	float peak_heights[100];
	float scaled[256];
	float old = *pitch;
	float spacing = 512.0f / old;
	float limit = old * 0.16796875f;
	float top, height, height_2, refined, unknown, error, ratio, result;
	int number, bins, used, i, k, peak_count;

	number = limit >= 0.0f ? (int)limit : (int)(limit - 1.0f);
	if (number < 5)
		number = 5;
	top = (number + 0.125f) * spacing;
	if (top > 160.0f)
		top = 160.0f;
	bins = round_to_int(top) + 1;
	for (i = 0; i < count; i++)
	{
		if (frequencies[i] > top)
			break;
	}
	used = i;
	if (used > 0)
	{
		ippsMinIndx_32f(heights, used, &height, &i);
		ippsMinIndx_32f(envelope, bins, &height_2, &i);
		if (height <= height_2)
			height = height_2;
		ScaleAndCompress(heights, used, height, heights);
		ScaleAndCompress(envelope, bins, height, scaled);
		for (k = 0; k < used; k++)
		{
			int at = round_to_int(frequencies[k]);

			if (heights[k] < scaled[at])
			{
				ratio = square(heights[k] / scaled[at]);
				heights[k] = square(ratio) * heights[k];
			}
		}
		NellySquareLawPeaks(heights, frequencies, used, 54.4f, peak_heights, peak_frequencies, &peak_count);
		NellyRefineC0(old, peak_heights, peak_frequencies, peak_count, &unknown, &refined, &error);
	}
	else
	{
		refined = old;
		error = 0.0f;
	}
	result = function_349d00(4.5f - *state * 0.5f, 13.0f, error);
	*state = result;
	*pitch = refined;
	*voicing = result;
}
