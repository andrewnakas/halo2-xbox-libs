// Voice engine, local talker: state changes when devices come and go, modes, and the packets of microphone and headphone.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;


CLocalTalker::CLocalTalker() :
	port(-1), removed(1), change(0), packet_index(0), packet_count(0), field_50(0)
{
	microphone = 0;
	headphone = 0;
	microphone_buffer = 0;
	headphone_buffer = 0;
	proxy = 0;
	mode = 0;
	packets = 0;
	max_packets = 0;
	field_44 = 0;
	field_48 = 0;
	field_4c = 0;
	field_54 = 0;
	field_58 = 0;
	field_5c = 0;
	field_60 = 0;
	mail_state = 0;
	mail_buffer = 0;
	mail_written = 0;
	mail_size = 0;
	mail_max_time = 0;
	mail_time = 0;
}

void CLocalTalker::function_334b23()
{
	proxy->InactiveOutputPacket();
}

void CLocalTalker::LoopbackModeProcessFrame(CRemoteTalker *talker)
{
	if (proxy->LBOutputPacket())
	{
		byte *packet = proxy->EncodeOutputPacket();
		talker->SubmitIncomingVoicePacket(packet, 10);
	}
}

void CLocalTalker::function_334b52()
{
	if (proxy)
		proxy->DisableEncoding();
}

void CLocalTalker::ShutdownVoiceChatMode()
{
	if (proxy)
		proxy->DisableEncoding();
	XHVSysFree(packets, 0x21);
	packets = 0;
}

void CLocalTalker::function_334b7e()
{
	if (proxy)
		proxy->DisableVoiceMailEncoding();
}

void CLocalTalker::SwitchToProcessingMode(CBaseMode *new_mode)
{
	if (mode != new_mode)
	{
		KIRQL irql = KeRaiseIrqlToDpcLevel();
		previous_mode = mode;
		mode->RemoveLocalTalker(this);
		mode = new_mode;
		mode->AddLocalTalker(this);
		KfLowerIrql(irql);
	}
}

HRESULT CLocalTalker::function_334bc6()
{
	if (proxy)
		proxy->field_90 = 1;
	if (microphone)
	{
		microphone->Release();
		microphone = 0;
	}
	if (headphone)
	{
		headphone->Release();
		headphone = 0;
	}
	return 0;
}

HRESULT CLocalTalker::OnDPCRemoval()
{
	removed = 1;
	SwitchToProcessingMode((CBaseMode *)data_417370);
	change = change == 2 ? 0 : 1;
	return 0;
}

HRESULT CLocalTalker::OnDPCInsertion()
{
	if (microphone == 0)
		change = change == 1 ? 3 : 2;
	removed = 0;
	return 0;
}

HRESULT CLocalTalker::GetMicrophonePacket(_XMEDIAPACKET *packet, DWORD index)
{
	memset(packet, 0, sizeof(*packet));
	packet->buffer = microphone_buffer + index * 0x280;
	packet->size = 0x280;
	packet->context = (void *)index;
	return 0;
}

HRESULT CLocalTalker::GetHeadphonePacket(_XMEDIAPACKET *packet, DWORD index)
{
	memset(packet, 0, sizeof(*packet));
	packet->buffer = headphone_buffer + index * 0x280;
	packet->size = 0x280;
	packet->context = (void *)index;
	return 0;
}

void CLocalTalker::MicrophoneCallbackWork(void *context)
{
	ITitleXHV *title = data_48428c->title;
	KFLOATING_SAVE save;
	_XMEDIAPACKET packet;
	BOOL talking;

	KeSaveFloatingPointState(&save);
	GetMicrophonePacket(&packet, (DWORD)context);
	talking = 0;
	if (data_48428c->talkers[port])
		title->MicrophoneData(port, packet.size, packet.buffer, &talking);
	proxy->InputPacket((byte *)packet.buffer, talking);
	microphone->Process(0, &packet);
	KeRestoreFloatingPointState(&save);
}

void CLocalTalker::HeadphoneCallbackWork(void *context)
{
	DWORD size = 0;
	DWORD position = 0;
	void *buffer = 0;
	_XMEDIAPACKET packet;

	GetHeadphonePacket(&packet, (DWORD)context);
	if (mode->UsesHeadphone())
	{
		data_48428c->GetSRCInfo((word)port, &size, &buffer, &position);
		DWORD available = (position - source_offset + size) % size;
		word *to = (word *)packet.buffer;
		DWORD *from = (DWORD *)((byte *)buffer + source_offset);
		DWORD count = 0x140;
		if (size - source_offset < 0x500)
		{
			DWORD first = (size - source_offset) / 4;
			for (DWORD i = 0; i < first; i++)
				*to++ = (word)(*from++ >> 16);
			from = (DWORD *)buffer;
			count = 0x140 - first;
		}
		for (DWORD i = 0; i < count; i++)
			*to++ = (word)(*from++ >> 16);
		if (available >= 0x500)
			source_offset = (source_offset + 0x500) % size;
		else
			source_offset = (position + size - 0x280) % size;
		headphone->Process(&packet, 0);
	}
}

HRESULT CLocalTalker::SetProcessingMode(void *new_mode)
{
	HRESULT result = ((CBaseMode *)new_mode)->ValidateSet();
	if (SUCCEEDED(result))
	{
		if (!removed && !change)
			SwitchToProcessingMode((CBaseMode *)new_mode);
		else
			previous_mode = (CBaseMode *)new_mode;
	}
	return result;
}
