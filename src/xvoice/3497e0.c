// Low-rate speech codec: transform of a windowed frame whose middle becomes time zero.
// @flags /O2 /QIf
#include "nelly_lib.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

void ippNellyRealFft(float *data, int order);

void NellyFftCenter(const float *in, int count, float *out, int order)
{
	int half = count >> 1;
	int size = 1 << order;

	memcpy(out + size - half, in, half * sizeof(float));
	memcpy(out, in + half, (count - half) * sizeof(float));
	memset(out + (count - half), 0, (size - count) * sizeof(float));
	ippNellyRealFft(out, order);
}

// a window of which only the first half is stored
void SymWindowSignal(const float *in, const float *window, float *out, int count)
{
	int half = count >> 1;
	const float *in_end = in + count - 1;
	float *out_end = out + count - 1;

	for (; half > 0; half--)
	{
		*out++ = *in++ * *window;
		*out_end-- = *in_end-- * *window++;
	}
	if (count & 1)
		*out = *in * *window;
}

void NellyDemultiplex(const float *in, float *a, float *b, int count)
{
	for (; count > 0; count--)
	{
		*a++ = *in++;
		*b++ = *in++;
	}
}
