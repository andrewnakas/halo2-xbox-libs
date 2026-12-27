// Voice engine, local talker: voice detection, chat packets to the title, voice mail recording, opening and closing of
// the devices, set-up for each mode.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

HRESULT CLocalTalker::function_334e41(const _XHV_VOICE_MASK *mask)
{
	return proxy->SetVoiceMask(mask);
}

HRESULT CLocalTalker::GetLocalTalkerStatus(_XHV_LOCAL_TALKER_STATUS *status)
{
	status->removed = removed;
	if (!removed)
		status->talking = proxy->VoiceDetected();
	else
		status->talking = 0;
	return 0;
}

HRESULT CLocalTalker::VADPass()
{
	if (proxy->VCOutputPacket())
	{
		if (proxy->VoiceDetected())
		{
			if (voice_time < 340)
				voice_time += 20;
		}
		else
		{
			if (voice_time > 0)
				voice_time -= 20;
		}
		return 0;
	}
	return E_FAIL_;
}

void CLocalTalker::CompressVoiceChatPacketForNetwork()
{
	byte *packet = proxy->EncodeOutputPacket();
	memcpy(packets + packet_index * 10, packet, 10);
	exchange(&packet_index, (packet_index + 1) % max_packets);
	increment(&packet_count);
}

void CLocalTalker::FlushVoiceMail()
{
	DWORD written = 0;
	if (mail_size > mail_written)
		proxy->function_33478e(mail_buffer + mail_written, mail_size - mail_written, &written);
	mail_written += written;
}

void CLocalTalker::function_334f3a()
{
	if (mail_state == 3 && mail_buffer)
	{
		FlushVoiceMail();
		proxy->function_3348ac(mail_buffer, mail_written);
		KIRQL irql = KeRaiseIrqlToDpcLevel();
		mail_buffer = 0;
		mail_state = 4;
		KfLowerIrql(irql);
		data_48428c->title->MailRecorded(port, mail_time, mail_written);
	}
}

void CLocalTalker::ResetVCOutputCycle()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	exchange(&packet_index, 0);
	exchange(&packet_count, 0);
	KfLowerIrql(irql);
}

void CLocalTalker::SendOutputData(ITitleXHV *title)
{
	DWORD count = packet_count < max_packets ? packet_count : max_packets;
	for (DWORD i = 0; i < count; i++)
		title->PacketReady(port, 10, packets + i * 10);
	ResetVCOutputCycle();
}

HRESULT CLocalTalker::function_335017(DWORD duration, DWORD size, byte *buffer)
{
	HRESULT result = E_FAIL_;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (mail_state != 0)
	{
		mail_buffer = buffer;
		mail_size = size;
		mail_written = 0;
		mail_time = 0;
		mail_max_time = duration - duration % 20;
	}
	KfLowerIrql(irql);
	if (mail_state != 0)
	{
		memset(buffer, 0, size);
		mail_written = proxy->function_33482b(mail_buffer, mail_size);
		if (mail_written != 0)
		{
			mail_state = 1;
			result = 0;
		}
	}
	return result;
}

HRESULT CLocalTalker::function_3350a8()
{
	HRESULT result = E_FAIL_;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (mail_state == 4 || mail_state == 3 || mail_state == 0)
		result = 0;
	else if (mail_state == 1 || mail_state == 2)
	{
		mail_state = 3;
		result = 0;
	}
	KfLowerIrql(irql);
	return result;
}

CMicrophoneProxy::CMicrophoneProxy(BOOL custom) :
	input_index(0), output_index(0), encoder(0), frame(0), talking(0), custom_detection(custom), mail_encoder(0),
	mail_input_index(0), mail_output_index(0), field_90(1)
{
}

CMicrophoneProxy::~CMicrophoneProxy()
{
	function_3361a4();
}

void __stdcall CLocalTalker::function_3351a9(void *talker, void *packet, DWORD status)
{
	if (status == 0)
		((CLocalTalker *)talker)->MicrophoneCallbackWork(packet);
}

void __stdcall CLocalTalker::function_3351c0(void *talker, void *packet, DWORD status)
{
	if (status == 0)
		((CLocalTalker *)talker)->HeadphoneCallbackWork(packet);
}

HRESULT CLocalTalker::function_3351d7()
{
	HRESULT result;
	if (headphone_buffer == 0)
	{
		headphone_buffer = (byte *)XHVSysAlloc(0x500, 0x21);
		if (headphone_buffer == 0)
		{
			result = E_NOMEMORY_;
			goto done;
		}
	}
	result = proxy->EnableEncoding();
done:
	if (FAILED(result))
		function_334b52();
	return result;
}

HRESULT CLocalTalker::InitializeVoiceChatMode()
{
	HRESULT result;
	if (max_packets == 0)
	{
		result = E_FAIL_;
		goto done;
	}
	voice_time = 0;
	if (headphone_buffer == 0)
	{
		headphone_buffer = (byte *)XHVSysAlloc(0x500, 0x21);
		if (headphone_buffer == 0)
		{
			result = E_NOMEMORY_;
			goto done;
		}
	}
	result = proxy->EnableEncoding();
	if (SUCCEEDED(result))
	{
		packets = (byte *)XHVSysAlloc(max_packets * 10, 0x21);
		if (packets == 0)
			result = E_NOMEMORY_;
	}
done:
	if (FAILED(result))
		ShutdownVoiceChatMode();
	return result;
}

HRESULT CLocalTalker::function_335284()
{
	HRESULT result;
	if (headphone_buffer == 0)
	{
		headphone_buffer = (byte *)XHVSysAlloc(0x500, 0x21);
		if (headphone_buffer == 0)
		{
			result = E_NOMEMORY_;
			goto done;
		}
	}
	result = proxy->function_334a37();
done:
	if (FAILED(result))
		function_334b7e();
	return result;
}

HRESULT CLocalTalker::OnRemoval()
{
	change = 0;
	function_334bc6();
	removed = 1;
	return 0;
}

HRESULT CLocalTalker::ResetMicrophone()
{
	_XMEDIAPACKET packet;

	CMicrophoneProxy *device = proxy;
	device->input_index = 0;
	device->output_index = 0;
	for (DWORD i = 0; i < 2; i++)
	{
		GetMicrophonePacket(&packet, i);
		if (FAILED(microphone->Process(0, &packet)))
			return E_FAIL_;
	}
	return 0;
}

HRESULT CLocalTalker::ResetHeadphone()
{
	_XMEDIAPACKET packet;

	if (headphone == 0)
		return 0;
	if (mode->UsesHeadphone())
		data_48428c->GetSRCInfo((word)port, 0, 0, &source_offset);
	for (DWORD i = 0; i < 2; i++)
	{
		GetHeadphonePacket(&packet, i);
		memset(packet.buffer, 0, 0x280);
		if (FAILED(headphone->Process(&packet, 0)))
			return E_FAIL_;
	}
	return 0;
}

void CLocalTalker::function_3353bb()
{
	if (mail_state == 1)
	{
		HRESULT result = 0;
		DWORD written = 0;
		if (mail_size > mail_written)
			result = proxy->function_334729(mail_buffer + mail_written, mail_size - mail_written, &written);
		if (SUCCEEDED(result))
		{
			mail_written += written;
			if (mail_size <= mail_written || mail_max_time <= mail_time)
			{
				function_3350a8();
				function_334f3a();
			}
		}
		else
		{
			function_3350a8();
			data_48428c->title->MailStopped(port);
			function_334f3a();
		}
	}
}

void CLocalTalker::ShutdownInactiveMode()
{
	function_334bc6();
	if (proxy)
	{
		delete proxy;
		proxy = 0;
	}
	XHVSysFree(microphone_buffer, 0x21);
	microphone_buffer = 0;
	XHVSysFree(headphone_buffer, 0x21);
	headphone_buffer = 0;
}

HRESULT CLocalTalker::OnInsertion()
{
	HRESULT result;

	if (microphone)
		OnRemoval();
	result = open_communicator_411143(&microphone_type_4088b0, port, 2, &data_484290, function_3351a9, this, &microphone);
	if (FAILED(result))
		goto done;
	if (data_484390)
	{
		result = open_communicator_411143(&earphone_type_4088bc, port, 2, &data_484290, function_3351c0, this, &headphone);
		if (FAILED(result))
			goto done;
		if (headphone_buffer)
		{
			result = ResetHeadphone();
			if (FAILED(result))
				goto done;
		}
	}
	if (microphone_buffer)
	{
		result = ResetMicrophone();
		if (FAILED(result))
			goto done;
	}
	removed = 0;
	change = 0;
done:
	if (FAILED(result))
		OnRemoval();
	return result;
}

void CLocalTalker::ApplyDeviceChanges(ITitleXHV *title)
{
	switch (change)
	{
	case 1:
		OnRemoval();
		title->DeviceChanged(port, 1);
		break;
	case 2:
		OnInsertion();
		SwitchToProcessingMode(previous_mode);
		title->DeviceChanged(port, 0);
		break;
	case 3:
		OnRemoval();
		title->DeviceChanged(port, 1);
		OnInsertion();
		SwitchToProcessingMode(previous_mode);
		title->DeviceChanged(port, 0);
		break;
	}
}

HRESULT CLocalTalker::function_33556d()
{
	HRESULT result;

	if (microphone_buffer == 0)
	{
		microphone_buffer = (byte *)XHVSysAlloc(0x500, 0x21);
		if (microphone_buffer == 0)
		{
			result = E_NOMEMORY_;
			goto done;
		}
		mode = (CBaseMode *)data_417370;
		previous_mode = (CBaseMode *)data_417370;
	}
	proxy = new CMicrophoneProxy(data_48428c->params.custom_detection);
	if (proxy == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	result = proxy->InitializeMicrophoneProxy();
	if (SUCCEEDED(result))
	{
		if (data_48428c->params.headphone)
		{
			headphone_buffer = (byte *)XHVSysAlloc(0x500, 0x21);
			if (headphone_buffer == 0)
				result = E_NOMEMORY_;
		}
	}
done:
	if (FAILED(result))
		ShutdownInactiveMode();
	return result;
}
