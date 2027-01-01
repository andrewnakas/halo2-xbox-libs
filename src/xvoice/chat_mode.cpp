// The chat mode of the voice engine: who is heard, and the queue of frames to encode and to decode. Begin with process_frame,
// which schedules work every 20 ms, and run_work, which takes the last entry first. Local talkers are encoded for the title
// to send over the network. Remote talkers are decoded for headphones or speakers.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

// what the timer reckons for a frame, in units of half a millisecond (work_time)
#define k_encode_time 2
#define k_decode_time 1

// Queues the current frame of a local talker for encoding.
// @retail 0x3334ed
void c_chat_mode::schedule_encoding(c_local_talker *talker)
{
	work[work_count].type = _work_encode;
	work[work_count].talker = talker;
	work_count++;
	work_time += k_encode_time;
}

// Queues a remote talker for decoding and adds one decode interval to the pending work time.
// @retail 0x333515
void c_chat_mode::schedule_decoding(c_remote_talker *talker)
{
	work[work_count].type = _work_decode;
	work[work_count].talker = talker;
	work_count++;
	work_time += k_decode_time;
}

// Makes what a local talker needs for the chat: the headphone's buffer, an encoder and the ring of packets for the title, see
// c_local_talker::prepare_chat. Returns E_FAIL if the title wants no packets, or E_OUTOFMEMORY.
// @retail 0x33353c
HRESULT c_chat_mode::prepare_talker(c_local_talker *talker)
{
	talker->max_packets = g_voice_engine->params.max_packets;
	return talker->prepare_chat();
}

// Deletes the encoder of a local talker and frees its ring of packets.
// @retail 0x333553
void c_chat_mode::release_talker(c_local_talker *talker)
{
	talker->shut_down_chat();
}

// Queues the local talkers who speak for encoding, but at most two in one frame. These two move to the end of the list, so
// that all have their turn.
// @retail 0x33355f
void c_chat_mode::schedule_local_talkers()
{
	DWORD budget = k_max_encoded_talkers;
	DWORD next = 0;

	for (DWORD i = 0; i < talker_count && budget; i++)
	{
		c_local_talker *talker = talkers[next];
		if (talker->input->is_voice_detected())
		{
			schedule_encoding(talker);
			for (DWORD j = next + 1; j < talker_count; j++)
				talkers[j - 1] = talkers[j];
			talkers[talker_count - 1] = talker;
			budget--;
		}
		else
			next++;
	}
}

// Queues the remote talkers that have a packet for decoding, but at most max_streams of them, from the front of the list. For
// all others the frame is silence.
// @retail 0x3335e0
void c_chat_mode::schedule_remote_talkers()
{
	DWORD streams = max_streams;
	DWORD i;

	for (i = 0; i < remote_count && streams; i++)
	{
		c_remote_talker *talker = remotes[i];
		if (talker->packet_size > 0)
		{
			schedule_decoding(talker);
			streams--;
		}
		else
		{
			talker->prepare_silence();
		}
	}
	for (; i < remote_count; i++)
	{
		c_remote_talker *talker = remotes[i];
		talker->prepare_silence();
	}
}

// Returns 0 if this is the engine's chat mode, else E_FAIL.
// @retail 0x33363e
HRESULT c_chat_mode::check_enabled()
{
	return this == g_voice_engine->GetProcessingMode(k_mode_chat) ? 0 : E_FAIL;
}

// Looks through the list of remote talkers for `xuid` and sets `result` to `found`, an expression with the place `i` of that talker.
#define FIND_REMOTE(found) \
	for (DWORD i = 0; i < remote_count; i++) \
		if (remotes[i]->xuid.id == xuid.id) \
		{ \
			result = found; \
			break; \
		}

// Finds the remote talker with this user id. Returns null if there is none.
// @retail 0x33365f
c_remote_talker *c_chat_mode::find_remote(_XUID xuid)
{
	c_remote_talker *result = 0;
	FIND_REMOTE(remotes[i])
	return result;
}

// Finds the place of a remote talker in the list. max_remotes if there is none with this user id.
// @retail 0x3336a2
DWORD c_chat_mode::find_remote_index(_XUID xuid)
{
	DWORD result = max_remotes;
	FIND_REMOTE(i)
	return result;
}

// Takes a remote talker that is not in use. Returns null if all are.
// @retail 0x3336d9
c_remote_talker *c_chat_mode::take_free_remote()
{
	c_remote_talker *result = 0;
	if (remote_count != max_remotes)
		for (DWORD i = 0; i < max_remotes; i++)
			if (remote_memory[i].index == k_not_used)
			{
				result = &remote_memory[i];
				result->index = i;
				break;
			}
	return result;
}

// Adds a remote talker and starts its stream. On reuse, unmute_port can restore the last talker's volumes before
// the title sets a priority or mix bins. Returns E_FAIL if the talker is there already or if no place is free.
// @retail 0x33370e
HRESULT c_chat_mode::register_remote(_XUID xuid)
{
	HRESULT result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	c_remote_talker *talker = find_remote(xuid);

	if (talker)
		result = E_FAIL;
	else
	{
		talker = take_free_remote();
		if (talker == 0)
			result = E_FAIL;
		else
		{
			talker->xuid = xuid;
			remotes[remote_count] = talker;
			remote_count++;
		}
	}
	KfLowerIrql(irql);
	if (SUCCEEDED(result))
		talker->start_stream();
	return result;
}

// Copies the user ids of all remote talkers; the caller's array must be large enough. Returns 0.
// @retail 0x33378b
HRESULT c_chat_mode::get_remotes(DWORD *count, _XUID *xuids)
{
	*count = remote_count;
	for (DWORD i = 0; i < remote_count; i++)
		xuids[i] = remotes[i]->xuid;
	return 0;
}

// Moves a remote talker whose priority has changed to its place in the list: first to the end, then forward past all with a
// higher number. As in the original the talker first changes places with the last one of the list, which can be too far in front
// then, and nobody moves that one back: if more talkers speak than max_streams allows, one of less importance can be heard in
// place of one of more. The game allows as many streams as it has remote talkers, so nothing of that is heard there.
// @retail 0x3337bc
void c_chat_mode::sort_remote(DWORD index)
{
	DWORD priority = remotes[index]->get_first_priority();
	c_remote_talker *talker;

	if (remote_count > 1)
	{
		if (index != remote_count - 1)
		{
			talker = remotes[index];
			remotes[index] = remotes[remote_count - 1];
			remotes[remote_count - 1] = talker;
		}
		for (DWORD i = remote_count - 1; i > 0; i--)
		{
			if (priority >= remotes[i - 1]->get_first_priority())
				break;
			talker = remotes[i - 1];
			remotes[i - 1] = remotes[i];
			remotes[i] = talker;
		}
	}
}

// Sets a remote talker's priority for a port and updates its place in the list on success. Returns E_FAIL if the talker
// is not registered. Otherwise it returns the result of c_remote_talker::set_playback_priority, which can also fail for a bad port or a sound
// library error.
// @retail 0x333833
HRESULT c_chat_mode::set_playback_priority(_XUID xuid, DWORD port, DWORD priority)
{
	HRESULT result = E_FAIL;
	DWORD index = find_remote_index(xuid);

	if (index < max_remotes)
	{
		result = remotes[index]->set_playback_priority(port, priority);
		if (SUCCEEDED(result))
			sort_remote(index);
	}
	return result;
}

// Sets how many remote talkers are decoded in each frame at most. Returns 0. As in the original the number is not checked, although
// the queue `work` has room for k_usual_streams (16) of them only, besides two local talkers; the game sets 15.
// @retail 0x333884
HRESULT c_chat_mode::set_max_streams(DWORD count)
{
	max_streams = count;
	return 0;
}

// Opens the streams of all remote talkers. Each has five outputs, the headphones of the four ports and the center speaker,
// and is silent on all of them at first. Returns E_OUTOFMEMORY, also without a sound device; E_FAIL if the title gave no map of
// its effects; or the error of a stream. The caller frees what was made.
// @retail 0x333890
HRESULT c_chat_mode::open_sound()
{
	HRESULT result = 0;
	_DSMIXBINS mixbins = {0};
	s_mixbin_volume entries[k_port_count + 1];

	DirectSoundCreate(0, &device, 0);
	if (device == 0)
		result = E_OUTOFMEMORY;
	else
	{
		mixbins.count = k_port_count + 1;
		mixbins.entries = entries;
		for (DWORD i = 0; i < k_port_count; i++)
		{
			_DSEFFECTMAP *map = g_voice_engine->GetEffectMap(i);
			if (map == 0)
				return E_FAIL;
			s_effect_state *state = map->state;
			entries[i].mixbin = MIXBIN_AT(state->mixbin_offset);
			entries[i].volume = k_volume_silent;
			IDirectSound_SetMixBinHeadroom(device, entries[i].mixbin, 0);
			state->field_1c = 3;
		}
		entries[k_speakers].mixbin = _mixbin_front_center;
		entries[k_speakers].volume = k_volume_silent;
		for (DWORD i = 0; i < max_remotes && SUCCEEDED(result); i++)
			result = remote_memory[i].prepare_chat(&mixbins);
	}
	return result;
}

// Stops the timer and frees the lists, the remote talkers with their streams, and the sound device.
// @retail 0x333965
void c_chat_mode::shut_down()
{
	KeCancelTimer(&timer);
	c_mode::shut_down();
	voice_engine_free(remotes, k_tag_remote_list);
	remotes = 0;
	if (remote_memory)
	{
		for (DWORD i = 0; i < max_remotes; i++)
			remote_memory[i].shut_down_chat();
		delete[] remote_memory;
		remote_memory = 0;
	}
	if (device)
	{
		IDirectSound_Release(device);
		device = 0;
	}
}

// Takes the next frame of all local talkers and finds out who speaks. The first error ends it and is returned.
// @retail 0x3339d2
HRESULT c_chat_mode::detect_voices()
{
	HRESULT result = 0;
	for (DWORD i = 0; i < talker_count; i++)
	{
		result = talkers[i]->detect_voice();
		if (FAILED(result))
			break;
	}
	return result;
}

// Moves the frame that was decoded last to the place from which the stream takes the next one.
// @retail 0x3339f7
void c_chat_mode::move_samples()
{
	for (DWORD i = 0; i < remote_count; i++)
		memcpy(remotes[i]->samples + k_stream_packet_size, remotes[i]->samples, k_stream_packet_size);
}

// Takes the packets that are due from the queues of all remote talkers, whether they have come or not. Returns E_FAIL if none is
// due yet, or if there are no remote talkers.
// @retail 0x333a1f
HRESULT c_chat_mode::fetch_packets()
{
	HRESULT result = E_FAIL;
	if (remote_count > 0)
	{
		for (DWORD i = 0; i < remote_count; i++)
			if (remotes[i]->queue->is_delay_over())
			{
				for (DWORD j = 0; j < remote_count; j++)
					remotes[j]->fetch_packet();
				result = 0;
				break;
			}
	}
	return result;
}

// Queues the complete 10-byte packets for a remote talker, ignoring trailing bytes and returning E_FAIL for an unknown ID.
// @retail 0x333a70
HRESULT c_chat_mode::submit_packets(_XUID xuid, void *data, DWORD size)
{
	HRESULT result = E_FAIL;
	c_remote_talker *talker = find_remote(xuid);
	if (talker)
		result = talker->submit_packets(data, size);
	return result;
}

// Tells the effect for a headphone how loud it should be; 1 is the original loudness. Returns the error of the sound library.
// @retail 0x333aa6
HRESULT c_chat_mode::set_headphone_gain(DWORD port, float gain)
{
	double exact = gain * k_effect_one;       // the original does not round the product to a float, which would make it 1 more at times
	LONG value = (LONG)exact;
	s_device *device = this->device;
	DWORD first = g_voice_engine->params.first_effect;
	return IDirectSound_SetEffectData(device, first + port, k_effect_gain, &value, sizeof(value), 0);
}

// Returns true after a packet goes to the decoder, even on an error. The flag stays
// set until prepare_silence or reset. Returns false for an unregistered talker.
// @retail 0x333ae3
BOOL c_chat_mode::is_talking(_XUID xuid)
{
	BOOL result = 0;
	c_remote_talker *talker = find_remote(xuid);
	if (talker)
		result = talker->talking;
	return result;
}

// Chooses the mix bins and volumes of a remote talker for one port or for the speakers, see
// c_remote_talker::set_mixbin_mapping. Returns E_FAIL if it is not registered, or for a wrong number of mix bins; or the error
// of the sound library.
// @retail 0x333b08
HRESULT c_chat_mode::set_mixbin_mapping(_XUID xuid, DWORD port, const _DSMIXBINS *mixbins)
{
	HRESULT result = E_FAIL;
	c_remote_talker *talker = find_remote(xuid);
	if (talker)
		result = talker->set_mixbin_mapping(port, mixbins);
	return result;
}

// Sets the volumes of a remote talker's outputs. Returns E_FAIL if it is not registered, or the error of the sound library. The
// next change of a priority or a mix bin sets the volumes of `mixbin_volumes` again.
// @retail 0x333b3e
HRESULT c_chat_mode::set_mixbin_volumes(_XUID xuid, const _DSMIXBINS *mixbins)
{
	HRESULT result = E_FAIL;
	c_remote_talker *talker = find_remote(xuid);
	if (talker)
	{
		c_media_object *output = talker->stream;
		result = IDirectSoundStream_SetMixBinVolumes(output, mixbins);
	}
	return result;
}

// Does queued work, the last entry first: all of it, or with `all` = 0 as much as fits into a millisecond, that is two entries,
// or one if one of the two is a frame to encode. If something is left, the timer comes again a millisecond later. As in the original a
// single entry is not done without `all`: if one player speaks alone, the timer comes each millisecond and does nothing, until
// process_frame, two milliseconds after the first time, or do_work takes the frame.
// @retail 0x333b72
void c_chat_mode::run_work(BOOL all)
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
				if (work[work_count - i].type == _work_encode)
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
			case _work_encode:
				((c_local_talker *)work[work_count].talker)->encode_packet();
				break;
			case _work_decode:
				((c_remote_talker *)work[work_count].talker)->decode_packet();
				break;
			}
			memset(&work[work_count], 0, sizeof(work[0]));
		}
		if (work_count)
		{
			LARGE_INTEGER time;
			time.QuadPart = -k_millisecond;
			KeSetTimer(&timer, time, &dpc);
		}
		KfLowerIrql(irql);
	}
}

// Takes a talker out of the queue of work. `time` is what schedule_encoding or schedule_decoding added to work_time for it, in half
// milliseconds. Taking that off changes nothing: process_frame has turned work_time into whole milliseconds and set the timer with it by
// then, and sets it to 0 before it counts again.
__forceinline void c_chat_mode::unschedule(void *talker, DWORD time)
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
			work_time -= time;
		}
	}
}

// Takes a local talker out of the queue of work; nothing happens if it is not there.
// @retail 0x333c3c
void c_chat_mode::unschedule_encoding(c_local_talker *talker)
{
	unschedule(talker, k_encode_time);
}

// Takes a remote talker out of the queue of work; nothing happens if it is not there.
// @retail 0x333cb7
void c_chat_mode::unschedule_decoding(c_remote_talker *talker)
{
	unschedule(talker, k_decode_time);
}

// Makes all remote talkers silent in the headphone of a local talker.
// @retail 0x333d31
void c_chat_mode::mute_port(c_local_talker *talker)
{
	for (DWORD i = 0; i < remote_count; i++)
		remotes[i]->mute_port(talker->port);
}

// Ends the silence of mute_port: all remote talkers have the volumes again that the title has set, in the headphone of a local talker and
// by that in all others, see c_remote_talker::unmute_port.
// @retail 0x333d58
void c_chat_mode::unmute_port(c_local_talker *talker)
{
	for (DWORD i = 0; i < remote_count; i++)
		remotes[i]->unmute_port(talker->port);
}

// Sets the local chat encoder's voice mask for the next frame, returning E_FAIL if the encoder is missing or rejects it.
// @retail 0x333d7f
HRESULT c_chat_mode::set_voice_mask(c_local_talker *talker, const _XHV_VOICE_MASK *mask)
{
	return talker->set_voice_mask(mask);
}

// Takes a local talker into the mode, who hears the others from now on, see unmute_port.
// @retail 0x333d8f
void c_chat_mode::add_talker(c_local_talker *talker)
{
	c_mode::add_talker(talker);
	unmute_port(talker);
}

// Takes a local talker out of the mode and mutes the others at that port. See c_remote_talker::mute_port for how long.
// @retail 0x333daa
void c_chat_mode::remove_talker(c_local_talker *talker)
{
	unschedule_encoding(talker);
	mute_port(talker);
	c_mode::remove_talker(talker);
}

// Finishes the work of the last frame and queues that of this one. The timer begins with it as late as possible, so that all
// should be done 19 ms from now; a unit of time is half a millisecond. An entry that run_work leaves is done by the next call or
// by do_work. If it is not time for a packet of any remote talker, the frames decoded last are played once more.
// @retail 0x333dcb
void c_chat_mode::process_frame()
{
	run_work(1);
	work_time = 0;
	move_samples();
	if (SUCCEEDED(detect_voices()))
		schedule_local_talkers();
	if (SUCCEEDED(fetch_packets()))
		schedule_remote_talkers();
	work_time = work_time % 2 == 0 ? work_time / 2 : work_time / 2 + 1;
	LARGE_INTEGER time;
	time.QuadPart = -(LONGLONG)((k_frame_time - 1 - work_time) * k_millisecond);
	KeSetTimer(&timer, time, &dpc);
}

// Finishes the queued work and gives the title the encoded packets. Sets how loud the headphones are: the longer a local
// talker has spoken, up to 340 ms, the softer the others are heard there, from 1/8 down to 1/32.
// @retail 0x333e43
void c_chat_mode::do_work()
{
	DWORD i;

	run_work(1);
	for (i = 0; i < talker_count; i++)
		talkers[i]->send_packets(g_voice_engine->title);
	for (i = 0; i < talker_count; i++)
		set_headphone_gain(talkers[i]->port, 0.125f - talkers[i]->voice_time * ((0.125f - 0.03125f) / (float)k_max_voice_time));
}

// Removes the remote talker and flushes its stream for reuse, returning E_FAIL for an unknown ID.
// @retail 0x333eae
HRESULT c_chat_mode::unregister_remote(_XUID xuid)
{
	c_remote_talker *talker = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DWORD index = find_remote_index(xuid);

	if (index < max_remotes)
	{
		talker = remotes[index];
		unschedule_decoding(talker);
		IDirectSoundStream_FlushEx(talker->stream, 0, k_flush_later);
		talker->reset();
		for (; index < remote_count - 1; index++)
			remotes[index] = remotes[index + 1];
		remotes[remote_count - 1] = 0;
		remote_count--;
	}
	KfLowerIrql(irql);
	if (talker)
	{
		_DSMIXBINS mixbins = {0};
		s_mixbin_volume entries[k_port_count];
		mixbins.count = k_port_count;
		mixbins.entries = entries;
		for (DWORD i = 0; i < k_port_count; i++)
		{
			entries[i].mixbin = MIXBIN_AT(g_voice_engine->GetEffectMap(i)->state->mixbin_offset);
			entries[i].volume = k_volume_silent;
		}
		IDirectSoundStream_SetMixBins(talker->stream, &mixbins);
		return 0;
	}
	return E_FAIL;
}

// Runs up to two queued chat jobs on a timer tick, leaving a lone job for a call that drains the queue.
// @retail 0x333f93
void __stdcall c_chat_mode::timer_expired(_KDPC *, void *mode, void *, void *)
{
	((c_chat_mode *)mode)->run_work(0);
}

// Opens the mode with its sound and all remote talkers, at most 16 of which are heard at first. Returns E_FAIL if the title
// wants no remote talkers, E_OUTOFMEMORY or the error of open_sound; everything is freed then. If it comes from open_sound,
// g_opens_headphones stays set.
// @retail 0x333fa1
HRESULT c_chat_mode::open()
{
	HRESULT result;

	KeInitializeTimerEx(&timer, NotificationTimer);
	KeInitializeDpc(&dpc, timer_expired, this);
	result = c_mode::open();
	if (SUCCEEDED(result))
	{
		remote_memory = 0;
		remote_count = 0;
		work_count = 0;
		work_time = 0;
		max_remotes = g_voice_engine->params.max_remote_talkers;
		max_streams = max_remotes;
		if (max_streams > k_usual_streams)
			max_streams = k_usual_streams;
		if (max_remotes == 0)
			result = E_FAIL;
		else
		{
			remote_memory = new c_remote_talker[max_remotes];
			if (remote_memory == 0)
				result = E_OUTOFMEMORY;
			else
			{
				remotes = (c_remote_talker **)voice_engine_allocate(max_remotes * sizeof(c_remote_talker *), k_tag_remote_list);
				if (remotes == 0)
					result = E_OUTOFMEMORY;
				else
				{
					for (DWORD i = 0; i < max_remotes; i++)
						remotes[i] = 0;
					g_opens_headphones = 1;
					result = open_sound();
					if (SUCCEEDED(result))
						memset(work, 0, sizeof(work));
				}
			}
		}
	}
	if (FAILED(result))
		shut_down();
	return result;
}
