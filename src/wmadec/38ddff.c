// Writes the samples of a block: the overlap is multiplied by a window from a table, 16 samples at a time.
// Returns 1 if the block does not fit this way, the general function takes over then.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

#define PUT_SAMPLE sample = round_float(value); if (sample < -32768) sample = -32768; else if (sample > 32767) sample = 32767; *out = (short)sample; 
#define FADE_IN { value2 = *spectrum++; low = (signs >> 15) & 0xffff0000 | *overlap; signs <<= 1; value = value2 * *window++ + low; sample = round_float(value); if (sample < -32768) sample = -32768; else if (sample > 32767) sample = 32767; *out = (short)sample; out += channels; overlap += channels; }
#define FADE_BACK { value2 = *--spectrum; low = (signs >> 15) & 0xffff0000 | *overlap; signs <<= 1; value = value2 * *window++ + low; sample = round_float(value); if (sample < -32768) sample = -32768; else if (sample > 32767) sample = 32767; *out = (short)sample; out += channels; overlap += channels; }

#define TIMES_16(x) x x x x x x x x x x x x x x x x

long __stdcall function_38ddff(s_codec *codec, s_channel *channel, short *to, short *count, dword size)
{
	long limit = codec->field_a0;
	long channels = codec->channel_count;
	float *spectrum = channel->spectrum_middle;
	long middle = codec->field_390;
	long last = codec->field_394;
	word *overlap = (word *)channel->field_48;
	const float *window = codec->window;
	long position = channel->position;
	long end = *count + position;
	short *out = to;
	word *bits;
	long done, left, signs, high, low, sample, n, i, rest;
	float value, value2;
	double wide;

	*count = 0;
	done = ((short *)overlap - channel->samples) >> (channels - 1);
	bits = (word *)channel->overlap + ((dword)(done + 15) >> 4);
	left = 16 - (done & 15);
	if (left == 16)
		signs = *bits++;
	else
		signs = bits[-1];
	if (position < limit)
	{
		n = limit < end ? limit : end;
		if (position < n)
		{
			n -= position;
			rest = n & 15;
			n >>= 4;
			*count = (short)(n * 16);
			position += n * 16;
			for (i = n; i > 0; i--)
			{
				signs <<= 16;
				TIMES_16(FADE_IN)
				signs = *bits++;
			}
			left = 16;
			if (rest != 0)
				return 1;
		}
	}
	if (position < middle)
	{
		n = middle < end ? middle : end;
		if (position < n)
		{
			n -= position;
			rest = n & 15;
			n >>= 4;
			*count += (short)(n * 16);
			position += n * 16;
			for (i = n; i > 0; i--)
			{
				signs <<= 16;
				TIMES_16(FADE_BACK)
				signs = *bits++;
			}
			left = 16;
			if (rest != 0)
				return 1;
		}
	}
	if (position < last)
	{
		n = last < end ? last : end;
		if (position < n)
		{
			for (; position < n; position++)
			{
				value = *--spectrum;
				PUT_SAMPLE
				out += channels;
				(*count)++;
			}
		}
	}
	if (left != 0)
		bits[-1] = (word)signs;
	if (codec->channel_count < 2 || (codec->channel_count == 2 && channel == &codec->channels[1]))
		codec->window = window;
	channel->spectrum_middle = spectrum;
	channel->position = (short)position;
	channel->field_48 = (short *)overlap;
	return 0;
}
