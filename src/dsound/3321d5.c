// Two parts of the audio decoder that stand beside the voice library: the window of a block, and the values of a block
// at a low rate, with noise in the empty bands.
// @flags /O1 /Oi /Ob1
#define inline __inline
#include "xl.h"

void *__cdecl memset(void *, int, unsigned int);

// a product, always in parentheses of its own (as in the rest of the decoder)
#define TIMES(a, b) ((a) * (b))

typedef struct s_window_step { float field_0, field_4; float unknown_08[6]; float field_20; } s_window_step;
extern const s_window_step *const data_39b200[];   // by the size of the block / 128

typedef struct s_block_codec
{
	byte unknown_000[0x30];
	long has_noise;               // 0x30
	byte unknown_034[0x60 - 0x34];
	long block_samples;           // 0x60
	byte unknown_064[0x324 - 0x64];
	long first_line;              // 0x324
	long last_line;               // 0x328
	byte unknown_32c[0x340 - 0x32c];
	float noise_level;            // 0x340
	long gain;                    // 0x344
	byte unknown_348[0x354 - 0x348];
	const long *bands;            // 0x354, first lines of the bands
	float left[5];                // 0x358, the window's recursion at the two ends of the block
	float right[5];               // 0x36c
	long previous_size;           // 0x380
	long size;                    // 0x384
	long next_size;               // 0x388
	byte unknown_38c[0x3c4 - 0x38c];
	long noise_line;              // 0x3c4, from here on empty bands are filled as a whole
	byte unknown_3c8[0x408 - 0x3c8];
	long last_random;             // 0x408
	long seed;                    // 0x40c
	const float *windows[6];      // 0x410, for 2048, 1024 ... 64 samples
	const float *left_window;     // 0x428
	const float *right_window;    // 0x42c
} s_block_codec;

typedef struct s_block_channel
{
	const short *levels;          // 0x0
	dword unknown_04;
	const byte *is_empty;         // 0x8, one per band
	const float *band_levels;     // 0xc
	const long *band_gains;       // 0x10
	byte unknown_14[0x60 - 0x14];
	float *out;                   // 0x60
	dword unknown_64[2];
	float divisor;                // 0x6c
} s_block_channel;

long __stdcall prvAdaptTrigToSubframeConfig_XDS(s_block_codec *codec)
{
	const s_window_step *step;
	long size = codec->previous_size < codec->size ? codec->previous_size : codec->size;
	switch (size)
	{
	case 0x40:
		codec->left_window = codec->windows[5];
		break;
	case 0x80:
		codec->left_window = codec->windows[4];
		break;
	case 0x100:
		codec->left_window = codec->windows[3];
		break;
	case 0x200:
		codec->left_window = codec->windows[2];
		break;
	case 0x400:
		codec->left_window = codec->windows[1];
		break;
	case 0x800:
		codec->left_window = codec->windows[0];
		break;
	default:
		return 0x80040002;
	}
	step = data_39b200[size >> 7];
	codec->left[0] = step->field_0;
	codec->left[1] = step->field_4;
	codec->left[2] = -step->field_0;
	codec->left[3] = step->field_4;
	codec->left[4] = step->field_20 * 2.0f;

	size = codec->next_size >= codec->size ? codec->size : codec->next_size;
	switch (size)
	{
	case 0x800:
		codec->right_window = codec->windows[0] + 0x800;
		break;
	case 0x400:
		codec->right_window = codec->windows[1] + 0x400;
		break;
	case 0x200:
		codec->right_window = codec->windows[2] + 0x200;
		break;
	case 0x100:
		codec->right_window = codec->windows[3] + 0x100;
		break;
	case 0x80:
		codec->right_window = codec->windows[4] + 0x80;
		break;
	case 0x40:
		codec->right_window = codec->windows[5] + 0x40;
		break;
	default:
		return 0x80040002;
	}
	step = data_39b200[size >> 7];
	codec->right[0] = step->field_4;
	codec->right[1] = -step->field_0;
	codec->right[2] = step->field_4;
	codec->right[3] = step->field_0;
	codec->right[4] = step->field_20 * 2.0f;
	return 0;
}

float __stdcall function_38c0d5(long gain);

// the difference between two numbers of a linear congruential generator
__forceinline long next_number(long *seed)
{
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return *seed;
}

__forceinline long next_random(s_block_codec *codec)
{
	long x, random;
	x = next_number(&codec->seed) >> 2;
	x += x >> 2;
	random = x - codec->last_random;
	codec->last_random = x;
	return random;
}

long __stdcall prvInverseQuantizeLowRate_XDS(s_block_codec *codec, s_block_channel *channel, const float *weights)
{
	float gain = function_38c0d5(codec->gain);
	float factor = 1.0f / channel->divisor;
	const short *levels = channel->levels;
	float scale = TIMES(factor, gain);
	float *out = channel->out;
	long band = 0;
	long n = 0;
	const byte *is_empty = channel->is_empty;
	long i = 0;
	const long *band_gains = channel->band_gains;
	const float *band_levels = channel->band_levels;
	if (!codec->has_noise)
	{
		memset(out, 0, codec->first_line * sizeof(float));
		for (i = codec->first_line; i < codec->last_line; i++, n++)
			out[i] = TIMES(TIMES(levels[n], weights[i]), scale);
		memset(out + codec->last_line, 0, (codec->block_samples - codec->last_line) * sizeof(float));
	}
	else
	{
		long k;
		float last;
		float noise = TIMES(codec->noise_level, 1.86264515e-9f);
		long end = codec->first_line;
		for (; i < end; i++)
		{
			long random = next_random(codec);
			float value = TIMES(random, noise);
			out[i] = TIMES(TIMES(value, weights[codec->first_line]), scale);
		}
		end = codec->noise_line;
		for (; i < end; i++, n++)
		{
			long random = next_random(codec);
			float value = TIMES(random, noise);
			if (i >= codec->bands[band + 1])
				band++;
			out[i] = TIMES(TIMES(levels[n] + value, weights[i]), scale);
		}
		k = 0;
		if (i < codec->last_line)
		do
		{
			if (i >= codec->bands[band + 1])
				band++;
			end = codec->bands[band + 1] < codec->last_line ? codec->bands[band + 1] : codec->last_line;
			if (is_empty[band] == 1)
			{
				float level = TIMES(TIMES(TIMES(function_38c0d5(band_gains[k]), band_levels[k]), factor), 1.86264515e-9f);
				for (; i < end; i++)
				{
					float value = TIMES(next_random(codec), weights[i]);
					out[i] = TIMES(value, level);
				}
				k++;
			}
			else
			{
				if (codec->last_line < end)
					end = codec->last_line;
				for (; i < end; i++, n++)
				{
					long random = next_random(codec);
					float value = TIMES(random, noise);
					value += levels[n];
					out[i] = TIMES(TIMES(value, weights[i]), scale);
				}
			}
		} while (i < codec->last_line);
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
