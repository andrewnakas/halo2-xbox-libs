// Speech codec "wmav": the decoder's entries (create, set up, decode a packet) and the steps of a superframe.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);

HRESULT prvFakeSpeechDecoder(s_wmav_decoder *decoder, byte *data, dword *position, int size, dword *samples);
HRESULT prvGetBitsFromInputBitStream(s_wmav_stream *stream, dword *added);
HRESULT prvUpdateBitStreamParamByBitsUsed(s_wmav_stream *stream, dword *used);
HRESULT prvSpeechDecoderInit(s_wmav_decoder *decoder, s_wmav_format *format);
HRESULT prvDecodeInfoWMAV(s_wmav_decoder *decoder, byte *data, dword size, int new_packet, dword *used);
HRESULT prvDecodeSpeechMusicBit(s_wmav_decoder *decoder, int *stop);
void prvSetFuncPtrWMADEC(s_wmav_decoder *decoder);
void prvCheckPCMBuffer(s_wmav_decoder *decoder, dword *count);
void prvUpdateTimeStampInfo(s_wmav_decoder *decoder);
void __stdcall wmavdecDelete(s_wmav_decoder *decoder);
HRESULT __stdcall wmavdecReset(s_wmav_decoder *decoder);
void WMAVoiceRealForwFFT();
void wmsCcsFft();

#define MIN(a, b) ((a) < (b) ? (a) : (b))

HRESULT prvDecodeSpeechSuperframeState(s_wmav_decoder *decoder, int *stop, dword *samples)
{
	dword *used = &decoder->bits_used;
	HRESULT result, error;

	*stop = 0;
	if (decoder->stream.bit_count > 0)
	{
		dword position = 0;
		dword bits;
		byte data[4];

		if (decoder->stream.bit_count > 32)
			return WMAV_FAIL;
		bits = decoder->stream.bits << (32 - decoder->stream.bit_count);
		data[0] = (byte)(bits >> 24);
		data[1] = (byte)(bits >> 16);
		data[2] = (byte)(bits >> 8);
		data[3] = (byte)bits;
		result = prvFakeSpeechDecoder(decoder, data, &position, decoder->stream.bit_count, samples);
		if (result == WMAV_FAIL)
			return WMAV_FAIL;
		decoder->stream.bit_count -= position;
		*used = (decoder->stream.size - decoder->stream.left) * 8;
		if (*samples != 0)
			goto done;
	}
	result = prvFakeSpeechDecoder(decoder, decoder->stream.data, used, decoder->stream.size * 8, samples);
	if (result == WMAV_FAIL)
		return WMAV_FAIL;
	error = prvUpdateBitStreamParamByBitsUsed(&decoder->stream, used);
	if (error != 0)
	{
		*stop = 1;
		return error;
	}
done:
	if (*used == decoder->stream.size * 8 && *samples == 0)
	{
		*stop = 1;
		return WMAV_NEED_DATA;
	}
	if (result == 0)
	{
		decoder->field_2c = 0;
		*stop = 1;
		return result;
	}
	if (result == WMAV_NEED_DATA)
	{
		*stop = 1;
		return WMAV_NEED_DATA;
	}
	*stop = 1;
	return result;
}

HRESULT prvDecodeLastMusicSuperframeState(s_wmav_decoder *decoder, int *stop)
{
	dword *used = &decoder->bits_used;
	HRESULT result;
	dword added;

	*stop = 0;
	if (decoder->stream.bit_count < decoder->field_cc)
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
		*used += added;
	}
	if (decoder->stream.bit_count >= decoder->field_cc)
	{
		decoder->field_ce = (word)(decoder->stream.bits << (32 - decoder->stream.bit_count) >> (32 - decoder->field_cc) << 5);
		decoder->stream.bit_count -= decoder->field_cc;
		*stop = 0;
		return WMAV_OK;
	}
	*stop = 1;
	return WMAV_FAIL;
}

HRESULT prvSetupDecodeInfo(s_wmav_decoder *decoder, dword *used)
{
	s_wmav_stream *stream = &decoder->stream;
	dword added;
	HRESULT result;

	if (stream->bit_count == 0)
	{
		result = prvGetBitsFromInputBitStream(stream, &added);
		if (result != 0)
			return result;
		if (added == 0)
			return WMAV_NEED_DATA;
		*used += added;
	}
	if (stream->bit_count > 0)
	{
		decoder->field_c8 = stream->bits << (32 - stream->bit_count) >> 31;
		stream->bit_count--;
		return WMAV_OK;
	}
	return WMAV_FAIL;
}

HRESULT prvCheckWMAFlushMode(s_wmav_decoder *decoder)
{
	s_wmav_stream stream;
	dword used;

	if (decoder->field_58 >= 0)
	{
		used = decoder->bits_used;
		stream = decoder->stream;
		if (prvUpdateBitStreamParamByBitsUsed(&stream, &used) != 0)
			return WMAV_FAIL;
		if (used == decoder->bits_used)
		{
			decoder->stream.left = stream.left;
			if (decoder->field_58 > 0)
				decoder->field_58--;
			else
			{
				decoder->field_5c = 0;
				decoder->stream.field_20 = 0;
				decoder->stream.bits = decoder->field_60;
				decoder->stream.bit_count = decoder->field_64;
				decoder->field_f9c = 1;
			}
			return WMAV_OK;
		}
		if (used > decoder->bits_used)
			return WMAV_FAIL;
	}
	return WMAV_FAIL;
}

HRESULT __stdcall wmavdecNew(s_wmav_decoder **out)
{
	s_wmav_decoder *decoder;

	if (out == 0)
		return WMAV_FAIL;
	if (*out)
	{
		wmavdecDelete(*out);
		*out = 0;
	}
	decoder = function_33e14b(sizeof(s_wmav_decoder));
	if (decoder != 0)
	{
		memset(decoder, 0, sizeof(s_wmav_decoder));
		decoder->field_8c = 0;
		decoder->field_25c = 0;
		decoder->field_110 = 0;
		decoder->field_114 = 0;
		decoder->field_1dc = 0;
		decoder->samples = 0;
		decoder->ready = 0;
		decoder->real_fft = WMAVoiceRealForwFFT;
		decoder->complex_fft = wmsCcsFft;
		decoder->functions.create = 0;
		decoder->functions.init = 0;
		decoder->functions.decode = 0;
		decoder->functions.get_pcm = 0;
		decoder->functions.reset = 0;
		decoder->functions.restart = 0;
		decoder->functions.start_superframe = 0;
		decoder->functions.free = 0;
		*out = decoder;
		return WMAV_OK;
	}
	return WMAV_NO_MEMORY;
}

HRESULT __stdcall wmavdecInit(s_wmav_decoder *decoder, s_wmav_format *format)
{
	HRESULT result;
	int flag;

	if (decoder == 0)
		return WMAV_BAD_ARGUMENT;
	if (format->tag == 10)
	{
		format->field_10 = 160;
		format->field_12 = 3;
		if ((format->flags & 0x80000) == 0)
			format->field_30 = 16;
		flag = (format->flags >> 20) & 1;
		prvSetFuncPtrWMADEC(decoder);
		if (decoder->functions.create)
		{
			decoder->music_decoder = decoder->functions.create();
			if (decoder->music_decoder == 0)
				return WMAV_NO_MEMORY;
		}
		if (decoder->functions.init)
		{
			result = decoder->functions.init(decoder->music_decoder, 3, format->samples_per_second, format->channels, format->bytes_per_second,
				format->field_a, 16, 4, format->field_30, flag, 1, &decoder->field_f68);
			if (result < 0)
			{
				if (decoder->music_decoder && decoder->functions.free)
				{
					decoder->functions.free(decoder->music_decoder);
					decoder->music_decoder = 0;
				}
				return result;
			}
		}
		else
			decoder->field_f68 = 0;
		return prvSpeechDecoderInit(decoder, format);
	}
	return WMAV_FAIL;
}

HRESULT prvDecodeMusicSuperframeState(s_wmav_decoder *decoder, int *stop)
{
	HRESULT result;

	*stop = 0;
	result = prvSetupDecodeInfo(decoder, &decoder->bits_used);
	if (result < 0)
	{
		*stop = 1;
		return result;
	}
	decoder->field_2c = decoder->field_c8 ? 3 : 4;
	if (decoder->functions.start_superframe)
		return decoder->functions.start_superframe(decoder->music_decoder);
	return WMAV_FAIL;
}

HRESULT prvDecodeDataWMAV(s_wmav_decoder *decoder, dword *samples)
{
	HRESULT result = WMAV_OK;
	int done;
	word produced;

	if (decoder == 0 || samples == 0)
	{
		result = WMAV_BAD_ARGUMENT;
		goto done;
	}
	*samples = 0;
	prvCheckPCMBuffer(decoder, samples);
	if (*samples > 0)
		goto done;
	for (;;)
	{
		int stop;

		switch (decoder->field_2c)
		{
		case 0:
			if (decoder->field_f9c)
				prvUpdateTimeStampInfo(decoder);
			result = prvDecodeSpeechMusicBit(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			break;
		case 1:
			result = prvDecodeSpeechSuperframeState(decoder, &stop, samples);
			if (result < 0)
				goto done;
			if (decoder->field_fa0 && decoder->field_f98 && *samples > 0)
			{
				decoder->field_f90 = -(int)*samples;
				decoder->field_f98 = 0;
			}
			if (stop == 1)
				goto done;
			break;
		case 2:
			result = prvDecodeMusicSuperframeState(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			break;
		case 3:
			result = prvDecodeLastMusicSuperframeState(decoder, &stop);
			if (result < 0)
				goto done;
			if (stop == 1)
				goto done;
			decoder->field_2c = 4;
			break;
		case 4:
			goto decode;
		}
	}
decode:
	{
		short skipped;

		if (decoder->functions.decode)
		{
			result = decoder->functions.decode(decoder->music_decoder, &produced, decoder->state == 8, &done, &skipped,
				&decoder->field_f60, &decoder->field_f64, &decoder->stream.read, &decoder->stream.data, &decoder->stream.left,
				&decoder->stream.size, &decoder->stream.bits, &decoder->stream.field_18, &decoder->stream.bit_count,
				&decoder->stream.field_1c, decoder->stream.field_20);
			*samples = produced;
			if (done)
			{
				decoder->field_2c = 0;
				if (decoder->field_4c)
				{
					if (decoder->field_f98)
					{
						result = WMAV_FAIL;
						goto done;
					}
					decoder->field_f90 = skipped;
					decoder->field_4c = 0;
				}
			}
			decoder->field_f6c = *samples;
			if (decoder->field_ce > 0 && *samples > 0)
				*samples = decoder->field_ce;
			if (decoder->field_fa0 && decoder->field_f98 && *samples > 0)
			{
				if (decoder->field_4c)
				{
					result = WMAV_FAIL;
					goto done;
				}
				decoder->field_f90 = -(int)*samples;
				decoder->field_f98 = 0;
			}
		}
		else
			result = WMAV_FAIL;
	}
	if (result < 0)
		goto done;
	if (decoder->field_5c)
		result = prvCheckWMAFlushMode(decoder);
	else
		decoder->bits_used = (decoder->stream.size - decoder->stream.left) * 8;
done:
	return result;
}

HRESULT __stdcall wmavdecDecode(s_wmav_decoder *decoder, byte *data, dword size, dword *used, int new_packet, int64 time, dword *samples)
{
	HRESULT result = WMAV_OK;

	if (decoder == 0 || samples == 0 || used == 0)
		return WMAV_BAD_ARGUMENT;
	*samples = 0;
	if (new_packet)
	{
		if (decoder->state != 1 && decoder->state != 3 && decoder->state != 6)
			decoder->state = 1;
		if (time > decoder->time)
		{
			decoder->field_fa0 = 1;
			decoder->field_f88 = time;
		}
		else
			decoder->field_fa0 = 0;
		decoder->field_50++;
		if (decoder->field_50 > 0xffffffff)
			decoder->field_50 = 0xffffffff;
	}
	decoder->stream.data = data;
	decoder->stream.size = size;
	decoder->stream.read = data;
	decoder->stream.left = size;
	decoder->bits_used = 0;
	*used = 0;
	if (decoder->field_bc != 0)
	{
		dword count = MIN(decoder->field_bc, (dword)(decoder->stream.size * 8));

		decoder->bits_used += count;
		decoder->field_bc -= count;
		result = prvUpdateBitStreamParamByBitsUsed(&decoder->stream, &decoder->bits_used);
		if (result != 0)
			goto done;
	}
	switch (decoder->state)
	{
	case 1:
	case 3:
	case 6:
		result = prvDecodeInfoWMAV(decoder, data, size, new_packet, &decoder->bits_used);
		if (result < 0)
			goto done;
		if (decoder->field_44)
		{
			decoder->field_44 = 0;
			decoder->state = 8;
		}
	case 5:
	case 7:
	case 8:
		result = prvDecodeDataWMAV(decoder, samples);
		decoder->field_44 = 0;
		if (result == WMAV_NEED_DATA)
		{
			if (decoder->state == 8)
				decoder->field_44 = 1;
			decoder->state = 5;
		}
		else if (result == WMAV_LOST)
		{
			wmavdecReset(decoder);
			result = WMAV_OK;
		}
		else if (result == 4)
		{
			if (decoder->state == 8)
				decoder->field_44 = 1;
		}
		else
			decoder->state = 7;
	}
done:
	*used = decoder->stream.size - decoder->stream.left;
	return result;
}
