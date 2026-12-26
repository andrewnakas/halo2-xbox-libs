// Low-rate speech codec: the peaks of a spectrum that stand out from its envelope.
// @flags /O2 /QIf
#include "nelly_lib.h"

double ceil(double);
void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);

void PeakPick(const float *values, int from, int to, int limit, int *peaks, int *count);
void NellyDurbin(const float *correlation, int order, float *coefficients, float *reflections, float *error);
void BandExpand(const float *in, float *out, int order, float factor);
void ippNellyRealFft(float *data, int order);
void ippNellyRealInverseFft(float *data, int order, int flag);

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

static __inline float square(float value)
{
	return value * value;
}

// correlation from 32 values of the spectrum
static void function_3568b0(const float *magnitudes, int count, float *correlation, int order)
{
	float data[66];
	float width = count / 32.0f;
	int step = round_to_int(width * 32768.0f);
	int n, i;

	data[0] = 0.0f;
	data[1] = 0.0f;
	n = 2;
	for (i = 1; i < 32; i++)
	{
		data[n++] = magnitudes[(i * step + 0x4000) >> 15];
		data[n++] = 0.0f;
	}
	data[n++] = 0.0f;
	data[n] = 0.0f;
	ippNellyRealInverseFft(data, 6, 2);
	memcpy(correlation, data, (order + 1) * sizeof(float));
}

// what a filter does to each value of the spectrum
static void function_356aa0(const float *filter, int order, float *envelope, int count)
{
	float data[66];
	int step, i, at;
	float value, width;
	int used;

	memcpy(data, filter, (order + 1) * sizeof(float));
	used = order + 1;
	memset(&data[used], 0, (66 - used) * sizeof(float));
	ippNellyRealFft(data, 6);
	width = 32.0f / count;
	step = round_to_int(width * 32768.0f);
	for (i = 0; i < count - 1; i++)
	{
		at = ((i * step + 0x4000) >> 15) * 2;
		value = data[at];
		envelope[i] = value * value;
		value = data[at + 1];
		envelope[i] += value * value;
	}
	at = ((i * step + 0x4000) >> 15) * 2;
	if (at >= 64)
		envelope[i] = envelope[i - 1];
	else
	{
		value = data[at];
		envelope[i] = value * value;
		value = data[at + 1];
		envelope[i] += value * value;
	}
}

void SelectPeaks(const float *magnitudes, int count, int *peaks, int *peak_count, float value)
{
	float envelope[97];
	float reflections[7];
	float correlation[8];
	float filter[7];
	float error, minimum;
	int order, i, n, at;

	PeakPick(magnitudes, 0, 0x61, 0x30, peaks, peak_count);
	order = (int)ceil(count * 0.052083332f);
	if (order > 7)
		order = 7;
	function_3568b0(magnitudes, count, correlation, order);
	correlation[0] *= 1.000000954f;
	NellyDurbin(correlation, order, filter, reflections, &error);
	BandExpand(filter, filter, order, 0.98f);
	function_356aa0(filter, order, envelope, count);
	error *= 0.2f;
	minimum = value * 0.00065536f;
	n = 0;
	for (i = 0; i < *peak_count; i++)
	{
		at = peaks[i];
		if (at < count && envelope[at] * magnitudes[at] >= error && magnitudes[at] > minimum)
			peaks[n++] = at;
	}
	peaks[n] = 0x7fff;
	peaks[n + 1] = 0x7fff;
	peaks[n + 2] = 0x7fff;
	peaks[n + 3] = 0x7fff;
	*peak_count = n;
}
