// Voice engine: the engine object (setup, talkers by port, processing modes, timer) and its exported wrappers.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

void __stdcall engine_timer_332f4c(KDPC *, void *, void *, void *);

_DSEFFECTMAP *CXHVEngine::GetEffectMap(DWORD index)
{
	_DSEFFECTMAP *map = (_DSEFFECTMAP *)params.effects;
	if (map)
		map = &params.effects->maps[params.first_effect + index];
	return map;
}

CXHVEngine::CXHVEngine() :
	title(0), talker_memory(0), talker_count(0), microphones(0), headphones(0), last_microphones(0), last_headphones(0),
	field_64(0), references(1)
{
	memset(&params, 0, sizeof(params));
	memset(modes, 0, sizeof(modes));
	memset(talkers, 0, sizeof(talkers));
}

HRESULT CXHVEngine::EnableProcessingMode(void *p)
{
	CBaseMode *mode = (CBaseMode *)p;
	HRESULT result;

	if (modes[mode->GetId()])
		return 0;
	result = mode->AdditionalInitialize();
	if (SUCCEEDED(result))
	{
		if (talker_count)
			result = E_FAIL_;
		else
		{
			for (DWORD i = 0; i < params.max_local_talkers; i++)
			{
				result = mode->InitializeMode(&talker_memory[i]);
				if (FAILED(result))
				{
					for (DWORD j = 0; j < i; j++)
						mode->ShutdownMode(&talker_memory[j]);
					goto done;
				}
			}
			modes[mode->GetId()] = mode;
		}
	}
done:
	if (FAILED(result))
		mode->Shutdown();
	return result;
}

HRESULT CXHVEngine::RegisterLocalTalker(DWORD port)
{
	HRESULT result = 0;
	DWORD i = 0;

	if (title == 0)
		result = E_FAIL_;
	else if (talker_count == params.max_local_talkers)
		result = E_FAIL_;
	else if (talkers[port])
		result = E_FAIL_;
	else
	{
		for (; i < params.max_local_talkers; i++)
			if (talker_memory[i].port == -1)
				break;
		talker_memory[i].port = port;
		talkers[port] = &talker_memory[i];
		talker_count++;
	}
	return result;
}

HRESULT CXHVEngine::function_33286e(DWORD port, void *mode)
{
	CLocalTalker *talker = talkers[port];
	if (talker)
		return talker->SetProcessingMode(mode);
	return E_FAIL_;
}

HRESULT CXHVEngine::SetVoiceMask(DWORD port, const _XHV_VOICE_MASK *mask)
{
	CLocalTalker *talker = talkers[port];
	HRESULT result;
	if (talker && modes[2])
		result = modes[2]->SetVoiceMask(talker, mask);
	else if (talker && modes[1])
		result = modes[1]->SetVoiceMask(talker, mask);
	else
		result = E_FAIL_;
	return result;
}

HRESULT CXHVEngine::function_3328cb(DWORD port, _XHV_LOCAL_TALKER_STATUS *status)
{
	CLocalTalker *talker = talkers[port];
	if (talker)
		return talker->GetLocalTalkerStatus(status);
	return E_FAIL_;
}

HRESULT CXHVEngine::RegisterRemoteTalker(_XUID xuid)
{
	if (modes[2])
		return modes[2]->RegisterRemoteTalker(xuid);
	return E_FAIL_;
}

HRESULT CXHVEngine::UnregisterRemoteTalker(_XUID xuid)
{
	if (modes[2])
		return modes[2]->UnregisterRemoteTalker(xuid);
	return E_FAIL_;
}

HRESULT CXHVEngine::GetRemoteTalkers(DWORD *count, _XUID *xuids)
{
	if (modes[2])
		return modes[2]->GetRemoteTalkers(count, xuids);
	return E_FAIL_;
}

HRESULT CXHVEngine::SubmitIncomingVoicePacket(_XUID xuid, void *data, DWORD size)
{
	if (modes[2])
		return modes[2]->SubmitIncomingVoicePacket(xuid, data, size);
	return E_FAIL_;
}

BOOL CXHVEngine::IsTalking(_XUID xuid)
{
	BOOL result = 0;
	if (modes[2])
		result = modes[2]->IsTalking(xuid);
	return result;
}

HRESULT CXHVEngine::SetMixBinMapping(_XUID xuid, DWORD port, const _DSMIXBINS *mixbins)
{
	if (modes[2])
		return modes[2]->SetMixBinMapping(xuid, port, mixbins);
	return E_FAIL_;
}

HRESULT CXHVEngine::SetPlaybackPriority(_XUID xuid, DWORD port, DWORD priority)
{
	if (modes[2])
		return modes[2]->SetPlaybackPriority(xuid, port, priority);
	return E_FAIL_;
}

HRESULT CXHVEngine::SetMaxPlaybackStreamsCount(DWORD count)
{
	if (modes[2])
		return modes[2]->SetMaxPlaybackStreamsCount(count);
	return E_FAIL_;
}

void CXHVEngine::ShutdownProcessingModes()
{
	for (DWORD i = 4; ; i--)
	{
		if (modes[i])
		{
			for (DWORD j = 0; j < params.max_local_talkers; j++)
				modes[i]->ShutdownMode(&talker_memory[j]);
			modes[i]->Shutdown();
		}
		if (i == 0)
			break;
	}
}

void CXHVEngine::ShutdownEngine()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	KeCancelTimer(&data_484248);
	for (DWORD i = 0; i < 4; i++)
	{
		if (talkers[i])
		{
			talkers[i]->SwitchToProcessingMode((CBaseMode *)data_417370);
			talkers[i] = 0;
		}
	}
	KfLowerIrql(irql);
	ShutdownProcessingModes();
	if (talker_memory)
	{
		delete[] talker_memory;
		talker_memory = 0;
	}
	data_484390 = 0;
	data_48428c = 0;
	ReleaseCustomStack();
}

CBaseMode *CXHVEngine::GetProcessingMode(DWORD id)
{
	return modes[id];
}

void CXHVEngine::ScheduleWork(DWORD milliseconds)
{
	next_time.QuadPart += milliseconds * 10000;
	KeSetTimer(&data_484248, next_time, &data_484270);
}

HRESULT CXHVEngine::CheckDeviceChanges()
{
	last_microphones = microphones;
	last_headphones = headphones;
	microphones = function_409884(&data_4088b0, 0, 0);
	headphones = function_409884(&data_4088bc, 0, 0);
	DWORD microphones_gone = last_microphones & ~microphones;
	DWORD headphones_gone = last_headphones & ~headphones;
	for (DWORD i = 0; i < 4; i++)
	{
		if ((microphones_gone & (1 << i)) || (headphones_gone & (1 << i)))
		{
			if (talkers[i] && !talkers[i]->removed)
				talkers[i]->OnDPCRemoval();
		}
		if ((microphones & (1 << i)) && (headphones & (1 << i)))
		{
			if (talkers[i] && talkers[i]->removed)
				talkers[i]->OnDPCInsertion();
		}
	}
	return 0;
}

HRESULT CXHVEngine::NotifyDeviceChanges()
{
	if (title == 0)
		return E_FAIL_;
	for (DWORD i = 0; i < 4; i++)
		if (talkers[i])
			talkers[i]->ApplyDeviceChanges(title);
	return 0;
}

void CXHVEngine::DisableLocalTalker(DWORD port)
{
	talkers[port]->SwitchToProcessingMode((CBaseMode *)data_417370);
	talkers[port]->OnRemoval();
	talkers[port]->port = -1;
	talkers[port] = 0;
	talker_count--;
}

HRESULT CXHVEngine::GetSRCInfo(DWORD port, DWORD *size, void **buffer, DWORD *position)
{
	_DSEFFECTMAP *map = GetEffectMap(port);
	if (map == 0)
		return E_FAIL_;
	s_effect_state *state = map->state;
	if (size)
		*size = map->buffer_size;
	if (buffer)
		*buffer = map->buffer;
	if (position)
		*position = state->position;
	return 0;
}

HRESULT CXHVEngine::function_332ce1(DWORD port, DWORD duration, DWORD size, byte *buffer)
{
	CLocalTalker *talker = talkers[port];
	if (talker && modes[4] && talkers)
		return modes[4]->VoiceMailRecord(talker, duration, size, buffer);
	return E_FAIL_;
}

HRESULT CXHVEngine::function_332d1e(DWORD port, DWORD size, const byte *data, BOOL headphone)
{
	CLocalTalker *talker = talkers[port];
	if (talker && modes[4] && talkers)
		return modes[4]->VoiceMailPlay(talker, size, data, headphone);
	return E_FAIL_;
}

HRESULT CXHVEngine::function_332d5b(DWORD port)
{
	CLocalTalker *talker = talkers[port];
	if (talker && modes[4] && talkers)
		return modes[4]->VoiceMailStop(talker, 1);
	return E_FAIL_;
}

HRESULT __stdcall enable_processing_mode_332d8f(CXHVEngine *engine, void *mode)
{
	return engine->EnableProcessingMode(mode);
}

extern "C" HRESULT __stdcall XHVEngine_SetCallbackInterface(CXHVEngine *engine, ITitleXHV *title)
{
	engine->title = title;
	return 0;
}

HRESULT __stdcall register_local_talker_332da3(CXHVEngine *engine, DWORD port)
{
	return engine->RegisterLocalTalker(port);
}

HRESULT __stdcall set_processing_mode_332da8(CXHVEngine *engine, DWORD port, void *mode)
{
	return engine->function_33286e(port, mode);
}

HRESULT __stdcall set_voice_mask_332dad(CXHVEngine *engine, DWORD port, const _XHV_VOICE_MASK *mask)
{
	return engine->SetVoiceMask(port, mask);
}

HRESULT __stdcall get_local_talker_status_332db2(CXHVEngine *engine, DWORD port, _XHV_LOCAL_TALKER_STATUS *status)
{
	return engine->function_3328cb(port, status);
}

HRESULT __stdcall register_remote_talker_332db7(CXHVEngine *engine, _XUID xuid)
{
	return engine->RegisterRemoteTalker(xuid);
}

HRESULT __stdcall unregister_remote_talker_332dd3(CXHVEngine *engine, _XUID xuid)
{
	return engine->UnregisterRemoteTalker(xuid);
}

HRESULT __stdcall get_remote_talkers_332def(CXHVEngine *engine, DWORD *count, _XUID *xuids)
{
	return engine->GetRemoteTalkers(count, xuids);
}

HRESULT __stdcall submit_incoming_voice_packet_332df4(CXHVEngine *engine, _XUID xuid, void *data, DWORD size)
{
	return engine->SubmitIncomingVoicePacket(xuid, data, size);
}

BOOL __stdcall is_talking_332e18(CXHVEngine *engine, _XUID xuid)
{
	return engine->IsTalking(xuid);
}

HRESULT __stdcall set_mixbin_mapping_332e34(CXHVEngine *engine, _XUID xuid, DWORD port, const _DSMIXBINS *mixbins)
{
	return engine->SetMixBinMapping(xuid, port, mixbins);
}

HRESULT __stdcall set_playback_priority_332e58(CXHVEngine *engine, _XUID xuid, DWORD port, DWORD priority)
{
	return engine->SetPlaybackPriority(xuid, port, priority);
}

HRESULT __stdcall set_max_playback_streams_332e7c(CXHVEngine *engine, DWORD count)
{
	return engine->SetMaxPlaybackStreamsCount(count);
}

HRESULT __stdcall voice_mail_record_332e81(CXHVEngine *engine, DWORD port, DWORD duration, DWORD size, byte *buffer)
{
	return engine->function_332ce1(port, duration, size, buffer);
}

HRESULT __stdcall voice_mail_play_332e8a(CXHVEngine *engine, DWORD port, DWORD size, const byte *data, BOOL headphone)
{
	return engine->function_332d1e(port, size, data, headphone);
}

HRESULT __stdcall voice_mail_stop_332e93(CXHVEngine *engine, DWORD port)
{
	return engine->function_332d5b(port);
}

HRESULT CXHVEngine::DoWork()
{
	NotifyDeviceChanges();
	for (DWORD i = 0; i < 5; i++)
		if (modes[i])
			modes[i]->DoWork();
	return 0;
}

HRESULT CXHVEngine::UnregisterLocalTalker(DWORD port)
{
	HRESULT result = 0;
	if (talkers[port])
		DisableLocalTalker(port);
	else
		result = E_FAIL_;
	return result;
}

HRESULT CXHVEngine::DoDPCWork()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	CheckDeviceChanges();
	for (DWORD i = 0; i < 5; i++)
		if (modes[i])
			modes[i]->ProcessFrame();
	KfLowerIrql(irql);
	return 0;
}

HRESULT __stdcall do_work_332f22(CXHVEngine *engine)
{
	return engine->DoWork();
}

HRESULT __stdcall unregister_local_talker_332f27(CXHVEngine *engine, DWORD port)
{
	return engine->UnregisterLocalTalker(port);
}

void __stdcall engine_timer_332f4c(KDPC *, void *, void *, void *)
{
	data_48428c->ScheduleWork(20);
	data_48428c->DoDPCWork();
}

HRESULT CXHVEngine::InitEngine(_XHV_RUNTIME_PARAMS *in)
{
	HRESULT result;

	params = *in;
	if (params.headphone)
		data_484390 = 1;
	data_484290.extra_size = 0;
	data_484290.channels = 1;
	data_484290.samples_per_second = 16000;
	data_484290.bits_per_sample = 16;
	data_484290.block_align = 2;
	data_484290.bytes_per_second = 32000;
	data_484290.tag = 1;
	result = InitializeCustomStack();
	if (SUCCEEDED(result))
	{
		talker_memory = new CLocalTalker[in->max_local_talkers];
		if (talker_memory == 0)
			result = E_NOMEMORY_;
		else
		{
			result = EnableProcessingMode(data_417370);
			if (SUCCEEDED(result))
			{
				KeInitializeTimerEx(&data_484248, NotificationTimer);
				KeInitializeDpc(&data_484270, engine_timer_332f4c, this);
				KeQuerySystemTime(&next_time);
				ScheduleWork(0);
			}
		}
	}
	return result;
}

extern "C" HRESULT __stdcall XHVEngineCreate(_XHV_RUNTIME_PARAMS *params, CXHVEngine **out)
{
	HRESULT result;

	*out = 0;
	data_48428c = new CXHVEngine;
	if (data_48428c == 0)
		result = E_NOMEMORY_;
	else
	{
		result = data_48428c->InitEngine(params);
		if (SUCCEEDED(result))
			*out = data_48428c;
		else
		{
			delete data_48428c;
			data_48428c = 0;
		}
	}
	return result;
}

inline long decrement(volatile long *value)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, value
		xadd [ecx], eax
		dec eax
	}
}

ULONG CXHVEngine::Release()
{
	ULONG count = decrement(&references);
	if (count == 0)
		delete this;
	return count;
}

ULONG __stdcall release_3330f8(CXHVEngine *engine)
{
	return engine->Release();
}
