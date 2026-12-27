// Voice engine: the second half of the voice chat mode (work queue run by a timer, remote talkers) and the voice mail mode.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

HRESULT CVoiceChatMode::SetSRCGain(DWORD port, float gain)
{
	LONG value = (LONG)(gain * 8388607.0f);
	s_sound *device = sound;
	DWORD first = data_48428c->params.first_effect;
	return sound_device_set_effect_data(device, first + port, 0x20, &value, sizeof(value), 0);
}

BOOL CVoiceChatMode::IsTalking(_XUID xuid)
{
	BOOL result = 0;
	CRemoteTalker *talker = GetRemoteTalker(xuid);
	if (talker)
		result = talker->talking;
	return result;
}

HRESULT CVoiceChatMode::SetMixBinMapping(_XUID xuid, DWORD port, const _DSMIXBINS *mixbins)
{
	HRESULT result = E_FAIL_;
	CRemoteTalker *talker = GetRemoteTalker(xuid);
	if (talker)
		result = talker->SetMixBinMapping(port, mixbins);
	return result;
}

HRESULT CVoiceChatMode::SetMixBinVolumes(_XUID xuid, const _DSMIXBINS *mixbins)
{
	HRESULT result = E_FAIL_;
	CRemoteTalker *talker = GetRemoteTalker(xuid);
	if (talker)
	{
		IMediaObject *output = talker->stream;
		result = sound_stream_set_mixbin_volumes(output, mixbins);
	}
	return result;
}

void CVoiceChatMode::DoDPCWork(BOOL all)
{
	if (work_count)
	{
		KIRQL irql = KeRaiseIrqlToDpcLevel();
		DWORD count = 0;

		if (all)
			count = work_count;
		else if (work_count >= 2)
		{
			count = 2;
			for (DWORD i = 1; i <= 2; i++)
				if (work[work_count - i].type == 1)
				{
					count = 1;
					break;
				}
		}
		count = count < work_count ? count : work_count;
		for (DWORD i = 0; i < count; i++)
		{
			work_count--;
			switch (work[work_count].type)
			{
			case 1:
				((CLocalTalker *)work[work_count].talker)->CompressVoiceChatPacketForNetwork();
				break;
			case 2:
				((CRemoteTalker *)work[work_count].talker)->DecompressVoiceChatPacketForPlayback();
				break;
			}
			memset(&work[work_count], 0, sizeof(work[0]));
		}
		if (work_count)
		{
			LARGE_INTEGER time;
			time.QuadPart = -10000;
			KeSetTimer(&timer, time, &dpc);
		}
		KfLowerIrql(irql);
	}
}

void CVoiceChatMode::UnscheduleEncoding(CLocalTalker *talker)
{
	if (work_count)
	{
		DWORD i;
		for (i = 0; i < work_count; i++)
			if (talker == work[i].talker)
				break;
		for (DWORD j = i; j < work_count - 1; j++)
			work[j] = work[j + 1];
		if (i < work_count)
		{
			work_count--;
			work[work_count].type = 0;
			work[work_count].talker = 0;
			work_time -= 2;
		}
	}
}

void CVoiceChatMode::UnscheduleDecoding(CRemoteTalker *talker)
{
	if (work_count)
	{
		DWORD i;
		for (i = 0; i < work_count; i++)
			if (talker == work[i].talker)
				break;
		for (DWORD j = i; j < work_count - 1; j++)
			work[j] = work[j + 1];
		if (i < work_count)
		{
			work_count--;
			work[work_count].type = 0;
			work[work_count].talker = 0;
			work_time--;
		}
	}
}

void CVoiceChatMode::function_333d31(CLocalTalker *talker)
{
	for (DWORD i = 0; i < remote_count; i++)
		remote[i]->Suspend(talker->port);
}

void CVoiceChatMode::function_333d58(CLocalTalker *talker)
{
	for (DWORD i = 0; i < remote_count; i++)
		remote[i]->Restart(talker->port);
}

HRESULT CVoiceChatMode::SetVoiceMask(CLocalTalker *talker, const _XHV_VOICE_MASK *mask)
{
	return talker->function_334e41(mask);
}

void CVoiceChatMode::AddLocalTalker(CLocalTalker *talker)
{
	CBaseMode::AddLocalTalker(talker);
	function_333d58(talker);
}

void CVoiceChatMode::RemoveLocalTalker(CLocalTalker *talker)
{
	UnscheduleEncoding(talker);
	function_333d31(talker);
	CBaseMode::RemoveLocalTalker(talker);
}

void CVoiceChatMode::ProcessFrame()
{
	DoDPCWork(1);
	work_time = 0;
	DoubleBuffering();
	if (SUCCEEDED(ScanLocalTalkersForVoice()))
		ScheduleCompressPacketsForNetwork();
	if (SUCCEEDED(ScanRemoteTalkersForVoice()))
		ScheduleDecompressPacketsForPlayback();
	work_time = work_time % 2 == 0 ? work_time / 2 : work_time / 2 + 1;
	LARGE_INTEGER time;
	time.QuadPart = -(LONGLONG)((19 - work_time) * 10000);
	KeSetTimer(&timer, time, &dpc);
}

void CVoiceChatMode::DoWork()
{
	DWORD i;

	DoDPCWork(1);
	for (i = 0; i < talker_count; i++)
		talkers[i]->SendOutputData(data_48428c->title);
	for (i = 0; i < talker_count; i++)
		SetSRCGain(talkers[i]->port, 0.125f - talkers[i]->voice_time * ((0.125f - 0.03125f) / 340.0f));
}

HRESULT CVoiceChatMode::UnregisterRemoteTalker(_XUID xuid)
{
	CRemoteTalker *talker = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DWORD index = GetRemoteTalkerIndex(xuid);

	if (index < max_remote)
	{
		talker = remote[index];
		UnscheduleDecoding(talker);
		sound_stream_flush_at(talker->stream, 0, 1);
		talker->Reset();
		for (; index < remote_count - 1; index++)
			remote[index] = remote[index + 1];
		remote[remote_count - 1] = 0;
		remote_count--;
	}
	KfLowerIrql(irql);
	if (talker)
	{
		_DSMIXBINS mixbins = {0};
		s_mixbin_volume pairs[4];
		mixbins.count = 4;
		mixbins.pairs = pairs;
		for (DWORD i = 0; i < 4; i++)
		{
			pairs[i].mixbin = (data_48428c->GetEffectMap(i)->state->output_offset - 0x1400) >> 5;
			pairs[i].volume = -10000;
		}
		sound_stream_set_mixbins(talker->stream, &mixbins);
		return 0;
	}
	return E_FAIL_;
}

void __stdcall CVoiceChatMode::VoiceChatDpc(_KDPC *, void *mode, void *, void *)
{
	((CVoiceChatMode *)mode)->DoDPCWork(0);
}

HRESULT CVoiceChatMode::AdditionalInitialize()
{
	HRESULT result;

	KeInitializeTimerEx(&timer, NotificationTimer);
	KeInitializeDpc(&dpc, VoiceChatDpc, this);
	result = CBaseMode::AdditionalInitialize();
	if (SUCCEEDED(result))
	{
		remote_memory = 0;
		remote_count = 0;
		work_count = 0;
		work_time = 0;
		max_remote = data_48428c->params.max_remote_talkers;
		max_streams = max_remote;
		if (max_streams > 16)
			max_streams = 16;
		if (max_remote == 0)
			result = E_FAIL_;
		else
		{
			remote_memory = new CRemoteTalker[max_remote];
			if (remote_memory == 0)
				result = E_NOMEMORY_;
			else
			{
				remote = (CRemoteTalker **)XHVSysAlloc(max_remote * sizeof(CRemoteTalker *), 0x23);
				if (remote == 0)
					result = E_NOMEMORY_;
				else
				{
					for (DWORD i = 0; i < max_remote; i++)
						remote[i] = 0;
					data_484390 = 1;
					result = DSoundInitialize();
					if (SUCCEEDED(result))
						memset(work, 0, sizeof(work));
				}
			}
		}
	}
	if (FAILED(result))
		Shutdown();
	return result;
}

BOOL CLocalTalker::VoiceMailModeProcessFrame()
{
	return proxy->function_3347ce() && mail_state == 1;
}

BOOL CLocalTalker::function_3340bf()
{
	BOOL result = 1;
	if (mail_time <= mail_max_time - 20)
		mail_time += 20;
	else
		result = 0;
	return result;
}

HRESULT CVoiceMailMode::InitializeMode(CLocalTalker *talker)
{
	return talker->function_335284();
}

void CVoiceMailMode::ShutdownMode(CLocalTalker *talker)
{
	talker->function_334b7e();
}

BOOL CVoiceMailMode::function_3340f3(DWORD type, void *value)
{
	DWORD i;
	for (i = 0; i < work_count; i++)
		if (work[i].type == type && work[i].value == value)
			break;
	return i != work_count;
}

HRESULT CVoiceMailMode::ValidateSet()
{
	return this == data_48428c->GetProcessingMode(4) ? 0 : E_FAIL_;
}

HRESULT CVoiceMailMode::function_334148()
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
				result = remote[i].function_336116(&mixbins);
			}
	}
	return result;
}

void CVoiceMailMode::Shutdown()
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
			remote[i].ShutdownVoiceMailMode();
		delete[] remote;
		remote = 0;
	}
}

void CVoiceMailMode::DoWork()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DWORD count = work_count;
	memcpy(done, work, sizeof(work));
	memset(work, 0, count * sizeof(work[0]));
	work_count = 0;
	KfLowerIrql(irql);

	for (DWORD i = 0; i < count; i++)
	{
		CLocalTalker *talker = (CLocalTalker *)done[i].value;
		DWORD port = (DWORD)done[i].value;
		switch (done[i].type)
		{
		case 1:
			talker->function_3353bb();
			break;
		case 4:
			data_48428c->title->MailStopped(talker->port);
			break;
		case 5:
			remote[port].function_335d22();
			data_48428c->title->MailStopped(port);
			break;
		case 6:
			talker->function_334f3a();
			break;
		}
	}
}

DWORD CVoiceMailMode::GetId()
{
	return 4;
}

BOOL CVoiceMailMode::UsesHeadphone()
{
	return 1;
}

void CVoiceMailMode::AddLocalTalker(CLocalTalker *talker)
{
	CBaseMode::AddLocalTalker(talker);
	talker->mail_state = 4;
}

HRESULT CVoiceMailMode::VoiceMailRecord(CLocalTalker *talker, DWORD duration, DWORD size, byte *buffer)
{
	DWORD state = talker->mail_state;
	HRESULT result = VoiceMailStop(talker, 0);
	if (state == 1)
		talker->function_334f3a();
	if (SUCCEEDED(result))
		result = talker->function_335017(duration, size, buffer);
	return result;
}

HRESULT CVoiceMailMode::VoiceMailPlay(CLocalTalker *talker, DWORD size, const byte *data, BOOL headphone)
{
	if (!headphone)
	{
		HRESULT result = VoiceMailStop(talker, 0);
		if (FAILED(result))
			return result;
	}
	remote[talker->port].function_335d22();
	return remote[talker->port].function_335c63(size, data, headphone);
}

void CVoiceMailMode::function_3343ae(DWORD port)
{
	if (work_count < 8)
	{
		if (!function_3340f3(5, (void *)port))
		{
			work[work_count].type = 5;
			work[work_count].value = (void *)port;
			work_count++;
		}
	}
}

void CVoiceMailMode::function_3343ec(CLocalTalker *talker)
{
	if (work_count < 8)
	{
		if (!function_3340f3(6, talker))
		{
			work[work_count].type = 6;
			work[work_count].value = talker;
			work_count++;
		}
	}
}

HRESULT CVoiceMailMode::AdditionalInitialize()
{
	HRESULT result = CBaseMode::AdditionalInitialize();
	if (SUCCEEDED(result))
	{
		data_484390 = 1;
		result = function_334148();
		memset(work, 0, sizeof(work));
		memset(done, 0, sizeof(done));
		work_count = 0;
	}
	if (FAILED(result))
		Shutdown();
	return result;
}

void CVoiceMailMode::function_334476(CLocalTalker *talker)
{
	if (talker->function_3340bf())
	{
		if (work_count < 8)
		{
			work[work_count].type = 1;
			work[work_count].value = talker;
			work_count++;
		}
	}
	else
	{
		talker->function_3350a8();
		function_3343ec(talker);
	}
}

void CVoiceMailMode::function_3344bc(CLocalTalker *talker)
{
	if (work_count < 8)
	{
		if (talker->mail_state == 1)
		{
			if (!function_3340f3(4, talker))
			{
				work[work_count].type = 4;
				work[work_count].value = talker;
				work_count++;
			}
			function_3343ec(talker);
		}
		else if (!function_3340f3(5, (void *)talker->port))
		{
			work[work_count].type = 5;
			work[work_count].value = (void *)talker->port;
			work_count++;
		}
	}
}

void CVoiceMailMode::RemoveLocalTalker(CLocalTalker *talker)
{
	DWORD state = talker->mail_state;
	talker->function_3350a8();
	talker->mail_state = 0;
	if (state == 1)
		function_3344bc(talker);
	CBaseMode::RemoveLocalTalker(talker);
}

HRESULT CVoiceMailMode::VoiceMailStop(CLocalTalker *talker, BOOL notify)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (notify)
		function_3344bc(talker);
	HRESULT result = talker->function_3350a8();
	if (SUCCEEDED(result))
		remote[talker->port].function_335cf1();
	KfLowerIrql(irql);
	return result;
}

void CVoiceMailMode::ProcessFrame()
{
	DWORD i;
	for (i = 0; i < talker_count; i++)
	{
		CLocalTalker *talker = talkers[i];
		if (talker->VoiceMailModeProcessFrame())
			function_334476(talker);
	}
	for (i = 0; i < 4; i++)
		if (remote[i].state == 3)
			function_3343ae(i);
}
