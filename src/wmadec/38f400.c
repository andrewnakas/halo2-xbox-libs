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

inline long bits_of(dword value)
{
	long count = 0;

	while ((value >> count) > 1)
		count++;
	return count;
}

// 10^(x/20) from two tables
inline float power(long x)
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
		result = function_38ddff(codec, &codec->channels[i], to, count, size);
		if (result != 0)
		{
			codec->field_3f8 = function_38ca0c;
			return function_38ca0c(codec, to, count, size);
		}
		to++;
	}
	return result;
}

long __stdcall function_38f46b(s_decoder *decoder, s_channel *channel, dword *size)
{
	s_codec *codec = decoder->codec;
	long result = 0;
	dword sign = 0, value = 0, count;
	word n;

	switch (decoder->field_20)
	{
	case 0:
		result = function_392447(channel->code_lengths, &decoder->bits, &count, &value, &sign);
		if (result < 0)
			break;
		result = function_38d1cd(&decoder->bits, count);
		if (result < 0)
			break;
		if (value != 0)
		{
			if (value == 1)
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
				codec->run = channel->table_18[value - 2] & 0x7fffffff;
				codec->level = channel->table_1c[value - 2];
				codec->is_negative = (sign >> 31) - 1;
			}
			break;
		}
	case 3:
		decoder->field_20 = 3;
		n = (word)codec->frame_bits + (word)codec->noise_bits + 1;
		result = function_38d15e(&decoder->bits, n);
		if (result < 0)
			break;
		result = function_38d2e5(&decoder->bits, n, &count);
		if (result < 0)
			break;
		n = (word)decoder->codec->frame_bits + 1;
		codec->level = (short)(count >> n);
		codec->is_negative = (count & 1) - 1;
		codec->run = ((short)(0xffffffff >> (32 - n)) >> 1) & ((short)count >> 1) & 0x7fffffff;
		decoder->field_20 = 0;
		break;
	}
	return result;
}

long __stdcall function_38f5c2(s_decoder *decoder, s_channel *channel, long first, long end, dword *size)
{
	short *values = channel->field_0;
	s_codec *codec = decoder->codec;
	long result = 0;

	while (codec->field_74 < end)
	{
		result = function_38f46b(decoder, channel, size);
		if (result < 0)
			break;
		codec->level = ((word)codec->level ^ (word)codec->is_negative) - (word)codec->is_negative;
		if (codec->field_74 + codec->run >= end)
			return 0x80040002;
		codec->field_74 += (short)codec->run;
		values[codec->field_74] = codec->level;
		codec->field_74++;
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
	long result = 0;
	long is_coded = codec->next_blocks.is_coded[codec->block_index];
	s_channel *channel;
	byte *indices;
	float *weights;
	float values[10];
	dword value;
	dword n;
	short i, count;

	while (decoder->channel < codec->channel_count)
	{
		channel = &codec->channels[decoder->channel];
		if (channel->is_coded)
		{
			if (is_coded == 1)
			{
				indices = (byte *)channel->field_68;
				while (decoder->field_26 < 10)
				{
					if (decoder->field_26 == 0 || decoder->field_26 == 8 || decoder->field_26 == 9)
						n = 3;
					else
						n = 4;
					result = function_38d2e5(&decoder->bits, n, &value);
					if (result < 0)
						goto done;
					indices[decoder->field_26] = (byte)value;
					*size += n;
					decoder->field_26++;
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
		decoder->field_26 = 0;
		decoder->channel++;
	}
done:
	return result;
}

long __stdcall function_38f83c(s_decoder *decoder, dword *size)
{
	s_codec *codec = decoder->codec;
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
		while (decoder->channel < codec->channel_count)
		{
			channel = &codec->channels[decoder->channel];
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
					edge = &codec->band_edges[decoder->field_26];
					first = codec->field_3c4 > edge[0] ? codec->field_3c4 : edge[0];
					if (first >= codec->last_line)
						break;
					last = codec->last_line < edge[1] ? codec->last_line : edge[1];
					result = function_38d2e5(&decoder->bits, 1, &value);
					if (result < 0)
						goto done;
					bands[decoder->field_26] = (byte)value;
					(*size)++;
					if (bands[decoder->field_26])
						bands[0]++;
					else
						channel->field_20 += last - first;
					decoder->field_26++;
				}
				if (decoder->field_26 < codec->field_350)
					bands[decoder->field_26] = 0;
			}
			else
				channel->field_20 = 0;
			decoder->field_26 = (short)codec->field_3c0;
			decoder->channel++;
		}
		decoder->header_state = 3;
		decoder->channel = 0;
		decoder->field_26 = 0;
	case 3:
		while (decoder->channel < codec->channel_count)
		{
			channel = &codec->channels[decoder->channel];
			if (channel->is_coded)
			{
				bands = channel->field_8;
				levels = (long *)channel->field_10;
				if (bands[0] > 0)
				{
					if (decoder->field_26 == 0)
					{
						result = function_38d2e5(&decoder->bits, 7, &value);
						if (result < 0)
							goto done;
						levels[0] = value - 19;
						decoder->field_26++;
						*size += 7;
					}
					while (decoder->field_26 < bands[0])
					{
						result = function_392447(data_392b80, &decoder->bits, &count, &code, 0);
						if (result < 0)
							goto done;
						result = function_38d1cd(&decoder->bits, count);
						if (result < 0)
							goto done;
						levels[decoder->field_26] = levels[decoder->field_26 - 1] + code - 18;
						decoder->field_26++;
					}
				}
			}
			decoder->field_26 = 0;
			decoder->channel++;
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
	byte *band;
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
			count = 0;
			band = channel->field_8 + codec->field_3c0;
			first = codec->field_3c4;
			last = codec->last_line;
			edge = codec->band_edges + codec->field_3c0;
			for (;;)
			{
				begin = first > *edge ? first : *edge;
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
			n = count - 1;
			if (n > 0)
			{
				scale = 1.0f / energies[count - 1];
				for (j = 0; j < n; j++)
					to[j] = (float)sqrt(scale * energies[j]);
			}
			if (count > 0)
				to[count - 1] = 1.0f;
			*channel->field_8 = count;
		}
	}
}

long __stdcall function_38fb92(s_decoder *decoder, dword *size)
{
	s_codec *codec = decoder->codec;
	long result = 0;
	long block = 0, first = 0, second = 0;
	dword value, code;
	long bits, i, is_silent, largest;
	short k;
	short *p;
	long *is_coded, *values;
	s_channel *channel;

	switch (decoder->header_state)
	{
	case 0:
		if (codec->field_68)
		{
			bits = bits_of(bits_of(codec->max_blocks)) + 1;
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
		codec->channels[0].field_0 = (short *)codec->spectra + (codec->frame_samples * 2 - codec->channels[0].field_20);
		p = codec->channels[0].field_0;
		for (i = codec->channels[0].field_20; i > 0; i--)
			*p++ = 0;
		if (codec->channel_count == 2)
		{
			codec->channels[1].field_0 = (short *)codec->spectra + (codec->frame_samples * 4 - codec->channels[1].field_20);
			p = codec->channels[1].field_0;
			for (i = codec->channels[1].field_20; i > 0; i--)
				*p++ = 0;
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
	return (dword)value;
}
