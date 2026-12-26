// Voice engine: its heap functions and the microphone proxy (packets in, voice detection, encoders, voice mail ring).
// @flags /O1 /Oi
#include "xhv_lib.h"

namespace XHVNamespace
{
CEncoderInputStream::CEncoderInputStream() : field_0(0), field_2(0), spurt_time(0), talking(0), was_talking(0), silence_time(0)
{
	memset(&font, 0, sizeof(font));
}

CVoiceEncoder::CVoiceEncoder() : codec(0), threshold(0)
{
}

void *__stdcall XHVSysAlloc(unsigned int size, DWORD tag)
{
	void *p = function_012280(size, tag | 0x218a0000);
	if (p)
		memset(p, 0, size);
	return p;
}

void __stdcall XHVSysFree(void *p, DWORD tag)
{
	if (p)
		function_0122c0(p, tag ? tag | 0x218a0000 : 0x218a2000);
}

HRESULT CMicrophoneProxy::InputPacket(byte *data, BOOL is_talking)
{
	memcpy(input[input_index].data, data, 0x280);
	talking = is_talking;
	input_index = (input_index - 1) & 1;
	return 0;
}

BOOL CMicrophoneProxy::OutputPacket()
{
	memcpy(output.data, input[output_index].data, output.size);
	output.time = frame;
	output_index = (output_index - 1) & 1;
	frame = (frame + 1) & 0xfff;
	return 1;
}

byte *CMicrophoneProxy::EncodeOutputPacket()
{
	encoder->Process(output.data, output.time, encoded.data);
	return encoded.data;
}

HRESULT CMicrophoneProxy::function_334729(byte *out, DWORD size, DWORD *written)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	memcpy(mail_output.data, mail_input[mail_output_index].data, mail_input[mail_output_index].size);
	mail_output_index = (mail_output_index + 1) & 3;
	KfLowerIrql(irql);
	return mail_encoder->Process(mail_output.data, out, size, written);
}

HRESULT CMicrophoneProxy::function_33478e(byte *out, DWORD size, DWORD *written)
{
	return mail_encoder->Flush(out, size, written);
}

void CMicrophoneProxy::VADPass()
{
	if (custom_detection)
		encoder->stream.talking = talking;
	else
		encoder->VADPass(output.data);
}

BOOL CMicrophoneProxy::VCOutputPacket()
{
	if (OutputPacket())
	{
		VADPass();
		return 1;
	}
	return 0;
}

BOOL CMicrophoneProxy::function_3347ce()
{
	if (OutputPacket())
	{
		memcpy(mail_input[mail_input_index].data, output.data, output.size);
		mail_input_index = (mail_input_index + 1) & 3;
		return field_90;
	}
	return 0;
}

BOOL CMicrophoneProxy::InactiveOutputPacket()
{
	frame = (frame + 1) & 0xfff;
	return 1;
}

HRESULT CMicrophoneProxy::function_33482b(byte *buffer, DWORD size)
{
	if (SUCCEEDED(mail_encoder->function_3370ca(field_90)))
	{
		HRESULT result = mail_encoder->GenerateWAVHeader(buffer, size);
		if (SUCCEEDED(result))
		{
			KIRQL irql = KeRaiseIrqlToDpcLevel();
			mail_input_index = 0;
			mail_output_index = 0;
			for (DWORD i = 0; i < 4; i++)
				memset(mail_input[i].data, 0, mail_input[i].size);
			KfLowerIrql(irql);
		}
		return result;
	}
	return E_FAIL_;
}

void CMicrophoneProxy::function_3348ac(byte *buffer, DWORD size)
{
	mail_encoder->UpdateWAVFileSize(buffer, size);
}

HRESULT CMicrophoneProxy::SetVoiceMask(const _XHV_VOICE_MASK *mask)
{
	if (encoder == 0)
		return E_FAIL_;
	return encoder->SetVoiceMask(mask);
}

BOOL CMicrophoneProxy::VoiceDetected()
{
	if (encoder == 0)
		return 0;
	return encoder->stream.talking;
}

HRESULT CMicrophoneProxy::CCell::Init(DWORD bytes)
{
	size = bytes;
	data = (byte *)XHVSysAlloc(bytes, 0x21);
	if (data == 0)
		return E_NOMEMORY_;
	if (size == 0)
		return 0;
	return 0;
}

BOOL CMicrophoneProxy::LBOutputPacket()
{
	if (OutputPacket())
	{
		VADPass();
		if (encoder == 0 || !encoder->stream.talking)
			memset(output.data, 0, output.size);
		return 1;
	}
	return 0;
}

HRESULT CMicrophoneProxy::InitializeMicrophoneProxy()
{
	HRESULT result;
	for (DWORD i = 0; i < 2; i++)
	{
		result = input[i].Init(0x280);
		if (FAILED(result))
			goto done;
	}
	result = output.Init(0x280);
done:
	return result;
}

void CMicrophoneProxy::DisableEncoding()
{
	if (encoder)
	{
		delete encoder;
		encoder = 0;
	}
}

void CMicrophoneProxy::DisableVoiceMailEncoding()
{
	if (mail_encoder)
	{
		delete mail_encoder;
		mail_encoder = 0;
	}
}

HRESULT CMicrophoneProxy::EnableEncoding()
{
	HRESULT result = 0;
	if (encoder == 0)
	{
		encoder = new CVoiceEncoder;
		if (encoder == 0)
			result = E_NOMEMORY_;
		else
		{
			result = encoder->InitEncoder();
			if (SUCCEEDED(result))
				result = encoded.Init(10);
		}
		if (FAILED(result))
			DisableEncoding();
	}
	return result;
}

HRESULT CMicrophoneProxy::function_334a37()
{
	HRESULT result = 0;
	if (mail_encoder == 0)
	{
		mail_encoder = new CWMAVoiceEncoder;
		if (mail_encoder == 0)
			result = E_NOMEMORY_;
		else
		{
			for (DWORD i = 0; i < 4; i++)
			{
				result = mail_input[i].Init(0x280);
				if (FAILED(result))
					goto done;
			}
			result = mail_output.Init(0x280);
		}
done:
		if (FAILED(result))
			DisableVoiceMailEncoding();
	}
	return result;
}
}
