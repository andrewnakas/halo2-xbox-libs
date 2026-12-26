// Low-rate speech codec: post filter, envelope from a cepstrum, filter from reflection coefficients.
// @flags /O2 /QIf
#include "nelly_lib.h"

void *memset(void *, int, unsigned int);

float fLog2(float value);
void ippNellyRealFft(float *data, int order);
int __stdcall ippsMinIndx_32f(const float *values, int count, float *value, int *index);

extern const float *const data_4652dc;  // cosine, 256 values for a circle

void PostFilter(float *magnitude, float gain, const float *reflection)
{
	float envelope[5];
	float before, after, product, base, k, square, twice, level, change;
	int index, new_index;
	int i, part, n, m;

	ippsMinIndx_32f(magnitude, 64, &before, &index);
	product = 1.0f;
	for (part = 1; part < 12; part++)
		product *= 1.0f - reflection[part] * reflection[part];
	base = gain - fLog2(product) * 0.5f;
	k = reflection[0];
	square = k * k + 1.0f;
	twice = reflection[0] * -2.0f;
	for (n = 0, part = 0; n <= 4; n++)
	{
		k = twice * data_4652dc[part] + square;
		part += 32;
		envelope[n] = base - fLog2(k) * 0.5f;
	}
	for (i = 1; i < 64; i++)
	{
		part = i >> 4;
		level = (envelope[part + 1] - envelope[part]) * ((i & 15) * 0.0625f) + envelope[part];
		change = (magnitude[i] - level) * 0.5f;
		if (change > 0.263034403f)
			change = 0.263034403f;
		else
			change = change > -1.0f ? change : -1.0f;
		if (i < 16)
		{
			level = i * 0.0625f;
			change *= level;
		}
		magnitude[i] += change;
	}
	ippsMinIndx_32f(magnitude, 64, &after, &new_index);
	change = before - after;
	for (i = 0; i < 64; i++)
		magnitude[i] += change;
}

void NellyCsToEnv(const float *cepstrum, int count, int order, float *spectrum)
{
	int size = 1 << order;
	int i, k;

	memset(spectrum, 0, (size + 2) * sizeof(float));
	spectrum[0] = cepstrum[0];
	for (i = 1, k = size - 1; i < count; i++, k--)
	{
		spectrum[i] = cepstrum[i] * 1.69314718f;
		spectrum[k] = cepstrum[i] * 0.306852818f;
	}
	ippNellyRealFft(spectrum, order);
}

void NellyKsToAs(const float *reflection, float *filter, int order)
{
	float work[19];
	float *before, *swap;
	float k;
	int i, j, n;

	filter[0] = 1.0f;
	if (order & 1)
	{
		before = filter;
		filter = work;
	}
	else
		before = work;
	for (i = 0; i < order; i++)
	{
		swap = filter;
		filter = before;
		before = swap;
		k = reflection[i];
		filter[i + 1] = -k;
		for (j = 1, n = i; j <= i; j++, n--)
			filter[j] = before[j] - k * before[n];
	}
}
