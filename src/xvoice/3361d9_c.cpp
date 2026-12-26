// Voice engine: the classes around the two codecs, one for chat packets and one for voice mail with its RIFF header.
// The decoders run on a stack of their own.
// @flags /O1 /Oi
#include "xhv_lib.h"

extern "C" int __cdecl abs(int);

namespace XHVNamespace
{
void CVoiceEncoder::function_336d51()
{
	if (codec)
	{
		function_3375b0(&codec);
		codec = 0;
	}
}

BOOL CVoiceEncoder::VADEngine(byte *data, DWORD limit)
{
	DWORD peak = 0;
	BOOL result = 0;
	for (DWORD i = 0; i < 0x140; i++)
	{
		DWORD level = abs(((short *)data)[i]);
		if (level > peak)
			peak = level;
	}
	if (peak > limit)
		result = 1;
	return result;
}

HRESULT CVoiceEncoder::Process(byte *in, DWORD time, byte *out)
{
	NCI_CODEC_IO_BLOCK block;

	*(word *)out = (word)((byte)(stream.field_0 & 0xf) | (time << 4));
	stream.field_2 = *(word *)out >> 4;
	memset(&block, 0, sizeof(block));
	block.input = in;
	block.output = out + 2;
	block.field_c = 8;
	if (in_deferred_call())
	{
		KFLOATING_SAVE save;
		KeSaveFloatingPointState(&save);
		CallDecoderWithStack(data_484394, nciEncodeSCMR3200WithDownsampling, codec, &block, &stream.font);
		KeRestoreFloatingPointState(&save);
	}
	else
		nciEncodeSCMR3200WithDownsampling(codec, &block, &stream.font);
	return 0;
}

HRESULT CVoiceEncoder::SetVoiceMask(const _XHV_VOICE_MASK *in)
{
	HRESULT result = 0;
	tagVoicePropertiesBlock *font = &stream.font;
	_XHV_VOICE_MASK mask = *in;

	memset(font, 0, sizeof(*font));
	if (nciCreateVoiceFont(font, &mask))
	{
		result = E_FAIL_;
		memset(font, 0, sizeof(*font));
	}
	return result;
}

HRESULT CVoiceEncoder::InitEncoder()
{
	HRESULT result = 0;
	if (function_337570(&codec, 1))
	{
		result = E_NOMEMORY_;
		function_336d51();
	}
	threshold = 600;
	return result;
}

BOOL CVoiceEncoder::VADPass(byte *data)
{
	stream.was_talking = stream.talking;
	stream.talking = VADEngine(data, threshold);
	if (stream.talking)
	{
		stream.silence_time = 0;
		threshold = 800;
	}
	else
	{
		stream.silence_time += 20;
		threshold = 600;
		stream.talking = stream.silence_time <= 200;
	}
	if ((!stream.talking && stream.was_talking) || stream.spurt_time > 30000)
	{
		stream.field_0++;
		stream.spurt_time = 0;
	}
	if (stream.talking)
		stream.spurt_time += 20;
	return stream.talking;
}

void CWMAVoiceEncoder::function_336f12()
{
	if (codec)
	{
		wmavencDelete(codec);
		codec = 0;
	}
}

HRESULT CWMAVoiceEncoder::Process(byte *in, byte *out, DWORD, DWORD *written)
{
	DWORD used = 0;
	HRESULT result = 0;

	short *mono = samples;
	for (DWORD i = 0; i < 0xa0; i++)
		mono[i] = (((short *)in)[i * 2] + ((short *)in)[i * 2 + 1]) >> 1;
	if (wmavencEncode(codec, mono, sizeof(samples), &used, 0, 0, out, format.block_align, written, 0, 0, 0, 0, 0, 0) < 0)
	{
		*written = 0;
		result = E_FAIL_;
	}
	return result;
}

HRESULT CWMAVoiceEncoder::Flush(byte *out, DWORD size, DWORD *written)
{
	DWORD bytes = 0;
	HRESULT result = 0;
	DWORD total = 0;

	do
	{
		DWORD count = format.block_align < size ? format.block_align : size;
		if (wmavencFlush(codec, out, count, &bytes, 0, 0, 0, 0, 0, 0) != 0)
		{
			result = E_FAIL_;
			goto done;
		}
		total += bytes;
		out += bytes;
		size -= bytes;
	} while (bytes > 0 && size > 0);
	*written = total;
	function_336f12();
done:
	return result;
}

DWORD CWMAVoiceEncoder::GenerateWAVHeader(byte *out, DWORD)
{
	memset(out, 0, 0x40);
	*(DWORD *)out = 0x46464952;   // "RIFF"
	out += 4;
	*(DWORD *)out = 0;
	out += 4;
	*(DWORD *)out = 0x45564157;   // "WAVE"
	out += 4;
	*(DWORD *)out = 0x20746d66;   // "fmt "
	out += 4;
	*(DWORD *)out = sizeof(s_mail_wave_header);
	out += 4;

	s_mail_wave_header *header = (s_mail_wave_header *)out;
	header->tag = 10;
	header->bits_per_sample = 16;
	header->bytes_per_second = format.bytes_per_second;
	header->block_align = format.block_align;
	header->channels = format.channels;
	header->samples_per_second = format.samples_per_second;
	header->field_18 = 0;
	header->field_1c = 0;
	header->extra_size = 0x2e;
	header->valid_bits = 16;
	header->channel_mask = 4;
	header->field_20 = format.field_30;
	header->field_22 = 0;
	header->field_24 = format.field_34;
	header->field_28 = format.field_38;
	header->field_2c = format.field_3c;
	header->field_30 = 0;
	header->field_34 = 0;
	header->field_38 = 0;
	header->field_3c = 0;
	out += sizeof(s_mail_wave_header);
	*(DWORD *)out = 0x61746164;   // "data"
	out += 4;
	*(DWORD *)out = 0;
	return 0x5c;
}

void CWMAVoiceEncoder::UpdateWAVFileSize(byte *out, DWORD size)
{
	*(DWORD *)(out + 4) = size + 0x54;
	*(DWORD *)(out + 0x58) = size;
}

HRESULT CWMAVoiceEncoder::function_3370ca(BOOL restart)
{
	HRESULT result = 0;

	if (codec)
	{
		if (!restart)
			return E_FAIL_;
		function_336f12();
	}
	if (wmavencNew(&codec) < 0)
		result = E_NOMEMORY_;
	else
	{
		memset(&format, 0, sizeof(format));
		format.samples_per_second = 8000;
		format.channels = 1;
		format.bytes_per_second = 625;
		format.field_18 = 5;
		format.field_28 = 1;
		if (wmavencInitFormat(&format, 8000, 1, 625, 5, 1) < 0 || function_337f67(codec, &format) < 0)
			result = E_FAIL_;
	}
	if (FAILED(result))
		function_336f12();
	return result;
}

void CVoiceDecoder::function_337157()
{
	if (codec)
	{
		function_3375c0(&codec);
		codec = 0;
	}
}

HRESULT CVoiceDecoder::Process(byte *in, byte *out)
{
	HRESULT result = 0;
	int error;
	NCI_CODEC_IO_BLOCK block;

	memset(&block, 0, sizeof(block));
	block.input = out;
	block.output = in + 2;
	block.field_12 = 8;
	block.field_c = 9;
	if (in_deferred_call())
	{
		KFLOATING_SAVE save;
		KeSaveFloatingPointState(&save);
		error = CallDecoderWithStack(data_484394, nciDecodeSCMR3200, codec, &block, 0);
		KeRestoreFloatingPointState(&save);
	}
	else
		error = nciDecodeSCMR3200(codec, &block, 0);
	if (error)
		result = E_FAIL_;
	return result;
}

HRESULT CVoiceDecoder::InitDecoder()
{
	HRESULT result = 0;
	if (function_337590(&codec, 0))
	{
		result = E_NOMEMORY_;
		function_337157();
	}
	return result;
}

void CWMAVoiceDecoder::function_337262()
{
	if (codec)
	{
		wmavdecDelete(codec);
		codec = 0;
	}
}

HRESULT CWMAVoiceDecoder::Process(byte *out, DWORD size)
{
	HRESULT result = 0;
	DWORD used = 0;
	DWORD written = 0;
	DWORD samples = 0;
	int status;

	do
	{
		if (chunk == 0)
		{
			if (remaining == 0)
			{
				if (field_54 == 0)
				{
					status = wmavdecFlushSetup(codec);
					field_54 = 1;
					if (status == 4 || status == 0x80004005)
					{
						result = 1;
						goto done;
					}
				}
				flushed = 0;
			}
			else
			{
				flushed = 1;
				chunk = remaining < format.block_align ? remaining : format.block_align;
			}
		}
		do
		{
			status = CallWMAVoiceDecodeWithStack(data_484394, wmavdecDecode, codec, data, chunk, &used, flushed, 0, &samples);
			if (status == 0x80004005)
			{
				result = 1;
				goto done;
			}
			data += used;
			remaining -= used;
			chunk -= used;
			flushed = 0;
			if (samples)
			{
				DWORD count = samples;
				if (CallWMAVoiceGetPCMWithStack(data_484394, wmavdecGetPCM, codec, &count, out, size, &written, 0) != 0)
				{
					result = 1;
					goto done;
				}
				if (written != format.bytes_per_frame * count)
				{
					result = 1;
					goto done;
				}
				out += written;
				size -= written;
			}
		} while (status != 4 && status != 0x80040004 && size >= format.bytes_per_frame);
	} while (size >= format.bytes_per_frame);
done:
	return result;
}

HRESULT CWMAVoiceDecoder::function_33739f(const byte *in, DWORD)
{
	HRESULT result = E_FAIL_;

	memset(&format, 0, sizeof(format));
	if (memcmp(in, "RIFF", 4) == 0)
	{
		in += 4;
		DWORD size = *(DWORD *)in;
		if (size > 0x40)
		{
			in += 4;
			if (memcmp(in, "WAVE", 4) == 0)
			{
				in += 4;
				if (memcmp(in, "fmt ", 4) == 0)
				{
					in += 4;
					if (*(DWORD *)in == sizeof(s_mail_wave_header))
					{
						in += 4;
						s_mail_wave_header *header = (s_mail_wave_header *)in;
						if (header->tag == 10 && header->bits_per_sample == 16 && header->channels == 1)
						{
							format.tag = 10;
							format.bytes_per_second = header->bytes_per_second;
							format.block_align = header->block_align;
							format.channels = header->channels;
							format.samples_per_second = header->samples_per_second;
							if (header->valid_bits == 16 && header->channel_mask == 4 && header->extra_size == 0x2e)
							{
								format.field_30 = header->field_20;
								format.field_34 = header->field_24;
								format.field_38 = header->field_28;
								format.field_3c = header->field_2c;
								in += sizeof(s_mail_wave_header);
								if (memcmp(in, "data", 4) == 0)
								{
									in += 4;
									DWORD bytes = *(DWORD *)in;
									if (bytes == size - 0x54)
									{
										in += 4;
										chunk = 0;
										data = (byte *)in;
										remaining = bytes;
										result = 0;
									}
								}
							}
						}
					}
				}
			}
		}
	}
	return result;
}

HRESULT CWMAVoiceDecoder::function_3374b0()
{
	HRESULT result = 0;
	if (wmavdecNew(&codec) < 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	memset(&format, 0, sizeof(format));
done:
	if (FAILED(result))
		function_337262();
	return result;
}

HRESULT CWMAVoiceDecoder::InitDecoderFromWAVStream(const byte *in, DWORD size)
{
	HRESULT result;

	if (codec)
		return E_FAIL_;
	result = function_3374b0();
	if (SUCCEEDED(result))
	{
		result = function_33739f(in, size);
		if (SUCCEEDED(result))
		{
			format.field_24 = 0;
			format.bytes_per_frame = 2;
			if (wmavdecInit(codec, &format) < 0)
				result = E_FAIL_;
			else
			{
				field_54 = 0;
				flushed = 1;
			}
		}
	}
	return result;
}
}
