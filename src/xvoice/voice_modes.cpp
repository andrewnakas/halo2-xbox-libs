// What all modes of the voice engine have in common, c_mode, and the two simple ones: the inactive mode, and loopback, in
// which players hear themselves. Begin with c_mode::open, add_talker and remove_talker, which keep the list of the local
// talkers in a mode, then the two functions process_frame. The first functions of c_mode are for modes that cannot do what is
// asked; the modes that can have their own.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

// Fails with E_FAIL: only the chat mode has remote talkers.
// @retail 0x3330fd
HRESULT c_mode::register_remote(_XUID)
{
	return E_FAIL;
}

// Does nothing when a local talker leaves the mode: only loopback and mail have something to forget then, in functions of their own.
// c_chat_mode::remove_talker silences the headphone itself.
// @retail 0x333105
void c_mode::reset_talker(c_local_talker *)
{
}

// Returns the number of the inactive mode, which has no function of its own for it.
// @retail 0x333108
DWORD c_mode::get_id()
{
	return k_mode_inactive;
}

// Returns false: only the chat mode plays remote talkers.
// @retail 0x33310b
BOOL c_mode::is_talking(_XUID)
{
	return 0;
}

// Fails with E_FAIL: only the chat mode takes packets.
// @retail 0x333110
HRESULT c_mode::submit_packets(_XUID, void *, DWORD)
{
	return E_FAIL;
}

// Fails with E_FAIL. No mode has a function of its own at this place of the table, and nothing calls it, so its purpose is
// not known.
// @retail 0x333118
HRESULT c_mode::unknown_40(DWORD)
{
	return E_FAIL;
}

// Fails with E_FAIL: only the chat mode has remote talkers with volumes.
// @retail 0x333120
HRESULT c_mode::set_mixbin_volumes(_XUID, const _DSMIXBINS *)
{
	return E_FAIL;
}

// Fails with E_FAIL: only the chat mode has remote talkers.
// @retail 0x333128
HRESULT c_mode::get_remotes(DWORD *, _XUID *)
{
	return E_FAIL;
}

// Returns true if the engine feeds the headphones in this mode: here if the title wanted that, see
// _XHV_RUNTIME_PARAMS::headphone.
// @retail 0x333130
BOOL c_mode::uses_headphone()
{
	return g_voice_engine->params.headphone;
}

// Returns the place of a local talker in the list of a mode, or talker_count if it is not there.
static __forceinline DWORD find_talker(const c_mode *mode, const c_local_talker *talker)
{
	DWORD i;
	for (i = 0; i < mode->talker_count; i++)
		if (talker == mode->talkers[i])
			break;
	return i;
}

// Puts a local talker who enters the mode into the list, and starts the headphone again.
// @retail 0x333139
void c_mode::add_talker(c_local_talker *talker)
{
	DWORD i = find_talker(this, talker);
	if (i == talker_count)
	{
		talkers[i] = talker;
		talker_count++;
	}
	talker->start_headphone();
}

// Takes a local talker who leaves the mode from the list. Nothing happens if it is not there.
// @retail 0x333171
void c_mode::remove_talker(c_local_talker *talker)
{
	if (talker_count > 0)
	{
		DWORD i = find_talker(this, talker);
		if (i < talker_count)
		{
			reset_talker(talkers[i]);
			talkers[i] = talkers[talker_count - 1];
			talkers[talker_count - 1] = 0;
			talker_count--;
		}
	}
}

// Makes the list of the local talkers that are in the mode, still empty. Returns E_OUTOFMEMORY without memory.
// @retail 0x3331cc
HRESULT c_mode::open()
{
	HRESULT result = 0;

	talker_count = 0;
	max_talkers = g_voice_engine->params.max_local_talkers;
	talkers = (c_local_talker **)voice_engine_allocate(max_talkers * sizeof(c_local_talker *), k_tag_local_list);
	if (talkers == 0)
		result = E_OUTOFMEMORY;
	else
		for (DWORD i = 0; i < max_talkers; i++)
			talkers[i] = 0;           // a second time: voice_engine_allocate has cleared the memory
	return result;
}

// Frees the list of local talkers.
// @retail 0x333211
void c_mode::shut_down()
{
	voice_engine_free(talkers, k_tag_local_list);
	talkers = 0;
}

// Makes what a local talker needs in any mode, see c_local_talker::prepare. Returns E_OUTOFMEMORY without memory.
// @retail 0x333224
HRESULT c_inactive_mode::prepare_talker(c_local_talker *talker)
{
	return talker->prepare();
}

// Counts the frame of each talker; what comes from the microphones is not used.
// @retail 0x333230
void c_inactive_mode::process_frame()
{
	for (DWORD i = 0; i < talker_count; i++)
		talkers[i]->skip_frame();
}

// Closes the headset of a local talker and frees its buffers, see c_local_talker::shut_down.
// @retail 0x33324f
void c_inactive_mode::release_talker(c_local_talker *talker)
{
	talker->shut_down();
}

// Returns 0 if this is the engine's inactive mode, else E_FAIL.
// @retail 0x33325b
HRESULT c_inactive_mode::check_enabled()
{
	return this == g_voice_engine->GetProcessingMode(k_mode_inactive) ? 0 : E_FAIL;
}

// Makes what a local talker needs for the loopback, the headphone's buffer and an encoder, see c_local_talker::prepare_loopback.
// Returns E_OUTOFMEMORY without memory.
// @retail 0x3332be
HRESULT c_loopback_mode::prepare_talker(c_local_talker *talker)
{
	return talker->prepare_loopback();
}

// Deletes the encoder of a local talker, see c_local_talker::shut_down_loopback; the headphone's buffer stays for the other modes.
// @retail 0x3332ca
void c_loopback_mode::release_talker(c_local_talker *talker)
{
	talker->shut_down_loopback();
}

// Sends each frame of a local talker through encoder, queue and decoder to the headphone of the same port.
// @retail 0x3332d6
void c_loopback_mode::process_frame()
{
	for (DWORD i = 0; i < talker_count; i++)
	{
		DWORD port = talkers[i]->port;
		talkers[i]->process_loopback_frame(&remotes[port]);
		remotes[port].process_loopback_frame();
	}
}

// Returns 0 if this is the engine's loopback mode, else E_FAIL.
// @retail 0x33330f
HRESULT c_loopback_mode::check_enabled()
{
	return this == g_voice_engine->GetProcessingMode(k_mode_loopback) ? 0 : E_FAIL;
}

// Makes for each port a remote talker that plays the voice of the local one. Returns E_OUTOFMEMORY, also without a sound
// device; E_FAIL if the title gave no map of its effects; or the error of a stream. The caller frees what was made.
// @retail 0x333330
HRESULT c_loopback_mode::open_sound()
{
	HRESULT result = 0;
	_DSMIXBINS mixbins = {0};
	s_mixbin_volume entries[k_port_count];

	sound_create_device(0, &device, 0);
	if (device == 0)
		result = E_OUTOFMEMORY;
	else
	{
		if (!get_headphone_mixbins(entries))
			return E_FAIL;
		mixbins.count = 1;
		remotes = new c_remote_talker[k_port_count];
		if (remotes == 0)
			result = E_OUTOFMEMORY;
		else
			for (DWORD i = 0; i < k_port_count && SUCCEEDED(result); i++)
			{
				mixbins.entries = &entries[i];
				result = remotes[i].prepare_loopback(&mixbins);
			}
	}
	return result;
}

// Frees the list, the sound device and the remote talkers.
// @retail 0x333456
void c_loopback_mode::shut_down()
{
	c_mode::shut_down();
	if (device)
	{
		sound_device_release(device);
		device = 0;
	}
	if (remotes)
	{
		for (DWORD i = 0; i < k_port_count; i++)
			remotes[i].shut_down_chat();
		delete[] remotes;
		remotes = 0;
	}
}

// Resets the port's remote talker. As in the original that does not end a mail: only the first two of the three frames that were decoded
// last become silent, and it plays on. c_loopback_mode has the same function; the linker kept one of the two.
// @retail 0x3334a2
void c_mail_mode::reset_talker(c_local_talker *talker)
{
	remotes[talker->port].reset();
}

// Opens the mode with its sound. An error of a step is returned after everything was freed; if it comes from the sound,
// g_opens_headphones stays set.
// @retail 0x3334bb
HRESULT c_loopback_mode::open()
{
	HRESULT result = c_mode::open();
	if (SUCCEEDED(result))
	{
		g_opens_headphones = 1;
		result = open_sound();
	}
	if (FAILED(result))
		shut_down();
	return result;
}
