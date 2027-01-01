// Chat codec: decoded samples from floating point to 16 bits, and what is kept for the next call.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memcpy(void *, const void *, unsigned int);

// Rounds samples to 16 bits.
static __forceinline void samples_round(const float *in, int count, short *out)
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

// Rounds the saved floating-point samples to 16-bit values at the start of the next output frame.
// @retail 0x34b370
void output_give_held(const float *in, int count, short *out)
{
	samples_round(in, count, out);
}

// Completes the frame of 160 samples that output_give_held has begun, and holds the rest of the new ones back. `written` gets
// 160, or 0 if there are not enough.
// @retail 0x34b3b0
void output_give_new(float *buffer, int *held, int count, short *out, short *written)
{
	int old = *held;
	int room, i, rest;

	if (old + count < k_chat_codec_frame)     // never: every call brings 160
	{
		*written = 0;
		for (i = 0; i < old; i++)
			buffer[i] = (float)out[i];
		rest = old;
		if (count > old)
			rest = count;
	}
	else
	{
		*written = k_chat_codec_frame;
		out += old;
		room = k_chat_codec_frame - old;
		samples_round(buffer, room, out);
		rest = count - room;
		memcpy(buffer, buffer + room, rest * sizeof(float));
	}
	*held = rest;
}
