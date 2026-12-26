// Low-rate speech codec: decoded samples from floating point to 16 bits, and what is kept for the next call.
// @flags /O2 /QIf
#include "nelly_lib.h"

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

void PreOutputManagerSC(const float *in, int count, short *out)
{
	int i;

	for (i = 0; i < count; i++)
		out[i] = (short)round_to_int(in[i]);
}

void PostOutputManagerSC(float *buffer, int *held, int count, short *out, short *written)
{
	int old = *held;
	int room, i;

	if (old + count < 160)
	{
		*written = 0;
		for (i = 0; i < old; i++)
			buffer[i] = (float)out[i];
		*held = count > old ? count : old;
	}
	else
	{
		*written = 160;
		out += old;
		room = 160 - old;
		for (i = 0; i < room; i++)
			out[i] = (short)round_to_int(buffer[i]);
		count -= room;
		for (i = 0; i < count; i++)
			buffer[i] = buffer[room + i];
		*held = count;
	}
}
