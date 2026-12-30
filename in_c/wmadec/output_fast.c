// How the samples of a decoded block are handed out in stereo.
//
// The C version of the assembly in src/wmadec/output_fast.c.
#include <math.h>
#include "decoder.h"

// Rounds to the nearest whole number, a half to the even one. As in the original one that does not fit into 32 bits, of either sign, becomes the
// lowest one.
static int32_t rounded(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (int32_t)rintf(value) : INT32_MIN;
}

static int16_t limited(int32_t value)
{
	return (int16_t)(value > INT16_MAX ? INT16_MAX : value < INT16_MIN ? INT16_MIN : value);
}

// Gives the next sample that is left from the block before: 16 bits in `overlap`, and above them the sign, so 17 bits in all.
static int32_t take_overlap(s_channel *channel)
{
	int index = (int)(channel->overlap_next - channel->overlap) / 2;
	int is_negative = channel->overlap_signs[index / 16] >> (15 - index % 16) & 1;
	int32_t old = *channel->overlap_next - (is_negative ? 0x10000 : 0);

	channel->overlap_next += 2;
	return old;
}

// Writes the next samples of both channels to `to`, left and right alternating. *count says how many are wanted of each channel, and gets how many
// were written: it stops where the overlap with the next block begins. Returns 0.
// In the first half of the block the output is read upward, then downward. Up to rise_end the block overlaps the one before: there its output is
// multiplied by a window that rises, and the end of that block, which was multiplied by one that falls, is added.
// Stands for stereo_write_samples_16 (0x38ea85). That one does the overlap in groups of 16 samples. If the number that is wanted of one half of an
// overlap is no multiple of 16, it hands over to another function for the rest of the stream; and if it is less than 16, it first runs on past the
// end of the buffer until the program crashes. The comments in src/wmadec/output_fast.c say more; the game only asks for multiples of 16. This one
// takes any number.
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
				// The sum is made without a sign, so that it may wrap around.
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
