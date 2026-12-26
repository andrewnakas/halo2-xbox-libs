// The coded parts of a block: run and level pairs, the header of a block (sizes, noise bands, exponents), the exponents
// spread over blocks of other sizes, the energies of the noise bands, and where the noise begins for a sample rate.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sqrt(double);

extern const word data_392b80[], data_3929b8[];
extern const word data_394928[], data_39c008[], data_39c370[];
extern const word data_392c18[], data_39b898[], data_39bc50[];
extern const word data_396928[], data_39f6d8[], data_39fb30[];
extern const word data_395f70[], data_39ec78[], data_39f1a8[];
extern const word data_394fc8[], data_39dbb8[], data_39e418[];
extern const word data_3932e8[], data_39c6d8[], data_39d148[];
extern const word data_39b67c[];
extern const float data_39b248[], data_39b364[];

// the number of the highest bit
#define GET_LOG(log, value) for (log = 0; (dword)(value) >> log > 1; log++)

// 10^(x/20) from two tables
__forceinline float get_power(long x)
{
	if (x <= 0)
	{
		if (x < -72)
			x = -71;
		return data_39b248[-x] / (float)(1 << (-x >> 2));
	}
	if (x >= 50)
		x = 50;
	return data_39b364[x] * (float)(1 << (x >> 2));
}

long __stdcall function_38f400(s_codec *codec, short *to, short *count, dword size)
{
	long result;
	long i;

	for (i = 0; i < codec->channel_count; i++)
	{
		result = function_38ddff(codec, &codec->channels[i], to + i, count, size);
		if (result != 0)
		{
			codec->field_3f8 = function_38ca0c;
			return function_38ca0c(codec, to, count, size);
		}
	}
	return result;
}

long __stdcall function_38f46b(s_decoder *decoder, s_channel *channel, dword *size)
{
	s_codec *codec = decoder->codec;
	long result = 0;
	dword rest = 0, code = 0, value;
	word n;

	switch (decoder->field_20)
	{
	case 0:
		result = function_392447(channel->code_lengths, &decoder->bits, &value, &code, &rest);
		if (result < 0)
			break;
		result = function_38d1cd(&decoder->bits, value);
		if (result < 0)
			break;
		if (code == 0)
		{
	case 3:
			decoder->field_20 = 3;
			n = (word)codec->frame_bits + (word)codec->noise_bits + 1;
			result = function_38d15e(&decoder->bits, n);
			if (result < 0)
				break;
			result = function_38d2e5(&decoder->bits, n, &value);
			if (result < 0)
				break;
			n = (word)decoder->codec->frame_bits + 1;
			codec->level = (short)(value >> n);
			codec->is_negative = (value & 1) - 1;
			codec->run = ((short)(0xffffffff >> (32 - n)) >> 1) & ((short)value >> 1) & 0x7fffffff;
			decoder->field_20 = 0;
		}
		else if (code == 1)
		{
			codec->level = 0;
			codec->last_index = -1;
			codec->band_end = -1;
			codec->run = channel->field_20 - codec->field_74 - 1;
		}
		else
		{
			result = function_38d1cd(&decoder->bits, 1);
			if (result < 0)
				break;
			codec->run = channel->table_18[code - 2] & 0x7fffffff;
			codec->level = channel->table_1c[code - 2];
			codec->is_negative = (rest >> 31) - 1;
		}
		break;
	}
	return result;
}

long __stdcall function_38f5c2(s_decoder *decoder, s_channel *channel, long first, long end, dword *size)
{
	short *values = channel->field_0;
	s_codec *codec = decoder->codec;
	short *position = &codec->field_74;
	long result = 0;

	while (*position < end)
	{
		result = function_38f46b(decoder, channel, size);
		if (result < 0)
			break;
		codec->level = ((word)codec->level ^ (word)codec->is_negative) - (word)codec->is_negative;
		if (*position + codec->run >= end)
		{
			result = 0x80040002;
			break;
		}
		*position += (short)codec->run;
		values[*position] = codec->level;
		(*position)++;
		decoder->field_20 = 0;
	}
	return result;
}

void __stdcall function_38f63f(s_decoder *decoder, s_channel *channel)
{
	s_codec *codec = decoder->codec;

	if (codec->table_index == 3)
	{
		if (codec->field_338 == 1)
		{
			channel->code_lengths = data_394928;
			channel->table_18 = data_39c008;
			channel->table_1c = data_39c370;
		}
		else
		{
			channel->code_lengths = data_392c18;
			channel->table_18 = data_39b898;
			channel->table_1c = data_39bc50;
		}
	}
	else if (codec->table_index == 1)
	{
		if (codec->field_338 == 1)
		{
			channel->code_lengths = data_396928;
			channel->table_18 = data_39f6d8;
			channel->table_1c = data_39fb30;
		}
		else
		{
			channel->code_lengths = data_395f70;
			channel->table_18 = data_39ec78;
			channel->table_1c = data_39f1a8;
		}
	}
	else if (codec->table_index == 2)
	{
		if (codec->field_338 == 1)
		{
			channel->code_lengths = data_394fc8;
			channel->table_18 = data_39dbb8;
			channel->table_1c = data_39e418;
		}
		else
		{
			channel->code_lengths = data_3932e8;
			channel->table_18 = data_39c6d8;
			channel->table_1c = data_39d148;
		}
	}
}

long __stdcall function_38f70e(s_decoder *decoder, dword *size)
{
	s_codec *codec = decoder->codec;
	short *number = &decoder->channel;
	short *index = &decoder->field_26;
	long result = 0;
	long is_coded = codec->next_blocks.is_coded[codec->block_index];
	s_channel *channel;
	byte *indices;
	float *weights;
	float values[10];
	dword value;
	dword n;
	short i, count;

	while (*number < codec->channel_count)
	{
		channel = &codec->channels[*number];
		if (channel->is_coded)
		{
			if (is_coded == 1)
			{
				indices = (byte *)channel->field_68;
				while (*index < 10)
				{
					if (*index == 0 || *index == 8 || *index == 9)
						n = 3;
					else
						n = 4;
					result = function_38d2e5(&decoder->bits, n, &value);
					if (result < 0)
						goto done;
					indices[*index] = (byte)value;
					*size += n;
					(*index)++;
				}
				function_3919e6(codec, indices, values, 10);
				result = function_391ca6(codec, values, channel);
				if (result < 0)
					goto done;
			}
			else if (codec->block_index > 0)
				function_390887(codec, channel);
		}
		else if (is_coded == 1)
		{
			weights = (float *)channel->field_2c;
			channel->field_6c = 1.0f;
			count = (short)codec->block_samples;
			for (i = 0; i < count; i++)
				weights[i] = 1.0f;
		}
		else if (codec->block_index > 0)
			function_390887(codec, channel);
		*index = 0;
		(*number)++;
	}
done:
	return result;
}

long __stdcall function_38f83c(s_decoder *decoder, dword *size)
{
	s_codec *codec = decoder->codec;
	short *number = &decoder->channel;
	short *index = &decoder->field_26;
	long result = 0;
	s_channel *channel;
	byte *bands;
	long *levels;
	long *edge;
	long first, last;
	dword value, count, code;

	switch (decoder->header_state)
	{
	case 2:
		while (*number < codec->channel_count)
		{
			channel = &codec->channels[*number];
			result = function_38d15e(&decoder->bits, codec->field_350 - codec->field_3c0);
			if (result < 0)
				goto done;
			if (channel->is_coded)
			{
				bands = channel->field_8;
				bands[0] = 0;
				channel->field_20 = codec->field_3c4 - codec->first_line;
				for (;;)
				{
					edge = &codec->band_edges[*index];
					first = codec->field_3c4 > edge[0] ? codec->field_3c4 : edge[0];
					if (first >= codec->last_line)
						break;
					last = codec->last_line < edge[1] ? codec->last_line : edge[1];
					result = function_38d2e5(&decoder->bits, 1, &value);
					if (result < 0)
						goto done;
					bands[*index] = (byte)value;
					(*size)++;
					if (bands[*index])
						bands[0]++;
					else
						channel->field_20 += last - first;
					(*index)++;
				}
				if (*index < codec->field_350)
					bands[*index] = 0;
			}
			else
				channel->field_20 = 0;
			*index = (short)codec->field_3c0;
			(*number)++;
		}
		decoder->header_state = 3;
		*number = 0;
		*index = 0;
	case 3:
		while (*number < codec->channel_count)
		{
			channel = &codec->channels[*number];
			if (channel->is_coded)
			{
				bands = channel->field_8;
				levels = (long *)channel->field_10;
				if (bands[0] > 0)
				{
					if (*index == 0)
					{
						result = function_38d2e5(&decoder->bits, 7, &value);
						if (result < 0)
							goto done;
						levels[0] = value - 19;
						(*index)++;
						*size += 7;
					}
					while (*index < bands[0])
					{
						result = function_392447(data_392b80, &decoder->bits, &count, &code, 0);
						if (result < 0)
							goto done;
						result = function_38d1cd(&decoder->bits, count);
						if (result < 0)
							goto done;
						levels[*index] = levels[*index - 1] + code - 18;
						(*index)++;
					}
				}
			}
			*index = 0;
			(*number)++;
		}
	}
done:
	return result;
}

void __stdcall function_38fa5c(s_decoder *decoder)
{
	s_codec *codec;
	s_channel *channel;
	float energies[25];
	float *weights, *to, *p;
	float sum, value, scale;
	byte *bands, *band;
	long *edge;
	long i, j, n;
	long first, last, begin, end;
	byte count;

	for (i = 0; i < decoder->codec->channel_count; i++)
	{
		codec = decoder->codec;
		if (codec->channels[i].is_coded)
		{
			channel = &codec->channels[i];
			to = (float *)channel->field_c;
			weights = (float *)channel->field_68;
			bands = channel->field_8;
			count = 0;
			first = codec->field_3c4;
			last = codec->last_line;
			band = bands + codec->field_3c0;
			edge = codec->band_edges + codec->field_3c0;
			for (;;)
			{
				begin = *edge;
				if (first > begin)
					begin = first;
				if (begin >= last)
					break;
				edge++;
				end = last < *edge ? last : *edge;
				if (*band == 1)
				{
					n = end - begin;
					sum = 0.0f;
					p = &weights[begin];
					for (j = 0; j < n; j++)
					{
						value = *p++;
						sum += value * value;
					}
					energies[count++] = sum / n;
				}
				band++;
			}
			for (j = 0; j < count - 1; j++)
				to[j] = (float)sqrt(energies[j] / energies[count - 1]);
			if (count > 0)
				to[count - 1] = 1.0f;
			*bands = count;
		}
	}
}

long __stdcall function_38fb92(s_decoder *decoder, dword *size)
{
	s_codec *codec = decoder->codec;
	long block = 0, first = 0, second = 0;
	long result = 0;
	dword value;
	short *p;
	long bits, i, j, is_silent, largest, count;
	short k;
	long *is_coded, *values;
	s_channel *channel;

	switch (decoder->header_state)
	{
	case 0:
		if (codec->field_68)
		{
			GET_LOG(i, codec->max_blocks);
			GET_LOG(j, i);
			bits = j + 1;
			result = function_38d15e(&decoder->bits, 12);
			if (result < 0)
				goto done;
			if (codec->field_78)
			{
				result = function_38d2e5(&decoder->bits, bits, &value);
				if (result < 0)
					goto done;
				first = codec->frame_samples / (1 << value);
				result = function_38d2e5(&decoder->bits, bits, &value);
				if (result < 0)
					goto done;
				second = codec->frame_samples / (1 << value);
				codec->field_78 = 0;
				if (first < codec->field_88 || first > codec->frame_samples || second < codec->field_88 || second > codec->frame_samples)
					return 0x80040002;
			}
			result = function_38d2e5(&decoder->bits, bits, &value);
			if (result < 0)
				goto done;
			block = codec->frame_samples / (1 << value);
			if (block < codec->field_88 || block > codec->frame_samples)
				return 0x80040002;
		}
		result = function_38aaef(decoder, block, first, second);
		if (result < 0)
			goto done;
		result = function_38bdfe(codec);
		if (result < 0)
			goto done;
		if (codec->channel_count == 1)
		{
			result = function_38d2e5(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->channels[0].is_coded = value;
			is_silent = codec->channels[0].is_coded == 0;
		}
		else if (codec->channel_count == 2)
		{
			result = function_38d2e5(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->field_338 = value;
			result = function_38d2e5(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->channels[0].is_coded = value;
			result = function_38d2e5(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			codec->channels[1].is_coded = value;
			is_silent = (codec->channels[1].is_coded == 0) & (codec->channels[0].is_coded == 0);
			function_38f63f(decoder, &codec->channels[1]);
		}
		codec->field_344 = 1;
		if (is_silent)
		{
			if (codec->field_334 == 0)
				result = function_38f70e(decoder, size);
			if (result < 0)
				goto done;
			break;
		}
		decoder->header_state = 1;
	case 1:
		result = function_38d15e(&decoder->bits, 21);
		if (result < 0)
			goto done;
		for (;;)
		{
			result = function_38d2e5(&decoder->bits, 7, &value);
			if (result < 0)
				goto done;
			if (value != 0x7f)
				break;
			codec->field_344 += value;
		}
		codec->field_344 += value;
		function_38c069(codec, codec->field_344);
		decoder->channel = 0;
		decoder->field_26 = (short)codec->field_3c0;
		decoder->header_state = 2;
	case 2:
	case 3:
		if (codec->field_30 == 1)
		{
			result = function_38f83c(decoder, size);
			if (result < 0)
				goto done;
		}
		decoder->header_state = 4;
	case 4:
		result = function_38d15e(&decoder->bits, 1);
		if (result < 0)
			goto done;
		channel = &codec->channels[0];
		count = channel->field_20;
		p = (short *)codec->spectra + (codec->frame_samples * 2 - count);
		channel->field_0 = p;
		memset(p, 0, count * 2);
		if (codec->channel_count == 2)
		{
			channel = &codec->channels[1];
			count = channel->field_20;
			p = (short *)codec->spectra + (codec->frame_samples * 4 - count);
			channel->field_0 = p;
			memset(p, 0, count * 2);
		}
		is_coded = &codec->next_blocks.is_coded[codec->block_index];
		*is_coded = 1;
		if (codec->field_68 && codec->next_blocks.count > 1)
		{
			result = function_38d2e5(&decoder->bits, 1, &value);
			if (result < 0)
				goto done;
			*is_coded = value;
			(*size)++;
		}
		decoder->channel = 0;
		decoder->field_26 = 0;
		decoder->header_state = 5;
	case 5:
		is_coded = &codec->next_blocks.is_coded[codec->block_index];
		if (codec->field_334 == 1)
		{
			while (decoder->channel < codec->channel_count)
			{
				channel = &codec->channels[decoder->channel];
				if (channel->is_coded)
				{
					values = channel->field_4;
					if (*is_coded == 1)
					{
						if (codec->field_44 == 1)
						{
							result = function_38d2e5(&decoder->bits, 5, &value);
							if (result < 0)
								goto done;
							values[0] = value + 10;
							*size += 5;
							decoder->field_26++;
						}
						while (decoder->field_26 < codec->field_350)
						{
							dword code;

							result = function_392447(data_3929b8, &decoder->bits, &value, &code, 0);
							if (result < 0)
								goto done;
							result = function_38d1cd(&decoder->bits, value);
							if (result < 0)
								goto done;
							code -= 60;
							values[decoder->field_26] = (decoder->field_26 == 0 ? 36 : values[decoder->field_26 - 1]) + code;
							decoder->field_26++;
						}
						codec->field_7c = codec->next_blocks.sizes[codec->block_index];
						decoder->field_26 = 0;
					}
					if (*is_coded != 0)
					{
						largest = values[0];
						for (k = 1; k < codec->field_350; k++)
						{
							if (values[k] > largest)
								largest = values[k];
						}
						channel->field_34 = largest;
					}
				}
				else if (*is_coded == 1)
				{
					memset(channel->field_4, 0, codec->field_350 * sizeof(long));
					channel->field_34 = 0;
				}
				decoder->channel++;
			}
		}
		else
		{
			result = function_38f70e(decoder, size);
			if (result < 0)
				goto done;
			if (codec->field_30 == 1)
				function_38fa5c(decoder);
		}
	}
	decoder->header_state = 6;
done:
	return result;
}

long __stdcall function_390118(s_decoder *decoder, s_channel *channel, dword *size)
{
	long result = 0;

	if (channel->is_coded)
		result = function_38f5c2(decoder, channel, 0, channel->field_20, size);
	return result;
}

long __stdcall function_390138(s_decoder *decoder, s_channel *channels, dword *size)
{
	s_codec *codec = decoder->codec;
	long result = 0;

	while (decoder->channel < codec->channel_count)
	{
		result = function_390118(decoder, &channels[decoder->channel], size);
		if (result < 0)
			break;
		if (codec->field_44 == 1)
		{
			*size += decoder->bits.bits_left & 7;
			decoder->bits.bits_left -= decoder->bits.bits_left & 7;
		}
		decoder->codec->field_74 = 0;
		decoder->channel++;
	}
	return result;
}

dword __stdcall function_3901a2(float value)
{
	__asm cvttss2si eax, value
}

// the exponents of a block of another size, turned into the weights of the noise bands of this block
void __stdcall function_3901ab(s_codec *codec, s_channel *channel, long *edges, long *old_edges, s_block_ratio ratio)
{
	float *to = (float *)channel->field_c;
	byte *bands = channel->field_8;
	long *levels = channel->field_4;
	byte *band;
	long *edge;
	long old_levels[10];
	float energies[10];
	long is_same, first_band, old_last, first, last;
	long begin, end, middle, old_middle, old_end, old_begin, i, j, k;
	float a, b;
	byte count = 0;

	if (ratio.log == 6 || (codec->field_44 != 1 && codec->sample_rate >= 32000 && codec->sample_rate < 44100))
		is_same = 1;
	else
		is_same = 0;
	first_band = codec->field_3c0;
	j = 0;
	i = 0;
	if (is_same == 0)
		old_last = ((codec->block_samples << ratio.log) >> 6) * codec->frame_last_line / codec->frame_samples;
	first = codec->field_3c4;
	last = codec->last_line;
	band = bands + first_band;
	edge = edges + first_band;
	for (;;)
	{
		begin = *edge > first ? *edge : first;
		if (begin >= last)
			break;
		if (*band == 1)
		{
			old_begin = (begin << ratio.log) >> 6;
			while (old_edges[i + 1] <= old_begin)
				i++;
			if (is_same)
				old_levels[count] = levels[i];
			else
			{
				end = last < edge[1] ? last : edge[1];
				old_middle = old_edges[i + 1] < old_last ? old_edges[i + 1] : old_last;
				old_end = (end << ratio.log) >> 6 < old_last ? (end << ratio.log) >> 6 : old_last;
				while (old_edges[j + 1] <= old_end - 1)
					j++;
				if (j == i)
				{
					a = get_power(levels[i]);
					energies[count] = a * a;
				}
				else
				{
					if (ratio.log > 6)
						middle = (old_middle + (1 << (ratio.log - 7))) >> (ratio.log - 6);
					else
						middle = old_middle << (6 - ratio.log);
					a = get_power(levels[i]);
					b = get_power(levels[j]);
					energies[count] = ((middle - begin) * a * a + (end - middle) * b * b) / (end - begin);
				}
			}
			count++;
		}
		band++;
		edge++;
	}
	for (k = 0; k < count - 1; k++)
	{
		if (is_same)
			to[k] = get_power(old_levels[k] - old_levels[count - 1]);
		else
			to[k] = (float)sqrt(energies[k] / energies[count - 1]);
	}
	if (count > 0)
		to[count - 1] = 1.0f;
	*bands = count;
}

// chooses the frequency above which noise takes the place of the values, and the first noise band of each block size
long __stdcall function_390507(s_codec *codec)
{
	long rate = codec->sample_rate;
	float half = codec->sample_rate * 0.5f;
	float scale;
	long *edges;
	long i, j, line;

	codec->field_30 = 1;
	codec->noise_frequency = half;
	if (codec->field_44 == 1)
	{
		if (rate == 22050)
		{
			if (codec->bits_per_line >= 1.16f)
				codec->field_30 = 0;
			else if (codec->bits_per_line >= 0.72f)
				codec->noise_frequency = half * 0.7f;
			else
				codec->noise_frequency = half * 0.6f;
		}
		else if (rate == 44100)
		{
			if (codec->bits_per_line >= 0.61f)
				codec->field_30 = 0;
			else
				codec->noise_frequency = half * 0.4f;
		}
		else if (rate == 16000)
		{
			if (codec->bits_per_sample <= 0.5f)
				codec->noise_frequency = half * 0.3f;
			else
			{
				codec->field_3c8 = 3;
				codec->noise_frequency = half * 0.5f;
			}
		}
		else if (rate == 11025)
		{
			codec->noise_frequency = half * 0.7f;
			if (codec->bits_per_sample >= 0.9f)
				codec->field_3c8 = 3;
		}
		else if (rate == 8000)
		{
			if (codec->bits_per_sample <= 0.625f)
				codec->noise_frequency = half * 0.5f;
			else if (codec->bits_per_sample <= 0.75f)
				codec->noise_frequency = half * 0.65f;
			else
				codec->field_30 = 0;
		}
		else
		{
			if (codec->bits_per_sample >= 0.8f)
				codec->noise_frequency = half * 0.75f;
			else if (codec->bits_per_sample >= 0.6f)
				codec->noise_frequency = half * 0.6f;
			else
				codec->noise_frequency = half * 0.5f;
		}
	}
	else
	{
		if (rate >= 44100)
		{
			if (codec->bits_per_line >= 0.61f)
				codec->field_30 = 0;
			else
				codec->noise_frequency = half * 0.4f;
		}
		else if (rate >= 22050)
		{
			if (codec->bits_per_line >= 1.16f)
				codec->field_30 = 0;
			else if (codec->bits_per_line >= 0.72f)
				codec->noise_frequency = half * 0.7f;
			else
				codec->noise_frequency = half * 0.6f;
		}
		else if (rate >= 16000)
		{
			if (codec->bits_per_sample <= 0.5f)
				codec->noise_frequency = half * 0.3f;
			else
			{
				codec->field_3c8 = 3;
				codec->noise_frequency = half * 0.5f;
			}
		}
		else if (rate >= 11025)
		{
			codec->noise_frequency = half * 0.7f;
			if (codec->bits_per_sample >= 0.9f)
				codec->field_3c8 = 3;
		}
		else if (rate >= 8000)
		{
			if (codec->bits_per_sample <= 0.625f)
				codec->noise_frequency = half * 0.5f;
			else if (codec->bits_per_sample <= 0.75f)
				codec->noise_frequency = half * 0.65f;
			else
				codec->field_30 = 0;
		}
		else
		{
			if (codec->bits_per_sample >= 0.8f)
				codec->noise_frequency = half * 0.75f;
			else if (codec->bits_per_sample >= 0.6f)
				codec->noise_frequency = half * 0.6f;
			else
				codec->noise_frequency = half * 0.5f;
		}
	}
	if (codec->field_30)
	{
		codec->field_3cc = (long *)function_38b185(codec->size_count * sizeof(long));
		if (codec->field_3cc == 0)
			return 0x8007000e;
		codec->field_3d0 = (byte *)function_38b185(codec->channel_count * codec->field_350);
		if (codec->field_3d0 == 0)
			return 0x8007000e;
		codec->field_3d8 = (dword *)function_38b185(codec->channel_count * codec->field_350 * sizeof(long));
		if (codec->field_3d8 == 0)
			return 0x8007000e;
		codec->field_3dc = (dword *)function_38b185(codec->channel_count * codec->field_350 * sizeof(long));
		if (codec->field_3dc == 0)
			return 0x8007000e;
		codec->field_3d4 = (dword *)function_38b185(codec->channel_count * codec->field_350 * sizeof(long));
		if (codec->field_3d4 == 0)
			return 0x8007000e;
		scale = 1.0f / codec->sample_rate;
		edges = codec->all_band_edges;
		i = 0;
		if (codec->field_44 == 1)
		{
			for (; i < codec->band_counts[0]; i++)
			{
				if (data_39b67c[i] > (long)function_3901a2(codec->noise_frequency))
				{
					codec->field_3cc[0] = i;
					break;
				}
			}
			if (i == codec->band_counts[0])
				codec->field_30 = 0;
		}
		else
		{
			for (; i < codec->size_count; i++)
			{
				codec->field_3cc[i] = codec->band_counts[i] - 1;
				line = function_3901a2(codec->noise_frequency * ((codec->field_318 / (1 << i)) * scale) + 0.5f);
				for (j = 1; j < codec->band_counts[i]; j++)
				{
					if (edges[j] > line)
					{
						codec->field_3cc[i] = j - 1;
						break;
					}
				}
				edges += 26;
			}
		}
		codec->field_3c0 = codec->field_3cc[0];
	}
	return 0;
}
