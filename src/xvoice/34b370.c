// Low-rate speech codec: decoded samples from floating point to 16 bits, and what is kept for the next call.
// @flags /O2 /QIf
#include "nelly_lib.h"

void *memcpy(void *, const void *, unsigned int);

// to the nearest integer
#define ROUND(to, from) \
	__asm fld from \
	__asm fistp to

void PreOutputManagerSC(const float *in, int count, short *out)
{
	int i, k;
	float x;

	for (i = 0; i < count; i++)
	{
		x = in[i];
		ROUND(k, x)
		out[i] = (short)k;
	}
}

void PostOutputManagerSC(float *buffer, int *held, int count, short *out, short *written)
{
	int old = *held;
	int room, i, k;
	float x;

	if (old + count < 160)
	{
		*written = 0;
		for (i = 0; i < old; i++)
			buffer[i] = (float)out[i];
		if (count > old)
			*held = count;
		else
			*held = old;
	}
	else
	{
		*written = 160;
		out += old;
		room = 160 - old;
		for (i = 0; i < room; i++)
		{
			x = buffer[i];
			ROUND(k, x)
			out[i] = (short)k;
		}
		count -= room;
		memcpy(buffer, buffer + room, count * sizeof(float));
		*held = count;
	}
}
