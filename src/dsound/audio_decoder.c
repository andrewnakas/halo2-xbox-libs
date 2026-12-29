// Two functions of the audio decoder; all others stand in src/wmadec, and include/wmadec_lib.h explains the words of the decoder
// (block, line, band). Begin with codec_dequantize_low_rate: it turns the values of a block at a low bit rate into its spectrum.
// codec_choose_windows chooses the windows at the two ends of a block.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

// A product, always in parentheses of its own. Worded for the compiler: the parentheses decide the order in which it takes the
// factors.
#define TIMES(a, b) ((a) * (b))

#define k_noise_unit 1.862645149e-9f   // 2^-29: brings the random numbers to about -2.5 .. 2.5

// Chooses the windows with which a block fades in and out, and sets the oscillators that calculate the same curves. Where two
// blocks meet the smaller one gives the size. Returns 0, or k_decoder_bad_data for a size that no window has: only 64, 128 and so on
// up to 2048 samples have one.
// @retail 0x3321d5
long __stdcall codec_choose_windows(s_codec *codec)
{
	const float *table;           // sines and cosines for the smaller of the two blocks
	long size = codec->previous_size < codec->size ? codec->previous_size : codec->size;
	switch (size)
	{
	case 64:
		codec->rising_window = codec->windows[5];
		break;
	case 128:
		codec->rising_window = codec->windows[4];
		break;
	case 256:
		codec->rising_window = codec->windows[3];
		break;
	case 512:
		codec->rising_window = codec->windows[2];
		break;
	case 1024:
		codec->rising_window = codec->windows[1];
		break;
	case 2048:
		codec->rising_window = codec->windows[0];
		break;
	default:
		return k_decoder_bad_data;
	}
	// The curve is a quarter of a sine wave. Its first value lies half a step behind 0, so the value before it lies as far in front.
	table = g_sines_by_size[size >> 7];
	codec->rising.sine = table[_sin_1];
	codec->rising.cosine = table[_cos_1];
	codec->rising.old_sine = -table[_sin_1];
	codec->rising.old_cosine = table[_cos_1];
	codec->rising.step = table[_sin_2] * 2.0f;

	// the other end, against the next block
	size = codec->next_size >= codec->size ? codec->size : codec->next_size;
	switch (size)
	{
	case 2048:
		codec->falling_window = codec->windows[0] + 2048;
		break;
	case 1024:
		codec->falling_window = codec->windows[1] + 1024;
		break;
	case 512:
		codec->falling_window = codec->windows[2] + 512;
		break;
	case 256:
		codec->falling_window = codec->windows[3] + 256;
		break;
	case 128:
		codec->falling_window = codec->windows[4] + 128;
		break;
	case 64:
		codec->falling_window = codec->windows[5] + 64;
		break;
	default:
		return k_decoder_bad_data;
	}
	// the same curve backward
	table = g_sines_by_size[size >> 7];
	codec->falling.sine = table[_cos_1];
	codec->falling.cosine = -table[_sin_1];
	codec->falling.old_sine = table[_cos_1];
	codec->falling.old_cosine = table[_sin_1];
	codec->falling.step = table[_sin_2] * 2.0f;
	return 0;
}

// Returns a random number: 5/16 of the next number of a simple generator (a linear congruential one) less the same of the number
// before.
__forceinline long get_noise(s_codec *codec)
{
	long value, noise;

	codec->noise_seed = codec->noise_seed * 1664525 + 1013904223;
	value = codec->noise_seed >> 2;
	value += value >> 2;
	noise = value - codec->last_noise;
	codec->last_noise = value;
	return noise;
}

// Turns the values of a channel into its spectrum: each value times the weight of its line and the gain, divided by the largest
// weight. If the block has noise, every line gets some, and a band without values gets noise alone, at a level of its own. If it has
// none, the lines outside of the range from first_line to before last_line are 0. Always returns 0.
// @retail 0x332368
long __stdcall codec_dequantize_low_rate(s_codec *codec, s_channel *channel, float *weights)
{
	float gain_factor = decoder_gain_factor(codec->gain);
	float inverse_divisor = 1.0f / channel->divisor;
	const short *values = channel->values;
	float scale = TIMES(inverse_divisor, gain_factor);
	float *out = channel->output;
	long band = 0;
	long value_index = 0;         // of its own, because `values` leaves out the noise bands
	const byte *noise_flags = channel->noise_flags;
	long i = 0;
	const long *band_gains = channel->band_gains;
	const float *band_levels = channel->band_levels;
	if (!codec->has_noise)
	{
		memset(out, 0, codec->first_line * sizeof(float));
		for (i = codec->first_line; i < codec->last_line; i++, value_index++)
			out[i] = TIMES(TIMES(values[value_index], weights[i]), scale);
		memset(out + codec->last_line, 0, (codec->block_samples - codec->last_line) * sizeof(float));
	}
	else
	{
		long noise_band;          // of its own, because the levels and gains are only there for the noise bands
		float last_scale;
		float noise_scale = TIMES(codec->noise_level, k_noise_unit);
		long end = codec->first_line;
		// below first_line: only noise, with the weight of first_line
		for (; i < end; i++)
		{
			long random = get_noise(codec);
			float value = TIMES(random, noise_scale);
			out[i] = TIMES(TIMES(value, weights[codec->first_line]), scale);
		}
		// up to noise_line every band has values
		end = codec->noise_line;
		for (; i < end; i++, value_index++)
		{
			long random = get_noise(codec);
			float value = TIMES(random, noise_scale);
			if (i >= codec->band_edges[band + 1])
				band++;
			out[i] = TIMES(TIMES(values[value_index] + value, weights[i]), scale);
		}
		// from noise_line on band by band
		noise_band = 0;
		// Worded for the compiler: a plain `while` comes out differently.
		if (i < codec->last_line)
		do
		{
			if (i >= codec->band_edges[band + 1])
				band++;
			end = codec->band_edges[band + 1] < codec->last_line ? codec->band_edges[band + 1] : codec->last_line;
			if (noise_flags[band] == 1)
			{
				float level = TIMES(TIMES(TIMES(decoder_gain_factor(band_gains[noise_band]), band_levels[noise_band]), inverse_divisor), k_noise_unit);
				for (; i < end; i++)
				{
					float value = TIMES(get_noise(codec), weights[i]);
					out[i] = TIMES(value, level);
				}
				noise_band++;
			}
			else
			{
				if (codec->last_line < end)     // never true, because `end` was cut above. Worded for the compiler: the executable tests it again
					end = codec->last_line;
				for (; i < end; i++, value_index++)
				{
					long random = get_noise(codec);
					float value = TIMES(random, noise_scale);
					value += values[value_index];
					out[i] = TIMES(TIMES(value, weights[i]), scale);
				}
			}
		} while (i < codec->last_line);
		// from last_line on: only noise, with the weight of the line before it, the last one that has values
		end = codec->block_samples;
		last_scale = TIMES(scale, weights[codec->last_line - 1]);
		last_scale = TIMES(last_scale, noise_scale);
		for (; i < end; i++)
		{
			long random = get_noise(codec);
			out[i] = TIMES(random, last_scale);
		}
	}
	return 0;
}
