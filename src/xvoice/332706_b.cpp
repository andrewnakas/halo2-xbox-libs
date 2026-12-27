// Voice engine: the base, inactive and loopback modes, and the first half of the voice chat mode.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

HRESULT CBaseMode::RegisterRemoteTalker(_XUID)
{
	return E_FAIL_;
}

void CBaseMode::ResetLocalTalker(CLocalTalker *)
{
}

DWORD CBaseMode::GetId()
{
	return 0;
}

BOOL CBaseMode::IsTalking(_XUID)
{
	return 0;
}

HRESULT CBaseMode::SubmitIncomingVoicePacket(_XUID, void *, DWORD)
{
	return E_FAIL_;
}

HRESULT CBaseMode::unknown_40(DWORD)
{
	return E_FAIL_;
}

HRESULT CBaseMode::SetMixBinVolumes(_XUID, const _DSMIXBINS *)
{
	return E_FAIL_;
}

HRESULT CBaseMode::GetRemoteTalkers(DWORD *, _XUID *)
{
	return E_FAIL_;
}

BOOL CBaseMode::UsesHeadphone()
{
	return data_48428c->params.headphone;
}

void CBaseMode::AddLocalTalker(CLocalTalker *talker)
{
	DWORD i;
	for (i = 0; i < talker_count; i++)
		if (talker == talkers[i])
			break;
	if (i == talker_count)
	{
		talkers[i] = talker;
		talker_count++;
	}
	talker->ResetHeadphone();
}

void CBaseMode::RemoveLocalTalker(CLocalTalker *talker)
{
	if (talker_count > 0)
	{
		DWORD i;
		for (i = 0; i < talker_count; i++)
			if (talker == talkers[i])
				break;
		if (i < talker_count)
		{
			ResetLocalTalker(talkers[i]);
			talkers[i] = talkers[talker_count - 1];
			talkers[talker_count - 1] = 0;
			talker_count--;
		}
	}
}

HRESULT CBaseMode::AdditionalInitialize()
{
	HRESULT result = 0;

	talker_count = 0;
	max_talkers = data_48428c->params.max_local_talkers;
	talkers = (CLocalTalker **)XHVSysAlloc(max_talkers * sizeof(CLocalTalker *), 0x22);
	if (talkers == 0)
		result = E_NOMEMORY_;
	else
		for (DWORD i = 0; i < max_talkers; i++)
			talkers[i] = 0;
	return result;
}

void CBaseMode::Shutdown()
{
	XHVSysFree(talkers, 0x22);
	talkers = 0;
}

HRESULT CInactiveMode::InitializeMode(CLocalTalker *talker)
{
	return talker->function_33556d();
}

void CInactiveMode::ProcessFrame()
{
	for (DWORD i = 0; i < talker_count; i++)
		talkers[i]->function_334b23();
}

void CInactiveMode::ShutdownMode(CLocalTalker *talker)
{
	talker->ShutdownInactiveMode();
}

HRESULT CInactiveMode::ValidateSet()
{
	return this == data_48428c->GetProcessingMode(0) ? 0 : E_FAIL_;
}

HRESULT CLoopbackMode::InitializeMode(CLocalTalker *talker)
{
	return talker->function_3351d7();
}

void CLoopbackMode::ShutdownMode(CLocalTalker *talker)
{
	talker->function_334b52();
}

void CLoopbackMode::ProcessFrame()
{
	for (DWORD i = 0; i < talker_count; i++)
	{
		DWORD port = talkers[i]->port;
		talkers[i]->LoopbackModeProcessFrame(&remote[port]);
		remote[port].LoopbackModeProcessFrame();
	}
}

HRESULT CLoopbackMode::ValidateSet()
{
	return this == data_48428c->GetProcessingMode(1) ? 0 : E_FAIL_;
}

HRESULT CLoopbackMode::function_333330()
{
	HRESULT result = 0;
	_DSMIXBINS mixbins = {0};
	s_mixbin_volume pairs[4];

	sound_create_device(0, &sound, 0);
	if (sound == 0)
		result = E_NOMEMORY_;
	else
	{
		for (DWORD i = 0; i < 4; i++)
		{
			_DSEFFECTMAP *map = data_48428c->GetEffectMap(i);
			if (map == 0)
				return E_FAIL_;
			pairs[i].mixbin = (map->state->output_offset - 0x1400) >> 5;
			pairs[i].volume = 0;
		}
		mixbins.count = 1;
		remote = new CRemoteTalker[4];
		if (remote == 0)
			result = E_NOMEMORY_;
		else
			for (DWORD i = 0; i < 4 && SUCCEEDED(result); i++)
			{
				mixbins.pairs = &pairs[i];
				result = remote[i].InitializeLoopbackMode(&mixbins);
			}
	}
	return result;
}

void CLoopbackMode::Shutdown()
{
	CBaseMode::Shutdown();
	if (sound)
	{
		sound_device_release(sound);
		sound = 0;
	}
	if (remote)
	{
		for (DWORD i = 0; i < 4; i++)
			remote[i].ShutdownVoiceChatMode();
		delete[] remote;
		remote = 0;
	}
}

// the loopback mode's one is the same function
void CVoiceMailMode::ResetLocalTalker(CLocalTalker *talker)
{
	remote[talker->port].Reset();
}

HRESULT CLoopbackMode::AdditionalInitialize()
{
	HRESULT result = CBaseMode::AdditionalInitialize();
	if (SUCCEEDED(result))
	{
		data_484390 = 1;
		result = function_333330();
	}
	if (FAILED(result))
		Shutdown();
	return result;
}

void CVoiceChatMode::ScheduleEncoding(CLocalTalker *talker)
{
	work[work_count].type = 1;
	work[work_count].talker = talker;
	work_count++;
	work_time += 2;
}

void CVoiceChatMode::ScheduleDecoding(CRemoteTalker *talker)
{
	work[work_count].type = 2;
	work[work_count].talker = talker;
	work_count++;
	work_time++;
}

HRESULT CVoiceChatMode::InitializeMode(CLocalTalker *talker)
{
	talker->max_packets = data_48428c->params.max_packets;
	return talker->InitializeVoiceChatMode();
}

void CVoiceChatMode::ShutdownMode(CLocalTalker *talker)
{
	talker->ShutdownVoiceChatMode();
}

void CVoiceChatMode::ScheduleCompressPacketsForNetwork()
{
	DWORD budget = 2;
	DWORD next = 0;

	for (DWORD i = 0; i < talker_count && budget; i++)
	{
		CLocalTalker *talker = talkers[next];
		if (talker->proxy->VoiceDetected())
		{
			ScheduleEncoding(talker);
			for (DWORD j = next + 1; j < talker_count; j++)
				talkers[j - 1] = talkers[j];
			talkers[talker_count - 1] = talker;
			budget--;
		}
		else
			next++;
	}
}

void CVoiceChatMode::ScheduleDecompressPacketsForPlayback()
{
	DWORD streams = max_streams;
	DWORD i;

	for (i = 0; i < remote_count && streams; i++)
	{
		CRemoteTalker *talker = remote[i];
		if (talker->packet_size > 0)
		{
			ScheduleDecoding(talker);
			streams--;
		}
		else
		{
			memset(talker->samples, 0, 0x140);
			talker->talking = 0;
		}
	}
	for (; i < remote_count; i++)
	{
		CRemoteTalker *talker = remote[i];
		memset(talker->samples, 0, 0x140);
		talker->talking = 0;
	}
}

HRESULT CVoiceChatMode::ValidateSet()
{
	return this == data_48428c->GetProcessingMode(2) ? 0 : E_FAIL_;
}

CRemoteTalker *CVoiceChatMode::GetRemoteTalker(_XUID xuid)
{
	CRemoteTalker *result = 0;
	for (DWORD i = 0; i < remote_count; i++)
		if (remote[i]->xuid.id == xuid.id)
		{
			result = remote[i];
			break;
		}
	return result;
}

DWORD CVoiceChatMode::GetRemoteTalkerIndex(_XUID xuid)
{
	DWORD result = max_remote;
	for (DWORD i = 0; i < remote_count; i++)
		if (remote[i]->xuid.id == xuid.id)
		{
			result = i;
			break;
		}
	return result;
}

CRemoteTalker *CVoiceChatMode::GetFirstAvailableRemoteTalker()
{
	CRemoteTalker *result = 0;
	if (remote_count != max_remote)
		for (DWORD i = 0; i < max_remote; i++)
			if (remote_memory[i].index == -1)
			{
				result = &remote_memory[i];
				result->index = i;
				break;
			}
	return result;
}

HRESULT CVoiceChatMode::RegisterRemoteTalker(_XUID xuid)
{
	HRESULT result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	CRemoteTalker *talker = GetRemoteTalker(xuid);

	if (talker)
		result = E_FAIL_;
	else
	{
		talker = GetFirstAvailableRemoteTalker();
		if (talker == 0)
			result = E_FAIL_;
		else
		{
			talker->xuid = xuid;
			remote[remote_count] = talker;
			remote_count++;
		}
	}
	KfLowerIrql(irql);
	if (SUCCEEDED(result))
		talker->StartStream();
	return result;
}

HRESULT CVoiceChatMode::GetRemoteTalkers(DWORD *count, _XUID *xuids)
{
	*count = remote_count;
	for (DWORD i = 0; i < remote_count; i++)
		xuids[i] = remote[i]->xuid;
	return 0;
}

void CVoiceChatMode::RearrangePriorities(DWORD index)
{
	DWORD priority = remote[index]->GetFirstPriority();
	CRemoteTalker *talker;

	if (remote_count > 1)
	{
		if (index != remote_count - 1)
		{
			talker = remote[index];
			remote[index] = remote[remote_count - 1];
			remote[remote_count - 1] = talker;
		}
		for (DWORD i = remote_count - 1; i > 0; i--)
		{
			if (priority >= remote[i - 1]->GetFirstPriority())
				break;
			talker = remote[i - 1];
			remote[i - 1] = remote[i];
			remote[i] = talker;
		}
	}
}

HRESULT CVoiceChatMode::SetPlaybackPriority(_XUID xuid, DWORD port, DWORD priority)
{
	HRESULT result = E_FAIL_;
	DWORD index = GetRemoteTalkerIndex(xuid);

	if (index < max_remote)
	{
		result = remote[index]->SetPlaybackPriority(port, priority);
		if (SUCCEEDED(result))
			RearrangePriorities(index);
	}
	return result;
}

HRESULT CVoiceChatMode::SetMaxPlaybackStreamsCount(DWORD count)
{
	max_streams = count;
	return 0;
}

HRESULT CVoiceChatMode::DSoundInitialize()
{
	HRESULT result = 0;
	_DSMIXBINS mixbins = {0};
	s_mixbin_volume pairs[5];

	sound_create_device(0, &sound, 0);
	if (sound == 0)
		result = E_NOMEMORY_;
	else
	{
		mixbins.count = 5;
		mixbins.pairs = pairs;
		for (DWORD i = 0; i < 4; i++)
		{
			_DSEFFECTMAP *map = data_48428c->GetEffectMap(i);
			if (map == 0)
				return E_FAIL_;
			s_effect_state *state = map->state;
			pairs[i].mixbin = (state->output_offset - 0x1400) >> 5;
			pairs[i].volume = -10000;
			sound_device_set_mixbin_headroom(sound, pairs[i].mixbin, 0);
			state->field_1c = 3;
		}
		pairs[4].mixbin = 2;
		pairs[4].volume = -10000;
		for (DWORD i = 0; i < max_remote && SUCCEEDED(result); i++)
			result = remote_memory[i].InitializeVoiceChatMode(&mixbins);
	}
	return result;
}

void CVoiceChatMode::Shutdown()
{
	KeCancelTimer(&timer);
	CBaseMode::Shutdown();
	XHVSysFree(remote, 0x23);
	remote = 0;
	if (remote_memory)
	{
		for (DWORD i = 0; i < max_remote; i++)
			remote_memory[i].ShutdownVoiceChatMode();
		delete[] remote_memory;
		remote_memory = 0;
	}
	if (sound)
	{
		sound_device_release(sound);
		sound = 0;
	}
}

HRESULT CVoiceChatMode::ScanLocalTalkersForVoice()
{
	HRESULT result = 0;
	for (DWORD i = 0; i < talker_count; i++)
	{
		result = talkers[i]->VADPass();
		if (FAILED(result))
			break;
	}
	return result;
}

void CVoiceChatMode::DoubleBuffering()
{
	for (DWORD i = 0; i < remote_count; i++)
		memcpy(remote[i]->samples + 0x140, remote[i]->samples, 0x140);
}

HRESULT CVoiceChatMode::ScanRemoteTalkersForVoice()
{
	HRESULT result = E_FAIL_;
	if (remote_count > 0)
	{
		for (DWORD i = 0; i < remote_count; i++)
			if (remote[i]->queue->IsHWMReached())
			{
				for (DWORD j = 0; j < remote_count; j++)
					remote[j]->QueryQueueForOutput();
				result = 0;
				break;
			}
	}
	return result;
}

HRESULT CVoiceChatMode::SubmitIncomingVoicePacket(_XUID xuid, void *data, DWORD size)
{
	HRESULT result = E_FAIL_;
	CRemoteTalker *talker = GetRemoteTalker(xuid);
	if (talker)
		result = talker->SubmitIncomingVoicePacket(data, size);
	return result;
}
