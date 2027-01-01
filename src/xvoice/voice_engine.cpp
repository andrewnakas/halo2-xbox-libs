// The voice engine itself: the object with the talkers, the modes and the timer, and the entries for the title. Begin with
// XHVEngineCreate and InitEngine at the end; DoWork, which the title calls, and DoDPCWork, which the timer calls, do the
// work. The functions XHVEngine_.. are the public entries: each calls the method of the same purpose and returns what that
// returns; only XHVEngine_SetCallbackInterface does its work itself. voice_engine_timer_expired is no entry: the kernel calls it when the
// timer has expired.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

void __stdcall voice_engine_timer_expired(KDPC *, void *, void *, void *);

// Finds one of the title's effects in the map of its sound effects image. `index` counts from
// _XHV_RUNTIME_PARAMS::first_effect; the effect for the headphone of a port has the port's number. Returns null if the title
// gave no map.
// @retail 0x332706
_DSEFFECTMAP *CXHVEngine::GetEffectMap(DWORD index)
{
	_DSEFFECTMAP *map = (_DSEFFECTMAP *)params.effects;
	if (map)
		map = &params.effects->maps[params.first_effect + index];
	return map;
}

// Makes an engine without talkers, modes and title, with one reference.
// @retail 0x33271e
CXHVEngine::CXHVEngine() :
	title(0), talker_memory(0), talker_count(0), microphones(0), headphones(0), last_microphones(0), last_headphones(0),
	field_64(0), references(1)
{
	memset(&params, 0, sizeof(params));
	memset(modes, 0, sizeof(modes));
	memset(talkers, 0, sizeof(talkers));
}

// Makes a mode usable: opens it and prepares all local talkers for it. The mode is an object of this library and is not
// freed. Returns 0 also if it was enabled already. Returns E_FAIL if a local talker is registered already, else the error of
// a step; the mode is shut down again then.
// @retail 0x33275e
HRESULT CXHVEngine::EnableProcessingMode(void *mode_object)
{
	c_mode *mode = (c_mode *)mode_object;
	HRESULT result;

	if (modes[mode->get_id()])
		return 0;
	result = mode->open();
	if (SUCCEEDED(result))
	{
		if (talker_count)
			result = E_FAIL;
		else
		{
			for (DWORD i = 0; i < params.max_local_talkers; i++)
			{
				result = mode->prepare_talker(&talker_memory[i]);
				if (FAILED(result))
				{
					for (DWORD j = 0; j < i; j++)
						mode->release_talker(&talker_memory[j]);
					goto done;
				}
			}
			modes[mode->get_id()] = mode;
		}
	}
done:
	if (FAILED(result))
		mode->shut_down();
	return result;
}

// Gives a port one of the local talkers. Returns E_FAIL without a callback interface, if all talkers are in use or if the port
// has one.
// @retail 0x332801
HRESULT CXHVEngine::RegisterLocalTalker(DWORD port)
{
	HRESULT result = 0;
	DWORD i = 0;

	if (title == 0)
		result = E_FAIL;
	else if (talker_count == params.max_local_talkers)
		result = E_FAIL;
	else if (talkers[port])
		result = E_FAIL;
	else
	{
		for (; i < params.max_local_talkers; i++)
			if (talker_memory[i].port == k_not_used)
				break;
		talker_memory[i].port = port;
		talkers[port] = &talker_memory[i];
		talker_count++;
	}
	return result;
}

// Puts a local talker into a mode, or without a headset notes it for later, see c_local_talker::set_mode. Returns E_FAIL if
// nobody is registered at the port or if the mode is not enabled.
// @retail 0x33286e
HRESULT CXHVEngine::SetProcessingMode(DWORD port, void *mode)
{
	c_local_talker *talker = talkers[port];
	if (talker)
		return talker->set_mode(mode);
	return E_FAIL;
}

// Changes the voice of a local talker, in the chat mode if it is enabled, else in the loopback mode. Returns E_FAIL if there is
// no such talker or neither mode, or if the codec refuses the mask, see c_chat_encoder::set_voice_mask.
// @retail 0x332891
HRESULT CXHVEngine::SetVoiceMask(DWORD port, const _XHV_VOICE_MASK *mask)
{
	c_local_talker *talker = talkers[port];
	HRESULT result;
	if (talker && modes[k_mode_chat])
		result = modes[k_mode_chat]->set_voice_mask(talker, mask);
	else if (talker && modes[k_mode_loopback])
		result = modes[k_mode_loopback]->set_voice_mask(talker, mask);
	else
		result = E_FAIL;
	return result;
}

// Gets whether the port has a headset and whether somebody speaks into it. Returns E_FAIL if nobody is registered at the port.
// @retail 0x3328cb
HRESULT CXHVEngine::GetLocalTalkerStatus(DWORD port, _XHV_LOCAL_TALKER_STATUS *status)
{
	c_local_talker *talker = talkers[port];
	if (talker)
		return talker->get_status(status);
	return E_FAIL;
}

// Starts playback for a remote talker, returning E_FAIL if chat is off, the ID is taken or all slots are full.
// @retail 0x3328ee
HRESULT CXHVEngine::RegisterRemoteTalker(_XUID xuid)
{
	if (modes[k_mode_chat])
		return modes[k_mode_chat]->register_remote(xuid);
	return E_FAIL;
}

// Flushes a remote talker's stream and frees the slot, returning E_FAIL if chat is off or the ID is unknown.
// @retail 0x33291a
HRESULT CXHVEngine::UnregisterRemoteTalker(_XUID xuid)
{
	if (modes[k_mode_chat])
		return modes[k_mode_chat]->unregister_remote(xuid);
	return E_FAIL;
}

// Copies the user ids of all remote talkers to `xuids`, which must have room for them, and their number to *count, see c_chat_mode::get_remotes.
// @retail 0x332946
HRESULT CXHVEngine::GetRemoteTalkers(DWORD *count, _XUID *xuids)
{
	if (modes[k_mode_chat])
		return modes[k_mode_chat]->get_remotes(count, xuids);
	return E_FAIL;
}

// Queues whole 10-byte packets for a remote talker, returning E_FAIL without chat or a matching user ID.
// @retail 0x33296a
HRESULT CXHVEngine::SubmitIncomingVoicePacket(_XUID xuid, void *data, DWORD size)
{
	if (modes[k_mode_chat])
		return modes[k_mode_chat]->submit_packets(xuid, data, size);
	return E_FAIL;
}

// Returns the talking flag for a remote talker. Decoding sets it even on failure. It stays set until
// the engine prepares silence or resets the talker. Returns false for unknown talkers and without chat.
// @retail 0x33299e
BOOL CXHVEngine::IsTalking(_XUID xuid)
{
	BOOL result = 0;
	if (modes[k_mode_chat])
		result = modes[k_mode_chat]->is_talking(xuid);
	return result;
}

// Routes a remote talker's sound through c_chat_mode::set_mixbin_mapping. Returns E_FAIL without chat.
// @retail 0x3329c4
HRESULT CXHVEngine::SetMixBinMapping(_XUID xuid, DWORD port, const _DSMIXBINS *mixbins)
{
	if (modes[k_mode_chat])
		return modes[k_mode_chat]->set_mixbin_mapping(xuid, port, mixbins);
	return E_FAIL;
}

// Sets a remote talker's priority through c_chat_mode::set_playback_priority. Returns E_FAIL without chat.
// @retail 0x3329f8
HRESULT CXHVEngine::SetPlaybackPriority(_XUID xuid, DWORD port, DWORD priority)
{
	if (modes[k_mode_chat])
		return modes[k_mode_chat]->set_playback_priority(xuid, port, priority);
	return E_FAIL;
}

// Sets how many remote talkers are decoded in each frame at most, see c_chat_mode::set_max_streams, which does not check the
// number.
// @retail 0x332a2c
HRESULT CXHVEngine::SetMaxPlaybackStreamsCount(DWORD count)
{
	if (modes[k_mode_chat])
		return modes[k_mode_chat]->set_max_streams(count);
	return E_FAIL;
}

// Shuts down all modes, the one with the highest number first, after all local talkers have given back what they had for it.
// @retail 0x332a4c
void CXHVEngine::ShutdownProcessingModes()
{
	for (DWORD i = k_mode_count - 1; ; i--)
	{
		if (modes[i])
		{
			for (DWORD j = 0; j < params.max_local_talkers; j++)
				modes[i]->release_talker(&talker_memory[j]);
			modes[i]->shut_down();
		}
		if (i == 0)
			break;
	}
}

// Stops the timer, puts all local talkers into the inactive mode, shuts down the modes and frees the talkers and the codecs'
// stack. The engine itself stays.
// @retail 0x332af2
void CXHVEngine::ShutdownEngine()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	KeCancelTimer(&g_voice_timer);
	for (DWORD i = 0; i < k_port_count; i++)
	{
		if (talkers[i])
		{
			talkers[i]->switch_mode((c_mode *)g_inactive_mode);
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
	g_opens_headphones = 0;
	g_voice_engine = 0;
	codec_stack_free();
}

// Returns the mode with this number, null if it is not enabled.
// @retail 0x332b62
c_mode *CXHVEngine::GetProcessingMode(DWORD id)
{
	return modes[id];
}

// Sets the timer to `milliseconds` after the time for which it was set last, so that delays do not add up.
// @retail 0x332b6d
void CXHVEngine::ScheduleWork(DWORD milliseconds)
{
	next_time.QuadPart += milliseconds * k_millisecond;
	KeSetTimer(&g_voice_timer, next_time, &g_voice_timer_call);
}

// Compares the headsets that are connected with those of the last call, and tells the local talkers. A headset is gone when
// one of its two halves is gone, and there when both are there. Returns 0.
// @retail 0x332b97
HRESULT CXHVEngine::CheckDeviceChanges()
{
	last_microphones = microphones;
	last_headphones = headphones;
	microphones = input_get_devices(&XDEVICE_TYPE_VOICE_MICROPHONE_TABLE, 0, 0);
	headphones = input_get_devices(&XDEVICE_TYPE_VOICE_HEADPHONE_TABLE, 0, 0);
	DWORD microphones_gone = last_microphones & ~microphones;
	DWORD headphones_gone = last_headphones & ~headphones;
	for (DWORD i = 0; i < k_port_count; i++)
	{
		if ((microphones_gone & (1 << i)) || (headphones_gone & (1 << i)))
		{
			if (talkers[i] && !talkers[i]->removed)
				talkers[i]->note_removal();
		}
		if ((microphones & (1 << i)) && (headphones & (1 << i)))
		{
			if (talkers[i] && talkers[i]->removed)
				talkers[i]->note_insertion();
		}
	}
	return 0;
}

// Has all local talkers open or close their headsets after a change; the title is told. Returns E_FAIL without a callback
// interface; an error of a headset is not returned.
// @retail 0x332c3c
HRESULT CXHVEngine::NotifyDeviceChanges()
{
	if (title == 0)
		return E_FAIL;
	for (DWORD i = 0; i < k_port_count; i++)
		if (talkers[i])
			talkers[i]->apply_device_changes(title);
	return 0;
}

// Takes the local talker away from a port and closes the headset. There must be one.
// @retail 0x332c6c
void CXHVEngine::DisableLocalTalker(DWORD port)
{
	talkers[port]->switch_mode((c_mode *)g_inactive_mode);
	talkers[port]->handle_removal();
	talkers[port]->port = k_not_used;
	talkers[port] = 0;
	talker_count--;
}

// Gets where the effect for the headphone at a port writes its samples (SRC: sample rate conversion): the size of its ring in
// bytes, its address, and the place in it that is written next. A pointer may be null. Returns E_FAIL if the title gave no map
// of its effects.
// @retail 0x332c9c
HRESULT CXHVEngine::GetSRCInfo(DWORD port, DWORD *size, void **buffer, DWORD *position)
{
	_DSEFFECTMAP *map = GetEffectMap(port);
	if (map == 0)
		return E_FAIL;
	s_effect_state *state = map->state;
	if (size)
		*size = map->scratch_size;
	if (buffer)
		*buffer = map->scratch;
	if (position)
		*position = state->position;
	return 0;
}

// Begins to record a voice mail of `duration` ms into `buffer` of `size` bytes; see c_local_talker::start_mail for how the duration is
// rounded and what room the codec needs. Returns E_FAIL if nobody is registered at the port, if the mail mode is not enabled or if the
// talker is not in it.
// @retail 0x332ce1
HRESULT CXHVEngine::VoiceMailRecord(DWORD port, DWORD duration, DWORD size, byte *buffer)
{
	c_local_talker *talker = talkers[port];
	if (talker && modes[k_mode_mail] && talkers)          // as in the original: `talkers` is an array, so its test does nothing, here and in the next two
		return modes[k_mode_mail]->record_mail(talker, duration, size, buffer);
	return E_FAIL;
}

// Begins to play a voice mail in the headphone or, with `speakers`, in the center speaker, see c_mail_mode::play_mail. `data`
// must stay until the end. Returns E_FAIL if nobody is registered at the port, if the mail mode is not enabled, or if it is not
// a mail or another one is still open; E_OUTOFMEMORY, or the error of the sound library.
// @retail 0x332d1e
HRESULT CXHVEngine::VoiceMailPlay(DWORD port, DWORD size, const byte *data, BOOL speakers)
{
	c_local_talker *talker = talkers[port];
	if (talker && modes[k_mode_mail] && talkers)
		return modes[k_mode_mail]->play_mail(talker, size, data, speakers);
	return E_FAIL;
}

// Ends recording or playing. The title is told in the next call of DoWork, also if nothing was going on, but not if the work
// queue is full; with one free place the title is told, but a recording is not finished. Returns E_FAIL if nobody is registered at the port or the
// mail mode is not enabled.
// @retail 0x332d5b
HRESULT CXHVEngine::VoiceMailStop(DWORD port)
{
	c_local_talker *talker = talkers[port];
	if (talker && modes[k_mode_mail] && talkers)
		return modes[k_mode_mail]->stop_mail(talker, 1);
	return E_FAIL;
}

// Opens a mode and prepares the local talkers. An enabled mode returns 0. Enable new modes before registering talkers.
// @retail 0x332d8f
extern "C" HRESULT __stdcall XHVEngine_EnableProcessingMode(CXHVEngine *engine, void *mode)
{
	return engine->EnableProcessingMode(mode);
}

// Sets the object of the title that is told about packets, headsets and mails (public entry). Returns 0.
// @retail 0x332d94
extern "C" HRESULT __stdcall XHVEngine_SetCallbackInterface(CXHVEngine *engine, ITitleXHV *title)
{
	engine->title = title;
	return 0;
}

// Assigns a local talker to a port. Returns E_FAIL for a busy port, no free talker or no callback interface.
// @retail 0x332da3
extern "C" HRESULT __stdcall XHVEngine_RegisterLocalTalker(CXHVEngine *engine, DWORD port)
{
	return engine->RegisterLocalTalker(port);
}

// Selects a local talker's mode. Returns E_FAIL for an unregistered port or a disabled mode.
// @retail 0x332da8
extern "C" HRESULT __stdcall XHVEngine_SetProcessingMode(CXHVEngine *engine, DWORD port, void *mode)
{
	return engine->SetProcessingMode(port, mode);
}

// Applies a voice mask in chat or, if chat is disabled, in loopback. Returns E_FAIL without a talker or either mode.
// @retail 0x332dad
extern "C" HRESULT __stdcall XHVEngine_SetVoiceMask(CXHVEngine *engine, DWORD port, const _XHV_VOICE_MASK *mask)
{
	return engine->SetVoiceMask(port, mask);
}

// Gets whether a port has a headset and whether somebody speaks into it (public entry). Returns E_FAIL if nobody is registered at the port.
// @retail 0x332db2
extern "C" HRESULT __stdcall XHVEngine_GetLocalTalkerStatus(CXHVEngine *engine, DWORD port, _XHV_LOCAL_TALKER_STATUS *status)
{
	return engine->GetLocalTalkerStatus(port, status);
}

// Adds a remote talker (public entry). Returns E_FAIL without the chat mode, or the error of c_chat_mode::register_remote.
// @retail 0x332db7
extern "C" HRESULT __stdcall XHVEngine_RegisterRemoteTalker(CXHVEngine *engine, _XUID xuid)
{
	return engine->RegisterRemoteTalker(xuid);
}

// Removes a remote talker (public entry). Returns E_FAIL without the chat mode, or the error of c_chat_mode::unregister_remote.
// @retail 0x332dd3
extern "C" HRESULT __stdcall XHVEngine_UnregisterRemoteTalker(CXHVEngine *engine, _XUID xuid)
{
	return engine->UnregisterRemoteTalker(xuid);
}

// Copies the user ids of all remote talkers to `xuids` and their number to *count (public entry). Returns E_FAIL without the chat mode.
// @retail 0x332def
extern "C" HRESULT __stdcall XHVEngine_GetRemoteTalkers(CXHVEngine *engine, DWORD *count, _XUID *xuids)
{
	return engine->GetRemoteTalkers(count, xuids);
}

// Takes chat packets that came from the network (public entry). Returns E_FAIL without the chat mode; c_chat_mode::submit_packets has the
// rest.
// @retail 0x332df4
extern "C" HRESULT __stdcall XHVEngine_SubmitIncomingVoicePacket(CXHVEngine *engine, _XUID xuid, void *data, DWORD size)
{
	return engine->SubmitIncomingVoicePacket(xuid, data, size);
}

// Reports the remote talker's talking flag, even if decoding failed. Returns false for an unknown ID.
// @retail 0x332e18
extern "C" BOOL __stdcall XHVEngine_IsTalking(CXHVEngine *engine, _XUID xuid)
{
	return engine->IsTalking(xuid);
}

// Routes a remote talker to a headset or the speakers. Missing chat, an unknown talker or a wrong mix bin count gives E_FAIL.
// @retail 0x332e34
extern "C" HRESULT __stdcall XHVEngine_SetMixBinMapping(CXHVEngine *engine, _XUID xuid, DWORD port, const _DSMIXBINS *mixbins)
{
	return engine->SetMixBinMapping(xuid, port, mixbins);
}

// Sets a remote talker's priority for a port. Missing chat, an unknown talker or a port outside the mix bin count gives E_FAIL.
// @retail 0x332e58
extern "C" HRESULT __stdcall XHVEngine_SetPlaybackPriority(CXHVEngine *engine, _XUID xuid, DWORD port, DWORD priority)
{
	return engine->SetPlaybackPriority(xuid, port, priority);
}

// Sets how many remote talkers are decoded in each frame at most (public entry). Returns E_FAIL without the chat mode.
// @retail 0x332e7c
extern "C" HRESULT __stdcall XHVEngine_SetMaxPlaybackStreamsCount(CXHVEngine *engine, DWORD count)
{
	return engine->SetMaxPlaybackStreamsCount(count);
}

// Starts recording voice mail in `size` bytes. See start_mail for the duration limit. Returns E_FAIL without a registered talker in mail mode.
// @retail 0x332e81
extern "C" HRESULT __stdcall XHVEngine_VoiceMailRecord(CXHVEngine *engine, DWORD port, DWORD duration, DWORD size, byte *buffer)
{
	return engine->VoiceMailRecord(port, duration, size, buffer);
}

// Plays `size` bytes of voice mail through the headset or center speaker. Keep `data`
// until playback ends. Returns E_FAIL without a registered talker or mail mode.
// @retail 0x332e8a
extern "C" HRESULT __stdcall XHVEngine_VoiceMailPlay(CXHVEngine *engine, DWORD port, DWORD size, const byte *data, BOOL speakers)
{
	return engine->VoiceMailPlay(port, size, data, speakers);
}

// Stops recording or playing voice mail. Returns E_FAIL without a registered talker or mail mode. See VoiceMailStop for notification.
// @retail 0x332e93
extern "C" HRESULT __stdcall XHVEngine_VoiceMailStop(CXHVEngine *engine, DWORD port)
{
	return engine->VoiceMailStop(port);
}

// Does the part of the work that the title must call for, often: opens and closes headsets that came or went, then does what
// each mode has for the title. Returns 0.
// @retail 0x332e98
HRESULT CXHVEngine::DoWork()
{
	NotifyDeviceChanges();
	for (DWORD i = 0; i < k_mode_count; i++)
		if (modes[i])
			modes[i]->do_work();
	return 0;
}

// Takes the local talker away from a port, see DisableLocalTalker. Returns E_FAIL if there is none.
// @retail 0x332ec4
HRESULT CXHVEngine::UnregisterLocalTalker(DWORD port)
{
	HRESULT result = 0;
	if (talkers[port])
		DisableLocalTalker(port);
	else
		result = E_FAIL;
	return result;
}

// Does the part of the work that the timer calls for every 20 ms: looks for headsets that came or went, then has each mode
// process a frame. Returns 0.
// @retail 0x332ee8
HRESULT CXHVEngine::DoDPCWork()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	CheckDeviceChanges();
	for (DWORD i = 0; i < k_mode_count; i++)
		if (modes[i])
			modes[i]->process_frame();
	KfLowerIrql(irql);
	return 0;
}

// Applies headset changes and runs each enabled mode's pending work on the game's thread, always returning 0.
// @retail 0x332f22
extern "C" HRESULT __stdcall XHVEngine_DoWork(CXHVEngine *engine)
{
	return engine->DoWork();
}

// Takes the local talker away from a port (public entry). Returns E_FAIL if there is none.
// @retail 0x332f27
extern "C" HRESULT __stdcall XHVEngine_UnregisterLocalTalker(CXHVEngine *engine, DWORD port)
{
	return engine->UnregisterLocalTalker(port);
}

// Sets the timer for the next frame and does the work of this one (deferred procedure of the timer).
// @retail 0x332f4c
void __stdcall voice_engine_timer_expired(KDPC *, void *, void *, void *)
{
	g_voice_engine->ScheduleWork(k_frame_time);
	g_voice_engine->DoDPCWork();
}

// Takes over the title's parameters, makes the codecs' stack and the local talkers, enables the inactive mode and starts the
// timer. Fails with E_OUTOFMEMORY or the error of the mode; the caller then deletes the engine.
// @retail 0x332f67
HRESULT CXHVEngine::InitEngine(_XHV_RUNTIME_PARAMS *in)
{
	HRESULT result;

	params = *in;
	if (params.headphone)
		g_opens_headphones = 1;
	g_headset_format.extra_size = 0;
	g_headset_format.channels = 1;
	g_headset_format.rate = k_headset_rate;
	g_headset_format.bits = k_sample_bytes * 8;
	g_headset_format.block_size = k_sample_bytes;
	g_headset_format.bytes_per_second = k_headset_rate * k_sample_bytes;
	g_headset_format.tag = WAVE_FORMAT_PCM;
	result = codec_stack_create();
	if (SUCCEEDED(result))
	{
		talker_memory = new c_local_talker[in->max_local_talkers];
		if (talker_memory == 0)
			result = E_OUTOFMEMORY;
		else
		{
			result = EnableProcessingMode(g_inactive_mode);
			if (SUCCEEDED(result))
			{
				KeInitializeTimerEx(&g_voice_timer, NotificationTimer);
				KeInitializeDpc(&g_voice_timer_call, voice_engine_timer_expired, this);
				KeQuerySystemTime(&next_time);
				ScheduleWork(0);
			}
		}
	}
	return result;
}

// Replaces the global engine pointer even if an engine exists, leaving it and *out null if creation fails.
// @retail 0x333055
extern "C" HRESULT __stdcall XHVEngineCreate(_XHV_RUNTIME_PARAMS *params, CXHVEngine **out)
{
	HRESULT result;

	*out = 0;
	g_voice_engine = new CXHVEngine;
	if (g_voice_engine == 0)
		result = E_OUTOFMEMORY;
	else
	{
		result = g_voice_engine->InitEngine(params);
		if (SUCCEEDED(result))
			*out = g_voice_engine;
		else
		{
			delete g_voice_engine;
			g_voice_engine = 0;
		}
	}
	return result;
}

// Gives back a reference; the last one deletes the engine. Returns the references that are left.
// @retail 0x3330c5
ULONG CXHVEngine::Release()
{
	ULONG count = decrement(&references);
	if (count == 0)
		delete this;
	return count;
}

// Gives back a reference to the engine; the last one deletes it (public entry). Returns how many are left.
// @retail 0x3330f8
extern "C" ULONG __stdcall XHVEngine_Release(CXHVEngine *engine)
{
	return engine->Release();
}
