// How the samples of a decoded block are handed out in stereo.
//
// The C version of the assembly in src/wmadec/output_fast.c.
#include <math.h>
#include "decoder.h"

// Rounds to the current mode (normally nearest, ties to even). NaN and values outside the signed 32-bit range give INT32_MIN.
static int32_t rounded(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (int32_t)rintf(value) : INT32_MIN;
}

static int16_t limited(int32_t value)
{
	return (int16_t)(value > INT16_MAX ? INT16_MAX : value < INT16_MIN ? INT16_MIN : value);
}

// Reads a signed 17-bit sample and skips the other channel. The sign bits run from high to low in each word.
// A set sign bit contributes -2^16 to the unsigned low word.
static int32_t take_overlap(s_channel *channel)
{
	int index = (int)(channel->overlap_next - channel->overlap) / 2;
	int is_negative = channel->overlap_signs[index / 16] >> (15 - index % 16) & 1;
	int32_t old = *channel->overlap_next - (is_negative ? 0x10000 : 0);

	channel->overlap_next += 2;
	return old;
}

// Writes interleaved left and right samples up to `fall_begin`. On entry *count is the request per channel. On return it is the number written.
// Returns 0. Read forward to the midpoint, then backward. Before `rise_end`, fade in the new block and add the previous block's fading tail.
// Stands for stereo_write_samples_16 (0x38ea85). The original processes the overlap in groups of 16 samples.
// If a partial group remains in the overlap, the original calls write_samples with the count so far. This version writes the remainder.
int stereo_write_samples_16(s_codec *codec, int16_t *to, int16_t *count)
{
	int position = codec->channels[0].position, first = position, end = position + *count, i;

	if (end > codec->fall_begin)
	{
		end = codec->fall_begin;
	}
	for (; position < end; position++)
	{
		for (i = 0; i < 2; i++)
		{
			s_channel *channel = &codec->channels[i];
			float output = position < codec->half_block ? *channel->output_next++ : *--channel->output_next;

			if (position < codec->rise_end)
			{
				// Add modulo 2^32 before clipping to signed 16 bits.
				uint32_t old = (uint32_t)take_overlap(channel);

				*to++ = limited((int32_t)((uint32_t)rounded(output * *codec->rising_window) + old));
			}
			else
			{
				*to++ = limited(rounded(output));
			}
		}
		if (position < codec->rise_end)
		{
			codec->rising_window++;
		}
	}
	*count = (int16_t)(position > first ? position - first : 0);
	codec->channels[0].position = codec->channels[1].position = position;
	return 0;
}
