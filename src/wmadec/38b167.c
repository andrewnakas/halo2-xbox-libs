// The decoder's state: memory, the bands of each block size, how a block meets its neighbours, the step size,
// the values of the low rates, and the output of samples.
// @flags /O1 /Oi /Ob1
// @symbol __CIpow 0x372d48
// @symbol _memmove 0x320890
#include "wmadec_lib.h"

void *__cdecl memmove(void *, const void *, unsigned int);
double __cdecl pow(double, double);
#pragma intrinsic(pow)

extern const word data_39b67c[25];      // the edges of the critical bands in Hz
extern const float data_39b430[];       // step sizes: 10 ^ ((n + 18) / 20) divided by a power of two
extern const float data_39b630[];       // powers of two from 16 on
extern const float data_39b248[];       // weights: 10 ^ (-n / 20) times a power of two

long __stdcall function_39091b(s_codec *codec, s_channel *channel, long *values);
void __stdcall prvAdaptTrigToSubframeConfig_XDS(s_codec *codec);

#define LOG2(r, x) for (r = 0; (dword)(x) >> r > 1; r++)

// the same helper as in 38f400.c: every source file has its own copy, the linker keeps one
static dword __stdcall function_3901a2(float value)
{
	__asm cvttss2si eax, value
}

void __stdcall function_38b167(void *memory)
{
	byte *bytes = (byte *)memory;

	if (bytes != 0)
		free(bytes - bytes[-1]);
}

dword function_38b17f(void)
{
	return 0;
}

void __stdcall function_38b182(dword a, dword b, dword c)
{
}

void *__stdcall function_38b185(dword size)
{
	return malloc(size);
}

void __stdcall function_38b192(void *memory)
{
	free(memory);
}

s_codec *function_38b19f(void)
{
	s_codec *codec = (s_codec *)malloc(sizeof(s_codec));
	dword *pair;

	if (codec == 0)
		return 0;
	memset(&codec->gain, 0, sizeof(codec->gain));
	codec->packet_number = 0;
	codec->field_8 = 0;
	codec->field_0c = 0;
	codec->field_10 = 0;
	codec->field_14 = 0;
	codec->packet_bits = 0;
	codec->run = 0;
	codec->level = 0;
	codec->is_negative = 0;
	codec->last_index = 0;
	codec->band_end = 0;
	codec->field_30 = 0;
	codec->bits_per_sample = 0.0f;
	codec->bits_per_line = 0.0f;
	codec->noise_bits = 9;
	codec->noise_mask = 0x1ff;
	codec->field_44 = 0;
	codec->status = 0;
	codec->field_4c = 0;
	codec->field_50 = 0;
	codec->sample_rate = 0;
	codec->channel_count = 0;
	codec->block_samples = 0;
	codec->has_packet_headers = 0;
	codec->field_68 = 0;
	codec->block_index = 0;
	codec->field_78 = 1;
	codec->field_7c = 0;
	codec->max_blocks = 1;
	codec->field_84 = 0;
	codec->field_88 = 0;
	codec->field_8c = 0;
	codec->size_count = 0;
	codec->size_index = 0;
	codec->field_98 = 0;
	codec->field_9c = 0;
	codec->field_a0 = 0;
	memset(&codec->blocks, 0, sizeof(s_blocks));
	memset(&codec->next_blocks, 0, sizeof(s_blocks));
	memset(&codec->later_blocks, 0, sizeof(s_blocks));
	codec->frame_bits = 0;
	codec->field_318 = 0;
	codec->frame_samples = 0;
	codec->field_320 = 0;
	codec->first_line = 0;
	codec->last_line = 0;
	codec->frame_first_line = 0;
	codec->frame_last_line = 0;
	codec->field_334 = 0;
	codec->field_338 = 0;
	codec->table_index = 0;
	codec->field_340 = 0.04f;
	codec->field_344 = 0x40;
	codec->field_348 = 0.5f;
	codec->scale = 0.0f;
	codec->field_350 = 0;
	codec->band_edges = 0;
	codec->sine = 0.0f;
	codec->cosine = 0.0f;
	codec->old_sine = 0.0f;
	codec->field_3c8 = 1;
	codec->old_cosine = 0.0f;
	codec->windows[0] = 0;
	codec->windows[1] = 0;
	codec->step = 0.0f;
	codec->windows[2] = 0;
	codec->windows[3] = 0;
	codec->windows[4] = 0;
	codec->field_36c = 0.0f;
	codec->windows[5] = 0;
	codec->window = 0;
	codec->old_window = 0;
	codec->field_370 = 0.0f;
	codec->field_380 = 0;
	codec->field_384 = 0;
	codec->field_388 = 0;
	codec->field_374 = 0.0f;
	codec->field_38c = 0;
	codec->field_390 = 0;
	codec->field_394 = 0;
	codec->field_378 = 0.0f;
	codec->field_398 = 0;
	codec->field_39c = 0;
	codec->channels = 0;
	codec->field_37c = 0.0f;
	codec->spectra = 0;
	codec->field_3a8 = 0;
	codec->band_counts = 0;
	codec->noise_frequency = 0.0f;
	codec->all_band_edges = 0;
	codec->samples = 0;
	codec->samples_to_drop = 0;
	codec->field_3c0 = 0;
	codec->field_3c4 = 0;
	codec->field_3cc = 0;
	codec->field_3d0 = 0;
	codec->field_3d4 = 0;
	codec->field_3d8 = 0;
	codec->field_3dc = 0;
	codec->field_3e0 = 0;
	codec->field_3e4 = 0;
	codec->frame_count = 0;
	codec->field_404 = 0;
	codec->dequantize = function_39091b;
	codec->field_3f0 = 0;
	codec->field_3f4 = 0;
	pair = (dword *)&codec->field_408;
	pair[0] = 0;
	pair[1] = 0;
	return codec;
}

#define RELEASE(memory) \
	if ((memory) != 0) \
		function_38b192(memory); \
	(memory) = 0

void __stdcall function_38b43f(s_codec *codec)
{
	RELEASE(codec->channels);
	RELEASE(codec->samples);
	function_38b167(codec->spectra);
	RELEASE(codec->field_3e4);
	codec->field_3e0 = 0;
	RELEASE(codec->band_counts);
	RELEASE(codec->all_band_edges);
	RELEASE(codec->field_3a8);
	RELEASE(codec->field_3cc);
	RELEASE(codec->field_3d0);
	RELEASE(codec->field_3d4);
	RELEASE(codec->field_3d8);
	RELEASE(codec->field_3dc);
	RELEASE(codec->field_39c);
	function_38b192(codec);
}

void __stdcall function_38b555(s_codec *codec)
{
	long *edges = codec->all_band_edges;
	float period = 1.0f / codec->sample_rate;
	long i, k, n, size, edge, is_known;
	float scale;

	if (codec->field_44 == 1)
	{
		edges[0] = 0;
		for (i = 0; i < 25; i++)
		{
			edge = function_3901a2(data_39b67c[i] * codec->field_318 * period + 0.5f);
			edges[i + 1] = edge;
			if (edge > codec->field_318 / 2)
			{
				edges[i + 1] = codec->field_318 / 2;
				codec->band_counts[0] = i + 1;
				break;
			}
		}
	}
	else
	{
		for (i = 0; i < codec->size_count; i++)
		{
			edges[0] = 0;
			size = codec->field_318 / (1 << i);
			is_known = 1;
			if (codec->sample_rate >= 44100)
			{
				if (size == 0x400)
				{
					codec->band_counts[i] = 17;
					edges[1] = 5;
					edges[2] = 12;
					edges[3] = 18;
					edges[4] = 25;
					edges[5] = 34;
					edges[6] = 46;
					edges[7] = 54;
					edges[8] = 63;
					edges[9] = 86;
					edges[10] = 102;
					edges[11] = 123;
					edges[12] = 149;
					edges[13] = 179;
					edges[14] = 221;
					edges[15] = 279;
					edges[16] = 360;
					edges[17] = 512;
				}
				else if (size == 0x200)
				{
					codec->band_counts[i] = 15;
					edges[1] = 5;
					edges[2] = 11;
					edges[3] = 17;
					edges[4] = 23;
					edges[5] = 31;
					edges[6] = 37;
					edges[7] = 43;
					edges[8] = 51;
					edges[9] = 62;
					edges[10] = 74;
					edges[11] = 89;
					edges[12] = 110;
					edges[13] = 139;
					edges[14] = 180;
					edges[15] = 256;
				}
				else if (size == 0x100)
				{
					codec->band_counts[i] = 12;
					edges[1] = 4;
					edges[2] = 9;
					edges[3] = 12;
					edges[4] = 16;
					edges[5] = 21;
					edges[6] = 26;
					edges[7] = 37;
					edges[8] = 45;
					edges[9] = 55;
					edges[10] = 70;
					edges[11] = 90;
					edges[12] = 128;
				}
				else
					is_known = 0;
			}
			else if (codec->sample_rate >= 32000)
			{
				if (size == 0x400)
				{
					codec->band_counts[i] = 16;
					edges[1] = 6;
					edges[2] = 13;
					edges[3] = 20;
					edges[4] = 29;
					edges[5] = 41;
					edges[6] = 55;
					edges[7] = 74;
					edges[8] = 101;
					edges[9] = 141;
					edges[10] = 170;
					edges[11] = 205;
					edges[12] = 246;
					edges[13] = 304;
					edges[14] = 384;
					edges[15] = 496;
					edges[16] = 512;
				}
				else if (size == 0x200)
				{
					codec->band_counts[i] = 15;
					edges[1] = 5;
					edges[2] = 10;
					edges[3] = 15;
					edges[4] = 20;
					edges[5] = 28;
					edges[6] = 37;
					edges[7] = 50;
					edges[8] = 70;
					edges[9] = 85;
					edges[10] = 102;
					edges[11] = 123;
					edges[12] = 152;
					edges[13] = 192;
					edges[14] = 248;
					edges[15] = 256;
				}
				else if (size == 0x100)
				{
					codec->band_counts[i] = 11;
					edges[1] = 4;
					edges[2] = 9;
					edges[3] = 14;
					edges[4] = 19;
					edges[5] = 25;
					edges[6] = 35;
					edges[7] = 51;
					edges[8] = 76;
					edges[9] = 96;
					edges[10] = 124;
					edges[11] = 128;
				}
				else
					is_known = 0;
			}
			else if (codec->sample_rate >= 22050)
			{
				if (size == 0x200)
				{
					codec->band_counts[i] = 14;
					edges[1] = 5;
					edges[2] = 12;
					edges[3] = 18;
					edges[4] = 25;
					edges[5] = 34;
					edges[6] = 46;
					edges[7] = 63;
					edges[8] = 86;
					edges[9] = 102;
					edges[10] = 123;
					edges[11] = 149;
					edges[12] = 179;
					edges[13] = 221;
					edges[14] = 256;
				}
				else if (size == 0x100)
				{
					codec->band_counts[i] = 10;
					edges[1] = 5;
					edges[2] = 11;
					edges[3] = 17;
					edges[4] = 23;
					edges[5] = 31;
					edges[6] = 43;
					edges[7] = 62;
					edges[8] = 89;
					edges[9] = 110;
					edges[10] = 128;
				}
				else
					is_known = 0;
			}
			else
				is_known = 0;
			if (is_known == 0)
			{
				n = 1;
				scale = size * period;
				k = 0;
				do
				{
					edge = function_3901a2((data_39b67c[k++] * scale + 2.0f) * 0.25f) << 2;
					if (edge > edges[n - 1])
					{
						edges[n] = edge;
						n++;
					}
				} while (k < 25 && edges[n - 1] <= size / 2);
				edges[n - 1] = size / 2;
				codec->band_counts[i] = n - 1;
			}
			else
			{
				for (k = 0; k < codec->band_counts[i]; k++)
					edges[k + 1] = (edges[k + 1] + 2) / 4 * 4;
			}
			edges += 26;
		}
	}
	codec->band_edges = codec->all_band_edges;
	codec->field_350 = codec->band_counts[0];
}

// writes samples of one channel: the overlap is windowed by an oscillator, the rest is copied
long __stdcall function_38baf0(s_codec *codec, s_channel *channel, short *to, short *count, long unused)
{
	long channels = codec->channel_count;
	long is_changed = 0;
	long limit = codec->field_a0;
	long middle = codec->field_390;
	long last = codec->field_394;
	float sine = channel->sine;
	float cosine = channel->cosine;
	float old_sine = channel->old_sine;
	float old_cosine = channel->old_cosine;
	float step = channel->step;
	float *spectrum = channel->spectrum_middle;
	word *overlap = (word *)channel->field_48;
	long position = channel->position;
	short *out = to;
	long end = position + *count;
	float next_sine, next_cosine, value;
	double wide;
	long done, left, signs, high, sample, n;
	short *bits;

	*count = 0;
	done = ((short *)overlap - channel->samples) >> (channels - 1);
	bits = channel->overlap + ((dword)(done + 15) >> 4);
	left = 16 - (done & 15);
	if (left == 16)
		signs = *bits++;
	else
		signs = bits[-1];
	if (position < limit)
	{
		n = limit < end ? limit : end;
		for (; position < n; position++)
		{
			is_changed = 1;
			if (left == 0)
			{
				signs = *bits++;
				left = 16;
			}
			high = signs & 0x8000 ? 0xffff0000 : 0;
			signs <<= 1;
			left--;
			wide = -sine;
			value = (float)wide * *spectrum++ + (*overlap | high);
			sample = round_float(value);
			if (sample < -32768)
				sample = -32768;
			else if (sample > 32767)
				sample = 32767;
			*out = (short)sample;
			overlap += channels;
			out += channels;
			(*count)++;
			next_sine = cosine * step;
			next_sine += old_sine;
			next_cosine = (float)(step * (double)sine);
			next_cosine = old_cosine - next_cosine;
			old_sine = sine;
			sine = next_sine;
			old_cosine = cosine;
			cosine = next_cosine;
		}
	}
	if (position < middle)
	{
		n = middle < end ? middle : end;
		for (; position < n; position++)
		{
			is_changed = 1;
			if (left == 0)
			{
				signs = *bits++;
				left = 16;
			}
			high = signs & 0x8000 ? 0xffff0000 : 0;
			signs <<= 1;
			left--;
			value = (*overlap | high) + sine * *--spectrum;
			sample = round_float(value);
			if (sample < -32768)
				sample = -32768;
			else if (sample > 32767)
				sample = 32767;
			*out = (short)sample;
			overlap += channels;
			out += channels;
			(*count)++;
			next_sine = cosine * step;
			next_sine += old_sine;
			next_cosine = (float)(step * (double)sine);
			next_cosine = old_cosine - next_cosine;
			old_sine = sine;
			sine = next_sine;
			old_cosine = cosine;
			cosine = next_cosine;
		}
	}
	if (position < last)
	{
		n = last < end ? last : end;
		for (; position < n; position++)
		{
			value = *--spectrum;
			sample = round_float(value);
			if (sample < -32768)
				sample = -32768;
			else if (sample > 32767)
				sample = 32767;
			*out = (short)sample;
			out += channels;
			(*count)++;
		}
	}
	if (left != 0)
		bits[-1] = (short)signs;
	if (is_changed)
	{
		channel->sine = sine;
		channel->cosine = cosine;
		channel->old_sine = old_sine;
		channel->old_cosine = old_cosine;
	}
	channel->spectrum_middle = spectrum;
	channel->position = (short)position;
	channel->field_48 = (short *)overlap;
	return 0;
}

long __stdcall function_38bdfe(s_codec *codec)
{
	long result = 0;
	long *size = &codec->next_blocks.sizes[codec->block_index];
	long index, before, after, current;
	s_channel *channel;

	current = *size;
	codec->field_384 = current;
	if (codec->next_blocks.count > 1)
	{
		LOG2(index, codec->frame_samples / current);
		codec->size_index = index;
		if (index >= codec->size_count)
		{
			result = 0x80040002;
			goto done;
		}
		codec->field_350 = codec->band_counts[index];
		codec->band_edges = codec->all_band_edges + 26 * index;
	}
	else
	{
		codec->size_index = 0;
		codec->field_350 = codec->band_counts[0];
		codec->band_edges = codec->all_band_edges;
	}
	codec->first_line = codec->frame_first_line * *size / codec->frame_samples;
	codec->last_line = codec->frame_last_line * *size / codec->frame_samples;
	codec->field_9c = *size;
	codec->field_98 = codec->field_9c * 2;
	codec->field_a0 = codec->field_9c / 2;
	codec->block_samples = codec->field_9c;
	channel = &codec->channels[0];
	channel->field_20 = codec->last_line - codec->first_line;
	channel->output = channel->spectrum = codec->spectra + (codec->frame_samples - codec->field_9c);
	if (codec->channel_count == 2)
	{
		channel = &codec->channels[1];
		channel->field_20 = codec->channels[0].field_20;
		channel->output = channel->spectrum = codec->spectra + (codec->frame_samples * 2 - codec->field_9c);
	}
	if (codec->field_30 == 1)
	{
		codec->field_3c4 = function_3901a2(((float)codec->field_98 * codec->noise_frequency) / ((float)codec->sample_rate) + 0.5f);
		if (codec->field_3c4 > codec->block_samples)
			codec->field_3c4 = codec->block_samples;
		codec->field_3c0 = codec->field_3cc[codec->size_index];
	}
	if (codec->block_index > 0)
		before = codec->next_blocks.sizes[codec->block_index - 1];
	else
		before = codec->blocks.sizes[codec->blocks.count - 1];
	codec->field_380 = before;
	if (codec->block_index < codec->next_blocks.count - 1)
		after = codec->next_blocks.sizes[codec->block_index + 1];
	else
		after = codec->later_blocks.sizes[0];
	codec->field_388 = after;
	if (codec->field_380 >= codec->field_384)
	{
		codec->field_38c = 0;
		codec->field_390 = codec->field_384;
	}
	else
	{
		codec->field_38c = (codec->field_384 - codec->field_380) / 2;
		codec->field_390 = (codec->field_384 + codec->field_380) / 2;
	}
	if (codec->field_388 >= codec->field_384)
	{
		codec->field_394 = codec->field_9c;
		codec->field_398 = codec->field_98;
	}
	else
	{
		codec->field_394 = (codec->field_384 - codec->field_388) / 2 + codec->field_9c;
		codec->field_398 = (codec->field_384 + codec->field_388) / 2 + codec->field_9c;
	}
	prvAdaptTrigToSubframeConfig_XDS(codec);
done:
	return result;
}

void __stdcall function_38c069(s_codec *codec, long rate)
{
	if (rate < 5)
		codec->noise_bits = 13;
	else if (rate < 15)
		codec->noise_bits = 13;
	else if (rate < 32)
		codec->noise_bits = 12;
	else if (rate < 40)
		codec->noise_bits = 11;
	else if (rate < 45)
		codec->noise_bits = 10;
	else if (rate < 55)
		codec->noise_bits = 9;
	else
		codec->noise_bits = 9;
	codec->noise_mask = (1 << codec->noise_bits) - 1;
}

static __forceinline float times_power(double value, long power)
{
	return (float)value * data_39b630[power];
}

// Returns the factor of a gain in decibels: 10 ^ (step / 20) from 18 on, below that a rough value for each eight decibels.
// @retail 0x38c0d5
float __stdcall decoder_gain_factor(long step)
{
	if (step < 0x12)
	{
		if (step < 0)
			return 0.382943869f / (1 << ((-step >> 3) + 1));
		return 0.869439781f * (1 << ((step >> 3) + 1));
	}
	if (step < 0x92)
		return times_power(data_39b430[step - 0x12], step >> 3);
	return (float)pow(10.0, step * 0.05f);
}

float __stdcall function_38c146(s_codec *codec, s_channel *channel, long band)
{
	long n = channel->field_34 - channel->field_4[band];

	if (n >= 0x48)
		n = 0x47;
	return data_39b248[n] / (1 << (n >> 2)) * codec->gain;
}

long __stdcall function_38c180(s_codec *codec, s_decoder *decoder, s_channel *channel, dword *size)
{
	long result;
	float *spectrum = channel->spectrum;
	short *position = &codec->field_74;
	long *band_end = &codec->band_end;
	long *edges;
	long ratio, shift, bands, n, i, k;
	float weight, value;

	if (codec->field_7c <= 0)
	{
		result = 0x80040002;
		goto done;
	}
	if (codec->next_blocks.sizes[codec->block_index] <= 0)
	{
		result = 0x80040002;
		goto done;
	}
	ratio = (codec->field_7c << 12) / codec->next_blocks.sizes[codec->block_index];
	LOG2(shift, ratio);
	LOG2(n, codec->frame_samples / codec->field_7c);
	edges = codec->all_band_edges + 26 * n;
	LOG2(n, codec->frame_samples / codec->field_7c);
	bands = codec->band_counts[n];
	i = 0;
	codec->level = 0;
	codec->last_index = channel->field_20 - 1;
	*band_end = -1;
	while ((*position * ratio) >> 12 >= edges[i + 1])
		i++;
	result = codec->field_3f4(decoder, channel, size);
	if (result < 0)
		goto done;
	*position += (short)codec->run + 1;
	while (*position < codec->last_index && i < bands)
	{
		while ((*position * ratio) >> 12 >= edges[i + 1])
			i++;
		if (i >= bands)
			break;
		if (*position == *band_end)
		{
			value = (float)codec->level * weight;
			weight = function_38c146(codec, channel, i);
		}
		else
		{
			weight = function_38c146(codec, channel, i);
			value = (float)((double)codec->level * weight);
		}
		if (shift > 12)
			*band_end = (edges[i + 1] + (1 << (shift - 13))) >> (shift - 12);
		else
			*band_end = edges[i + 1] << (12 - shift);
		(*band_end)--;
		if (*band_end > codec->last_index)
			*band_end = codec->last_index;
		for (;;)
		{
			spectrum[*position] = codec->is_negative ? -value : value;
			result = codec->field_3f4(decoder, channel, size);
			if (result < 0)
				goto done;
			*position += (short)codec->run + 1;
			if (*position >= *band_end)
				break;
			value = (float)codec->level * weight;
		}
		i++;
	}
	if (*position == codec->last_index)
	{
		if (*position >= *band_end)
		{
			while (i - 1 < bands && (*position * ratio) >> 12 >= edges[i])
				i++;
			i--;
			if (i <= bands)
				weight = function_38c146(codec, channel, i);
		}
		value = (float)codec->level * weight;
		spectrum[*position] = codec->is_negative ? -value : value;
	}
	n = codec->first_line;
	for (k = 0; k < n; k++)
		((long *)spectrum)[k] = 0;
	memset(spectrum + codec->last_line, 0, (codec->block_samples - codec->last_line) * sizeof(float));
done:
	return result;
}

void __stdcall function_38c440(s_codec *codec)
{
	long is_silent = 1;
	long i;

	if (codec->next_blocks.field_90 == 0)
		is_silent = 0;
	for (i = 0; i < codec->channel_count; i++)
	{
		if (codec->channels[i].is_coded == 0)
			is_silent = 0;
	}
	if (is_silent)
	{
		for (i = 0; i < codec->channel_count; i++)
		{
			if (codec->channels[i].field_28 != 0)
				is_silent = 0;
		}
	}
	codec->field_4c = 0;
	if (is_silent)
		codec->samples_to_drop = codec->field_318;
	else
	{
		codec->samples_to_drop = codec->field_9c;
		codec->field_4c = 1;
	}
}

// drops the first samples of the output
void __stdcall function_38c4c0(s_codec *codec, word *count, word size, byte *to)
{
	if (*count > codec->samples_to_drop)
	{
		memmove(to, to + codec->samples_to_drop * size, (*count - codec->samples_to_drop) * size);
		*count -= (word)codec->samples_to_drop;
		codec->samples_to_drop = 0;
	}
	else
	{
		codec->samples_to_drop -= *count;
		*count = 0;
	}
}
