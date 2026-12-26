// Speech codec "wmav": the decoder's state (set-up, reset, release), packet headers, the bit stream and the output of samples.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);
unsigned long _exception_code(void);

HRESULT prvGetSpeechPCMOutput(s_wmav_decoder *decoder, dword samples, short *out, dword *written);
HRESULT prvOverlapAPF(s_wmav_decoder *decoder, short *in, short *out, int count);
HRESULT prvSetupOLAMusicOutput(s_wmav_decoder *decoder, word count, word used);
HRESULT prvUpdateSpeechHistoryBuffer(s_wmav_decoder *decoder, short *samples, word count);
void float_clear_WMSP(float *values, word count);
int prvIntLog2(int value);
short prvGetSpeechFrameExcitationBits(s_wmav_decoder *decoder, int mode);

HRESULT wmavGetPCMWrap(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time)
{
	HRESULT result = WMAV_OK;

	*written = 0;
	if (*samples * decoder->field_8 > size)
		*samples = size / decoder->field_8;
	if (decoder->music == 0)
	{
		result = prvGetSpeechPCMOutput(decoder, *samples, out, written);
		if (result < 0)
			goto done;
	}
	else
	{
		dword count = *samples;

		if (decoder->sample_read >= decoder->sample_count)
		{
			int produced, unused;
			word used;

			if (decoder->functions.get_pcm == 0)
				goto fail;
			result = decoder->functions.get_pcm(decoder->music_decoder, decoder->field_f6c, &produced, decoder->samples,
				decoder->field_8 * decoder->field_278, &unused, &decoder->field_f60, &decoder->field_f64);
			if (result < 0)
				goto done;
			if (produced != decoder->field_f6c)
				goto fail;
			decoder->sample_read = 0;
			decoder->sample_count = produced;
			if (decoder->field_c4 != 0 || decoder->field_c0 == 1)
			{
				decoder->field_ec8 = 0;
				decoder->field_ecc = 0.0f;
				decoder->field_ed0 = 1;
			}
			if (decoder->field_ed0 != 0)
				result = prvOverlapAPF(decoder, decoder->samples, decoder->samples, produced);
			if (result < 0)
				goto done;
			used = decoder->field_ce;
			if (used > 0)
			{
				if (decoder->sample_count < used)
				{
					result = WMAV_FAIL;
					goto done;
				}
				result = prvSetupOLAMusicOutput(decoder, (word)decoder->sample_count, used);
				if (result < 0)
					goto done;
				decoder->sample_count = decoder->field_ce;
			}
			result = prvUpdateSpeechHistoryBuffer(decoder, decoder->samples, (word)decoder->sample_count);
			if (result < 0)
				goto done;
		}
		if (decoder->sample_read < decoder->sample_count)
		{
			if (count >= (dword)(decoder->sample_count - decoder->sample_read))
				count = decoder->sample_count - decoder->sample_read;
			memcpy(out, decoder->samples + decoder->sample_read, decoder->field_8 * count);
			*samples = (word)count;
			*written = decoder->field_8 * (word)count;
			decoder->sample_read += count;
			decoder->field_c0 = 0;
		}
		else
			goto fail;
	}
	if (time)
		*time = decoder->field_f90 * 10000000 / decoder->samples_per_second + decoder->time;
	decoder->field_f90 += *samples;
	goto done;
fail:
	result = WMAV_FAIL;
done:
	return result;
}

int prvSpeechDecoderDelete(s_wmav_decoder *decoder)
{
	word i;

	if (decoder)
	{
		if (decoder->field_8c)
		{
			function_33e157(decoder->field_8c);
			decoder->field_8c = 0;
		}
		if (decoder->field_25c)
		{
			function_33e157(decoder->field_25c);
			decoder->field_25c = 0;
		}
		if (decoder->field_110)
		{
			for (i = 0; i < decoder->field_c; i++)
			{
				if (decoder->field_110[i])
				{
					function_33e157(decoder->field_110[i]);
					decoder->field_110[i] = 0;
				}
			}
			function_33e157(decoder->field_110);
			decoder->field_110 = 0;
		}
		if (decoder->field_114)
		{
			for (i = 0; i < decoder->field_c; i++)
			{
				if (decoder->field_114[i])
				{
					function_33e157(decoder->field_114[i]);
					decoder->field_114[i] = 0;
				}
			}
			function_33e157(decoder->field_114);
			decoder->field_114 = 0;
		}
		if (decoder->field_1dc)
		{
			function_33e157(decoder->field_1dc);
			decoder->field_1dc = 0;
		}
		if (decoder->samples)
		{
			function_33e157(decoder->samples);
			decoder->samples = 0;
		}
		decoder->ready = 0;
		memset(decoder, 0, sizeof(s_wmav_decoder));
	}
	return 0;
}

void prvSpeechDecoderReset(s_wmav_decoder *decoder)
{
	word i;

	decoder->state = 3;
	decoder->field_2c = 0;
	decoder->packet_number = 0;
	decoder->field_bc = 0;
	decoder->superframes = 0;
	decoder->field_58 = 0;
	decoder->field_94 = 0;
	for (i = 0; i < decoder->order; i++)
		decoder->field_118[i] = (float)(i + 1) / (float)(decoder->order * 2 + 2);
	decoder->field_1fa = 0;
	float_clear_WMSP(decoder->field_1dc, (word)decoder->field_1e0);
	decoder->field_d6 = 1;
	decoder->field_1ae = 40;
	float_clear_WMSP(decoder->field_21c, decoder->order);
	memset(decoder->field_2a0, 0, sizeof(decoder->field_2a0));
	decoder->field_298 = 0;
	for (i = 0; i < 8; i++)
		decoder->field_1fc[i] = 1.0f;
	decoder->stream.bits = 0;
	decoder->stream.bit_count = 0;
	decoder->stream.field_18 = 0;
	decoder->stream.field_1c = 0;
	decoder->stream.left = 0;
	decoder->stream.field_20 = 0;
	decoder->time = 0;
	decoder->field_f88 = 0;
	decoder->field_f90 = 0;
	decoder->field_f98 = 0;
	decoder->field_f9c = 0;
	decoder->field_fa0 = 0;
	decoder->field_f60 = 0;
	decoder->field_f64 = 0;
	decoder->sample_read = 0;
	decoder->sample_count = 0;
	decoder->field_26c = 0;
	decoder->field_270 = 0;
	decoder->field_268 = 0;
	decoder->music = 0;
	decoder->field_c4 = 0;
	decoder->field_44 = 0;
	decoder->field_5c = 0;
	decoder->field_c0 = 1;
	decoder->field_48 = 1;
}

HRESULT prvDecoderSMReset(s_wmav_decoder *decoder)
{
	HRESULT result = WMAV_OK;

	if (decoder->functions.restart)
	{
		result = decoder->functions.restart(decoder->music_decoder);
		if (result < 0)
			return result;
	}
	decoder->field_f64 = 0;
	decoder->field_f60 = 0;
	return result;
}

HRESULT prvDecodePacketHeader(s_wmav_decoder *decoder, byte *data, int *bit, int size)
{
	int position = *bit;
	int bits = size * 8;
	int number, field_b4, count, value, field_ac;

	if (decoder->field_9c + position > bits)
		return WMAV_NEED_DATA;
	number = prvExtractBits(data, position, decoder->field_9c);
	position += decoder->field_9c;
	if (decoder->field_b0 + position > bits)
		return WMAV_NEED_DATA;
	field_b4 = prvExtractBits(data, position, decoder->field_b0);
	position += decoder->field_b0;
	count = 0;
	do
	{
		if (decoder->field_a2 + position > bits)
			return WMAV_NEED_DATA;
		value = prvExtractBits(data, position, decoder->field_a2);
		position += decoder->field_a2;
		count += value;
	} while (value == (1 << decoder->field_a2) - 1);
	if (decoder->field_a8 + position > bits)
		return WMAV_NEED_DATA;
	field_ac = prvExtractBits(data, position, decoder->field_a8);
	position += decoder->field_a8;
	decoder->field_a0 = (short)number;
	decoder->field_b4 = field_b4;
	decoder->field_a4 = count;
	decoder->field_ac = field_ac;
	*bit = position;
	if (decoder->state == 3)
		decoder->packet_number = decoder->field_a0;
	else
	{
		decoder->packet_number++;
		if (decoder->packet_number >= 1 << decoder->field_9c)
			decoder->packet_number = 0;
	}
	decoder->field_40 = decoder->packet_number == decoder->field_a0;
	return WMAV_OK;
}

void prvCheckPCMBuffer(s_wmav_decoder *decoder, dword *count)
{
	*count = 0;
	if (decoder->music == 1)
	{
		if (decoder->sample_count > decoder->sample_read)
			*count = decoder->sample_count - decoder->sample_read;
	}
	else if (decoder->music == 0)
	{
		if (decoder->field_26c > 0)
			*count = decoder->field_26c - decoder->field_270;
	}
}

void prvUpdateTimeStampInfo(s_wmav_decoder *decoder)
{
	if (decoder->field_fa0)
	{
		decoder->time = decoder->field_f88;
		decoder->field_f90 = 0;
	}
	decoder->field_f9c = 0;
}

HRESULT prvDecodeVarBitModeTreeFromEncodeOption(s_wmav_decoder *decoder, s_wmav_format *format)
{
	short *tree = decoder->mode_tree;
	word counts[8];
	word i, position;
	dword value;

	memset(tree, -1, sizeof(decoder->mode_tree));
	memset(counts, 0, sizeof(counts));
	for (i = 0, position = 0; i < 17; i++)
	{
		value = prvExtractBits((byte *)format->mode_tree, position, 3);
		position += 3;
		if (value < 7)
		{
			if (counts[value] >= 3)
				return WMAV_BAD_FORMAT;
			tree[value * 3 + counts[value]] = i;
			counts[value]++;
		}
		else if (value == 7)
		{
			if (counts[7] >= 4)
				return WMAV_BAD_FORMAT;
			tree[counts[7] + 21] = i;
			counts[7]++;
		}
		else
			return WMAV_BAD_FORMAT;
	}
	return WMAV_OK;
}

HRESULT prvGetBitsFromInputBitStream(s_wmav_stream *stream, dword *added)
{
	*added = 0;
	while (stream->left > 0 && stream->bit_count <= 24)
	{
		byte value = *stream->read++;

		stream->left--;
		stream->bits = stream->bits << 8 | value;
		stream->bit_count += 8;
		*added += 8;
	}
	if (stream->left < 0 || stream->bit_count > 32)
		return WMAV_FAIL;
	return WMAV_OK;
}

HRESULT prvUpdateBitStreamParamByBitsUsed(s_wmav_stream *stream, dword *used)
{
	dword bits;

	stream->read = stream->data + (*used >> 3);
	stream->left = stream->size - (*used >> 3);
	if (stream->left < 0)
		return WMAV_FAIL;
	bits = *used & 7;
	if (bits == 0)
	{
		stream->bits = 0;
		stream->bit_count = 0;
	}
	else
	{
		stream->bits = *stream->read++;
		stream->bit_count = 8 - bits;
		stream->left--;
		*used += stream->bit_count;
	}
	if (stream->left < 0)
		return WMAV_FAIL;
	return WMAV_OK;
}

void prvSetFuncPtrWMADEC(s_wmav_decoder *decoder)
{
	decoder->functions.create = 0;
	decoder->functions.init = 0;
	decoder->functions.decode = 0;
	decoder->functions.get_pcm = 0;
	decoder->functions.reset = 0;
	decoder->functions.restart = 0;
	decoder->functions.start_superframe = 0;
	decoder->functions.free = 0;
}

void __stdcall wmavdecDelete(s_wmav_decoder *decoder)
{
	if (decoder)
	{
		if (decoder->music_decoder && decoder->functions.free)
		{
			decoder->functions.free(decoder->music_decoder);
			decoder->music_decoder = 0;
		}
		prvSpeechDecoderDelete(decoder);
		function_33e157(decoder);
	}
}

HRESULT __stdcall wmavdecGetPCM(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time)
{
	if (decoder == 0)
		return WMAV_BAD_ARGUMENT;
	__try
	{
		return wmavGetPCMWrap(decoder, samples, out, size, written, time);
	}
	__except (_exception_code() == 0xc0000005)
	{
		return WMAV_FAIL;
	}
}

HRESULT __stdcall wmavdecFlushSetup(s_wmav_decoder *decoder)
{
	dword count = 0;

	if (decoder == 0)
		return WMAV_BAD_ARGUMENT;
	if (decoder->stream.bit_count == 0 && decoder->superframes == 0)
	{
		prvCheckPCMBuffer(decoder, &count);
		if (count > 0)
		{
			decoder->state = 5;
			return WMAV_NEED_DATA;
		}
		decoder->state = 2;
		return 4;
	}
	if (decoder->stream.bit_count > 0 && decoder->superframes > 0)
	{
		decoder->stream.field_20 = 1;
		decoder->state = 5;
		return WMAV_NEED_DATA;
	}
	decoder->state = 2;
	return WMAV_FAIL;
}

HRESULT __stdcall wmavdecReset(s_wmav_decoder *decoder)
{
	HRESULT result = WMAV_OK;

	if (decoder == 0)
		return WMAV_BAD_ARGUMENT;
	if (decoder->functions.reset)
	{
		result = decoder->functions.reset(decoder->music_decoder);
		if (result < 0)
			return result;
	}
	prvSpeechDecoderReset(decoder);
	if (decoder->functions.restart)
		result = decoder->functions.restart(decoder->music_decoder);
	return result;
}

HRESULT prvSpeechDecoderInit(s_wmav_decoder *decoder, s_wmav_format *format)
{
	HRESULT result;
	short i;
	int bits, count;
	word frames;
	float range;

	if (decoder == 0 || format == 0 || decoder->ready)
		return WMAV_FAIL;
	if (format->flags & 1)
	{
		decoder->field_284 = 1;
		if (format->flags & 2)
			decoder->field_28c = 1;
		else
		{
			decoder->field_28c = 0;
			decoder->field_294 = 0.25f;
			decoder->field_292 = 40;
			decoder->field_290 = 4;
			if (format->flags & 0x200000)
			{
				decoder->field_292 = 20;
				decoder->field_290 = 8;
				decoder->field_294 = 0.125f;
			}
			else if (format->flags & 0x400000)
			{
				decoder->field_292 = 40;
				decoder->field_290 = 4;
				decoder->field_294 = 0.25f;
			}
			else if (format->flags & 0x800000)
			{
				decoder->field_292 = 80;
				decoder->field_290 = 2;
				decoder->field_294 = 0.5f;
			}
		}
		decoder->field_288 = (word)((format->flags >> 2) & 0xf);
		decoder->field_ec4 = (format->flags & 0x40) == 0x40;
		decoder->field_ec0 = (byte)((format->flags >> 7) & 0xf);
	}
	else
	{
		decoder->field_284 = 0;
		decoder->field_28c = 1;
	}
	decoder->field_14 = (format->flags >> 11) & 1;
	if (format->flags & 0x1000)
		decoder->order = 16;
	else
		decoder->order = 10;
	decoder->field_1a0 = (word)((format->flags >> 13) & 1);
	decoder->field_1a2 = (word)((format->flags >> 14) & 1);
	format->field_18 = (word)((format->flags >> 15) & 0xf);
	result = prvDecodeVarBitModeTreeFromEncodeOption(decoder, format);
	if (result != 0)
		return result;
	decoder->field_10 = format->field_24;
	decoder->field_4 = format->channels;
	decoder->samples_per_second = format->samples_per_second;
	decoder->field_6 = format->field_a;
	decoder->field_8 = format->field_e;
	decoder->field_a = format->field_10;
	frames = format->field_12;
	decoder->field_c = frames;
	decoder->field_e = format->field_18;
	decoder->field_b4 = 1;
	if (decoder->order == 10)
	{
		decoder->field_19e = 24;
		decoder->field_19c = 48;
	}
	else if (decoder->order == 16)
	{
		decoder->field_19e = 34;
		decoder->field_19c = 60;
	}
	decoder->field_a2 = 6;
	decoder->field_a8 = (word)prvIntLog2(decoder->field_6 * 8);
	decoder->field_18 = decoder->field_6;
	decoder->field_9c = 4;
	decoder->field_b0 = 1;
	decoder->field_cc = (word)prvIntLog2(decoder->field_f68 * 2 / 32);
	decoder->field_1c = 0;
	decoder->field_20 = 0;
	decoder->field_24 = 0;
	decoder->packet_number = 0;
	decoder->state = 3;
	decoder->field_bc = 0;
	decoder->field_110 = function_33e14b(decoder->field_c * sizeof(float *));
	if (decoder->field_110 == 0)
		return WMAV_NO_MEMORY;
	for (i = 0; i < decoder->field_c; i++)
		decoder->field_110[i] = 0;
	decoder->field_114 = function_33e14b(decoder->field_c * sizeof(float *));
	if (decoder->field_114 == 0)
		return WMAV_NO_MEMORY;
	for (i = 0; i < decoder->field_c; i++)
		decoder->field_114[i] = 0;
	for (i = 0; i < decoder->field_c; i++)
	{
		decoder->field_110[i] = function_33e14b(decoder->order * sizeof(float));
		if (decoder->field_110[i] == 0)
			return WMAV_NO_MEMORY;
	}
	for (i = 0; i < decoder->field_c; i++)
	{
		decoder->field_114[i] = function_33e14b(decoder->order * sizeof(float));
		if (decoder->field_114[i] == 0)
			return WMAV_NO_MEMORY;
	}
	for (i = 0; i < decoder->order; i++)
		decoder->field_118[i] = (float)(i + 1) / (float)(decoder->order * 2 + 2);
	decoder->max_lag = (int)((float)(decoder->samples_per_second * 0.0185) + 0.2f);
	decoder->min_lag = (int)((float)(decoder->samples_per_second * 0.0025) + 0.2f);
	decoder->field_1e0 = decoder->max_lag + 8;
	decoder->field_1dc = function_33e14b(decoder->field_1e0 * sizeof(float));
	if (decoder->field_1dc == 0)
		return WMAV_NO_MEMORY;
	decoder->field_1fa = 0;
	float_clear_WMSP(decoder->field_1dc, (word)decoder->field_1e0);
	decoder->field_d6 = 1;
	decoder->field_1ae = 40;
	float_clear_WMSP(decoder->field_21c, decoder->order);
	for (count = 0; count < 0x307; count++)
		decoder->field_2a0[count] = 0;
	for (i = 0; i < decoder->order; i++)
		decoder->field_158[i] = (float)(i + 1) / (float)(decoder->order * 2 + 2);
	for (i = 0; i < 8; i++)
		decoder->field_1fc[i] = 1.0f;
	range = (float)((decoder->max_lag - decoder->min_lag) * 0.0078125);
	decoder->field_1ca = (short)decoder->min_lag;
	decoder->field_1cc = (short)(range * 50.0f);
	decoder->field_1ce = (short)(range * 88.0f);
	decoder->field_1d0 = (short)(decoder->max_lag - 1);
	decoder->field_1d4 = (word)((int)range << 5);
	decoder->field_1d2 = (short)(decoder->field_1d0 + (decoder->field_1cc - (word)decoder->min_lag * 2) * 2 + decoder->field_1ce + 1);
	decoder->field_1d6 = -(decoder->field_1d4 >> 1);
	decoder->field_1d8 = (decoder->field_1d4 >> 1) - 1;
	decoder->field_1b2 = (word)prvIntLog2(decoder->field_1d2);
	decoder->field_1b4 = (word)prvIntLog2(decoder->field_1d4);
	decoder->field_1b0 = (word)prvIntLog2(decoder->max_lag - decoder->min_lag);
	decoder->field_c0 = 1;
	decoder->field_48 = 1;
	if (decoder->field_b4)
		bits = decoder->field_19c;
	else
		bits = decoder->field_19e * decoder->field_c;
	decoder->field_90 = (dword)((prvGetSpeechFrameExcitationBits(decoder, 16) + 16) * decoder->field_c + bits + 25) / 8;
	decoder->field_8c = function_33e14b(decoder->field_90);
	if (decoder->field_8c == 0)
		return WMAV_NO_MEMORY;
	decoder->field_94 = 0;
	decoder->field_264 = decoder->field_a * decoder->field_c + decoder->order + decoder->field_1e0;
	decoder->field_25c = function_33e14b(decoder->field_264 * sizeof(float));
	if (decoder->field_25c == 0)
		return WMAV_NO_MEMORY;
	decoder->field_260 = decoder->field_25c + decoder->order + decoder->field_1e0;
	decoder->field_38 = 0;
	decoder->ready = 1;
	decoder->field_270 = 0;
	decoder->field_26c = 0;
	decoder->field_268 = 0;
	decoder->superframes = 0;
	decoder->field_c4 = 0;
	decoder->music = 0;
	if (decoder->samples)
		function_33e157(decoder->samples);
	decoder->field_278 = decoder->field_f68 + decoder->field_f68 / 2;
	decoder->samples = function_33e14b(decoder->field_278 * sizeof(short));
	if (decoder->samples == 0)
		return WMAV_NO_MEMORY;
	memset(decoder->samples, 0, decoder->field_278 * sizeof(short));
	decoder->field_f54 = decoder->samples;
	memset(decoder->field_ed4, 0, decoder->order * sizeof(float));
	decoder->field_ecc = 0.0f;
	decoder->field_44 = 0;
	decoder->field_ec8 = 0;
	decoder->field_ed0 = 0;
	decoder->field_f58 = 0;
	decoder->field_298 = 0;
	decoder->field_5c = 0;
	decoder->field_a4 = 0;
	decoder->stream.read = 0;
	decoder->stream.data = 0;
	decoder->stream.left = 0;
	decoder->stream.size = 0;
	decoder->stream.field_1c = 0;
	decoder->stream.bit_count = 0;
	decoder->stream.bits = 0;
	decoder->stream.field_18 = 0;
	decoder->stream.field_20 = 0;
	decoder->field_f60 = 0;
	decoder->field_f64 = 0;
	decoder->sample_read = 0;
	decoder->sample_count = 0;
	decoder->time = 0;
	decoder->field_f88 = 0;
	decoder->field_f90 = 0;
	decoder->field_f98 = 0;
	decoder->field_f9c = 0;
	decoder->field_fa0 = 0;
	return WMAV_OK;
}

HRESULT prvDecodeInfoWMAV(s_wmav_decoder *decoder, byte *data, dword size, int new_packet, dword *used)
{
	HRESULT result;
	s_wmav_stream stream;
	dword count;

	if (new_packet == 0)
		goto fail;
	decoder->field_58 = decoder->superframes;
	result = prvDecodePacketHeader(decoder, decoder->stream.read, (int *)used, decoder->stream.left);
	decoder->superframes += decoder->field_a4;
	if (result != 0)
		goto fail;
	decoder->field_3c = 0;
	decoder->field_4c = 0;
	if (decoder->field_38)
	{
		decoder->field_38 = 0;
		decoder->field_40 = 0;
	}
	if (decoder->field_40 == 0)
	{
		wmavdecReset(decoder);
		decoder->field_3c = 1;
	}
	if (decoder->state == 3)
	{
		if (decoder->field_3c == 0 && decoder->field_ac == 0 && decoder->field_a0 == 0)
			decoder->field_4c = 0;
		else
			decoder->field_4c = 1;
		if (decoder->field_ac != 0)
		{
			decoder->field_bc = decoder->field_ac;
			count = decoder->stream.size * 8 - *used;
			if (decoder->field_ac < count)
				count = decoder->field_ac;
			*used += count;
			decoder->field_bc -= count;
			decoder->field_ac = 0;
		}
		if (decoder->field_3c)
		{
			decoder->packet_number = decoder->field_a0;
			decoder->superframes = decoder->field_a4;
		}
	}
	decoder->state = 1;
	decoder->field_f98 = 0;
	decoder->field_f9c = 0;
	if (decoder->field_ac == 0 && decoder->stream.bit_count == 0)
	{
		decoder->field_2c = 0;
		prvUpdateTimeStampInfo(decoder);
		result = prvUpdateBitStreamParamByBitsUsed(&decoder->stream, used);
		goto done;
	}
	if (decoder->music == 1 && decoder->field_ac == 0 && decoder->stream.bit_count != 0)
	{
		decoder->field_5c = 1;
		decoder->stream.field_20 = 1;
		stream = decoder->stream;
		result = prvUpdateBitStreamParamByBitsUsed(&stream, used);
		if (result != 0)
			goto done;
		decoder->stream.left = 0;
		decoder->field_60 = stream.bits;
		decoder->field_64 = stream.bit_count;
		decoder->stream.read = stream.read;
		goto done;
	}
	decoder->field_f98 = 1;
	prvUpdateTimeStampInfo(decoder);
	stream = decoder->stream;
	result = prvUpdateBitStreamParamByBitsUsed(&stream, used);
	if (result != 0)
		goto done;
	if (stream.bit_count + decoder->stream.bit_count <= 32)
	{
		decoder->stream.bits = decoder->stream.bits << stream.bit_count | stream.bits << (32 - stream.bit_count) >> (32 - stream.bit_count);
		decoder->stream.bit_count += stream.bit_count;
		decoder->stream.read = stream.read;
		decoder->stream.left = stream.left;
	}
	else
		goto fail;
	goto done;
fail:
	result = WMAV_FAIL;
done:
	return result;
}

HRESULT prvDecodeSpeechMusicBit(s_wmav_decoder *decoder, int *stop)
{
	HRESULT result;
	dword added;
	short bit;

	*stop = 0;
	decoder->field_ce = 0;
	if (decoder->superframes > 0)
	{
		if (decoder->stream.bit_count == 0)
		{
			result = prvGetBitsFromInputBitStream(&decoder->stream, &added);
			if (result != 0)
			{
				*stop = 1;
				return result;
			}
			if (added == 0)
			{
				*stop = 1;
				return WMAV_NEED_DATA;
			}
			decoder->bits_used += added;
		}
		if (decoder->stream.bit_count > 0)
		{
			bit = (short)(decoder->stream.bits << (32 - decoder->stream.bit_count) >> 31);
			decoder->stream.bit_count--;
			if (decoder->field_48)
			{
				decoder->field_c0 = bit;
				decoder->field_48 = 0;
			}
			if (bit == 0)
			{
				decoder->field_2c = 2;
				if (decoder->music == 0)
				{
					decoder->state = 8;
					decoder->field_c4 = 1;
					if (decoder->music_decoder)
						prvDecoderSMReset(decoder);
				}
				else
					decoder->field_c4 = 0;
				decoder->music = 1;
			}
			else
			{
				decoder->field_2c = 1;
				decoder->music = 0;
			}
			decoder->superframes--;
			*stop = 0;
			return WMAV_OK;
		}
		*stop = 1;
		return WMAV_FAIL;
	}
	decoder->stream.left = 0;
	decoder->stream.bit_count = 0;
	*stop = 1;
	return 4;
}
