// Two functions of the audio decoder; all others stand in src/wmadec. Begin with codec_dequantize_low_rate: it turns the
// values of a block at a low bit rate into its spectrum. codec_choose_windows chooses the windows at the two ends of
// a block.
// @flags /O1 /Oi /Ob1
#define inline __inline
#include "xl.h"
#include "layout_checks.h"

void *__cdecl memset(void *, int, unsigned int);

// A product, always in parentheses of its own, as in the rest of the decoder: they decide the order in which the compiler takes the
// factors.
#define TIMES(a, b) ((a) * (b))

#define k_decoder_failed  0x80040002
#define k_noise_unit      1.86264515e-9f   // 2^-29: brings the random numbers to about -2.5 .. 2.5

// A window lets a block fade in and out, so that it blends into its neighbors: a rising and a falling part of a sine curve. Its
// values come from an oscillator: each new sine is the one before the last plus step * cosine, and the cosine accordingly.
typedef struct s_window_oscillator { float sine, cosine, old_sine, old_cosine, step; } s_window_oscillator;
CHECK_SIZE(s_window_oscillator, 0x14);

// The first values for a window of `size` samples: the beginning of an entry of g_sines_by_size.
typedef struct s_window_start
{
	float sine, cosine;           // 0x0, of pi / (4 * size), half a step
	float unknown_08[6];
	float step_sine;              // 0x20, of pi / (2 * size), a whole step
} s_window_start;
CHECK_SIZE(s_window_start, 0x24);
extern const s_window_start *const g_sines_by_size[];   // by the size / 128

// The decoder's state and a channel of it, as far as these two functions use them. The whole records are s_codec and s_channel in
// include/wmadec_lib.h.
typedef struct s_codec
{
	byte unknown_000[0x30];
	long has_noise;               // 0x30
	byte unknown_034[0x60 - 0x34];
	long block_samples;           // 0x60
	byte unknown_064[0x324 - 0x64];
	long first_line;              // 0x324, the part of the spectrum that has values
	long last_line;               // 0x328
	byte unknown_32c[0x340 - 0x32c];
	float noise_level;            // 0x340
	long gain;                    // 0x344, in decibels
	byte unknown_348[0x354 - 0x348];
	const long *band_edges;       // 0x354, first lines of the bands
	s_window_oscillator rising;   // 0x358, at the beginning of the block
	s_window_oscillator falling;  // 0x36c, at its end
	long previous_size;           // 0x380, of the blocks in samples
	long size;                    // 0x384
	long next_size;               // 0x388
	byte unknown_38c[0x3c4 - 0x38c];
	long noise_line;              // 0x3c4, from here on a band without values is filled with noise
	byte unknown_3c8[0x408 - 0x3c8];
	long last_noise;              // 0x408
	long noise_seed;              // 0x40c
	const float *windows[6];      // 0x410, for 2048, 1024 ... 64 samples
	const float *rising_window;   // 0x428, the first value of the table
	const float *falling_window;  // 0x42c, the end of the table
} s_codec;
CHECK_SIZE(s_codec, 0x430);

typedef struct s_channel
{
	const short *values;          // 0x0, as they were read, without those of the empty bands
	dword unknown_04;
	const byte *is_empty;         // 0x8, by band: 1 = without values
	const float *band_levels;     // 0xc, of the empty bands
	const long *band_gains;       // 0x10, of the empty bands, in decibels
	byte unknown_14[0x60 - 0x14];
	float *spectrum;              // 0x60
	dword unknown_64[2];
	float divisor;                // 0x6c, of all values
} s_channel;
CHECK_SIZE(s_channel, 0x70);

// Chooses the windows at the two ends of a block and sets their oscillators. Where two blocks meet the smaller one gives the size.
// Fails for a size that no window has.
// @retail 0x3321d5
long __stdcall codec_choose_windows(s_codec *codec)
{
	const s_window_start *start;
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
		return k_decoder_failed;
	}
	start = g_sines_by_size[size >> 7];
	codec->rising.sine = start->sine;
	codec->rising.cosine = start->cosine;
	codec->rising.old_sine = -start->sine;
	codec->rising.old_cosine = start->cosine;
	codec->rising.step = start->step_sine * 2.0f;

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
		return k_decoder_failed;
	}
	start = g_sines_by_size[size >> 7];
	codec->falling.sine = start->cosine;
	codec->falling.cosine = -start->sine;
	codec->falling.old_sine = start->cosine;
	codec->falling.old_cosine = start->sine;
	codec->falling.step = start->step_sine * 2.0f;
	return 0;
}

// Returns the factor of a gain in decibels: 10 ^ (gain / 20) from 18 on, below that a rough value for each eight decibels. Stands
// in src/wmadec.
float __stdcall decoder_gain_factor(long gain);

// Returns the next number of a linear congruential generator, a simple source of random numbers.
__forceinline long next_number(long *seed)
{
	*seed = *seed * 1664525 + 1013904223;
	return *seed;
}

// Returns a random number: 5/16 of the generator's new number less the same of the one before.
__forceinline long next_random(s_codec *codec)
{
	long scaled_noise, random;
	scaled_noise = next_number(&codec->noise_seed) >> 2;
	scaled_noise += scaled_noise >> 2;
	random = scaled_noise - codec->last_noise;
	codec->last_noise = scaled_noise;
	return random;
}

// Turns the values of a channel into its spectrum: each value times the weight of its line and the gain. The lines of the
// spectrum are its frequencies; a band is a group of neighboring lines. If the block has noise, every line gets some, and a band
// without values gets noise alone, at a level of its own. If it has none, the lines below the first and from the last one on are
// 0. Always returns 0.
// @retail 0x332368
long __stdcall codec_dequantize_low_rate(s_codec *codec, s_channel *channel, const float *weights)
{
	float gain = decoder_gain_factor(codec->gain);
	float factor = 1.0f / channel->divisor;
	const short *values = channel->values;
	float scale = TIMES(factor, gain);
	float *out = channel->spectrum;
	long band = 0;
	long value_index = 0;         // of its own, because `values` leaves out the empty bands
	const byte *is_empty = channel->is_empty;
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
		long empty_band_index;    // of its own, because the levels and gains are only there for the empty bands
		float last;
		float noise = TIMES(codec->noise_level, k_noise_unit);
		long end = codec->first_line;
		// below the first line: only noise, with the first weight
		for (; i < end; i++)
		{
			long random = next_random(codec);
			float value = TIMES(random, noise);
			out[i] = TIMES(TIMES(value, weights[codec->first_line]), scale);
		}
		// up to here every band has values
		end = codec->noise_line;
		for (; i < end; i++, value_index++)
		{
			long random = next_random(codec);
			float value = TIMES(random, noise);
			if (i >= codec->band_edges[band + 1])
				band++;
			out[i] = TIMES(TIMES(values[value_index] + value, weights[i]), scale);
		}
		// from here on band by band
		empty_band_index = 0;
		if (i < codec->last_line)
		do
		{
			if (i >= codec->band_edges[band + 1])
				band++;
			end = codec->band_edges[band + 1] < codec->last_line ? codec->band_edges[band + 1] : codec->last_line;
			if (is_empty[band] == 1)
			{
				float level = TIMES(TIMES(TIMES(decoder_gain_factor(band_gains[empty_band_index]), band_levels[empty_band_index]), factor), k_noise_unit);
				for (; i < end; i++)
				{
					float value = TIMES(next_random(codec), weights[i]);
					out[i] = TIMES(value, level);
				}
				empty_band_index++;
			}
			else
			{
				if (codec->last_line < end)     // never true: `end` was cut above. The executable tests it again
					end = codec->last_line;
				for (; i < end; i++, value_index++)
				{
					long random = next_random(codec);
					float value = TIMES(random, noise);
					value += values[value_index];
					out[i] = TIMES(TIMES(value, weights[i]), scale);
				}
			}
		} while (i < codec->last_line);
		// above the last line: only noise, with the last weight
		end = codec->block_samples;
		last = TIMES(scale, weights[codec->last_line - 1]);
		last = TIMES(last, noise);
		for (; i < end; i++)
		{
			long random = next_random(codec);
			out[i] = TIMES(random, last);
		}
	}
	return 0;
}
