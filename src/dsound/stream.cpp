// The streams of the title. They play packets of samples, one after the other. Begin with c_stream::open and
// c_stream::add_packet. The caller of `open` checks for shutdown and takes the library's lock. The other methods do both
// themselves. Shutdown gives E_FAIL. At a raised interrupt level c_library_lock skips the lock.
// Most methods leave the work to c_voice or to the hardware side.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Takes a reference to the device; open does the rest.
// @retail 0x37c9e5
c_stream::c_stream(c_device *device) : c_voice(device)
{
}

// Gives back the hardware side and the settings.
// @retail 0x37ab02
c_stream::~c_stream()
{
	RELEASE(hardware);
	RELEASE(stream_settings);
}

// Makes the settings and the hardware side from a description. The caller handles locking. Fails if there is no memory, or if too
// few processor voices are free. What was made so far then stays until the stream is given back.
// @retail 0x37d097
HRESULT __stdcall c_stream::open(const s_stream_description *description)
{
	stream_settings = new c_stream_settings;
	HRESULT result = HRESULT_FROM_POINTER(stream_settings);
	if (SUCCEEDED(result))
		result = stream_settings->open(description);
	if (SUCCEEDED(result))
	{
		hardware = new c_hardware_stream(device->processor, stream_settings);
		result = HRESULT_FROM_POINTER(hardware);
	}
	if (SUCCEEDED(result))
		result = hardware->open();
	if (SUCCEEDED(result))
		attach(hardware, stream_settings);
	return result;
}

// Counts one more reference and returns how many there are, or E_FAIL after the shutdown.
// @retail 0x37ab40
dword __stdcall c_stream::add_reference()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::add_reference();
}

// Gives back one reference and returns those that are left; the last one frees the stream. Returns E_FAIL after the shutdown.
// @retail 0x37ab87
dword __stdcall c_stream::release()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::release();
}

// Gets how the stream wants its data: in blocks of how many bytes, and how many bytes it reads ahead. The two other fields say that
// it is a player and fills no packets itself.
// @retail 0x37abd5
HRESULT __stdcall c_stream::get_info(s_media_info *info)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	info->kind = k_media_player;
	info->lookahead = hardware->lookahead();
	info->input_size = stream_settings->format.block_size;
	info->output_size = 0;
	return 0;
}

// Reports whether the stream accepts packets, plays, pauses, lacks samples or has finished its release.
// @retail 0x37acd4
HRESULT __stdcall c_stream::get_status(dword *status)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->get_status(status);
}

// Hands a packet of samples to the stream, which plays it after those that it has. Fails if all places for packets are taken; the
// packet then stays as it was. Also fails if too few processor voices are free; then the status that the title sees with the
// packet is E_PENDING anyway. `out`, a packet to be filled, is not used: a stream only takes packets.
// @retail 0x37ad25
HRESULT __stdcall c_stream::add_packet(const s_media_packet *packet, const s_media_packet *out)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	dword status;
	HRESULT result = hardware->get_status(&status);
	if (SUCCEEDED(result) && !(status & k_stream_takes_packets))
		result = k_dserr_invalidcall;
	if (SUCCEEDED(result))
		result = hardware->add_packet(packet);
	return result;
}

// Lets the stream end when all packets that it has are played. If it has none it stops at once. A new packet usually takes this back
// (c_hardware_stream::end_after_packets).
// @retail 0x37ac3c
HRESULT __stdcall c_stream::end_after_packets()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->end_after_packets();
}

// Stops the stream at once and gives its packets back, those that were not played yet with the status E_ABORT. For a caller at a
// raised interrupt level an event defers packet returns to DirectSoundDoWork. With k_voice_takes_late cleanup can cancel this
// event and delay the returns until another playback. See c_hardware_stream::flush.
// @retail 0x37ac89
HRESULT __stdcall c_stream::flush()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	hardware->flush(0);
	return 0;
}

// Stops the stream and gives its packets back; `flags` holds k_flush_ bits, which say how. Without any it happens at once, whatever
// the time, as in `flush`. With any it begins at `time`, or at once if that is 0 or has passed, and the packets come back later, see
// c_hardware_stream::stop; a stream that does not play at that time keeps them. The time is a system time in units of 100 ns; a negative
// one counts from now.
// @retail 0x37aded
HRESULT __stdcall c_stream::flush_at(qword time, dword flags)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	HRESULT result;
	if (flags)
		result = hardware->stop_at(time, flags);
	else
	{
		hardware->flush(0);
		result = 0;
	}
	return result;
}

// Pauses the stream or lets it go on; `mode` is an e_pause. Fails for any other number, and if the group with which the
// stream is to start is too large; in the second case it pauses anyway.
// @retail 0x37ad9c
HRESULT __stdcall c_stream::pause(dword mode)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->pause(mode);
}

// Sets the pitch: 0 = 48,000 samples a second, and 4096 more or less for each octave above or below.
// @retail 0x37b31e
HRESULT __stdcall c_stream::set_pitch(long pitch)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_pitch(pitch);
}

// Sets the volume in hundredths of a decibel, 0 or below.
// @retail 0x37b370
HRESULT __stdcall c_stream::set_volume(long volume)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_volume(volume);
}

// Sets the stream's voice oscillator. Returns E_FAIL after shutdown.
// @retail 0x37b3c2
HRESULT __stdcall c_stream::set_oscillator(const s_oscillator *oscillator)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_oscillator(oscillator);
}

// Sets the stream's voice envelope. Returns E_FAIL after shutdown.
// @retail 0x37b414
HRESULT __stdcall c_stream::set_envelope(const s_envelope *envelope)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_envelope(envelope);
}

// Sets the filter; null = send the old one again.
// @retail 0x37b466
HRESULT __stdcall c_stream::set_filter(const s_filter *filter)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_filter(filter);
}

// Sets by how much the stream always stays below its volume, in hundredths of a decibel.
// @retail 0x37b4b8
HRESULT __stdcall c_stream::set_headroom(dword headroom)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_headroom(headroom);
}

// Sets the volumes in single mix bins, in hundredths of a decibel.
// @retail 0x37b50a
HRESULT __stdcall c_stream::set_mixbin_volumes(const s_mixbins *volumes)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_mixbin_volumes(volumes);
}

// Sets the mix bins that the channels go to, with their volumes; null = the usual ones for this kind of stream.
// @retail 0x37c576
HRESULT __stdcall c_stream::set_mixbins(const s_mixbins *mixbins)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_mixbins(mixbins);
}

// Lets the stream play into a buffer, null = no longer into any. If that is another one than before a stream that plays is
// stopped first.
// @retail 0x37c524
HRESULT __stdcall c_stream::set_output(s_buffer *output)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_output(output);
}

// Reads the volumes and the pitch that the processor uses at the moment for the first of the stream's processor voices. The volume of an
// eighth mix bin comes back wrong, see c_hardware_voice::get_levels. Fails if the stream has no processor voices.
// @retail 0x37b55c
HRESULT __stdcall c_stream::get_levels(s_voice_levels *levels)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::get_levels(levels);
}
