// The streams of the title. They play packets of samples, one after the other. Begin with c_stream::open and
// c_stream::add_packet. Each method but `open`, whose caller has the lock, takes the library's lock and leaves the work to
// c_voice or to the hardware side. After the console has begun to shut down they fail.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Belongs to the device; open does the rest.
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

// Makes the settings and the hardware side from a description. The caller has the lock. Fails if there is no memory, or if too
// few processor voices are free.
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

// Counts one more reference and returns how many there are. Returns E_FAIL after the shutdown.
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

// Tells how the stream wants its data: in blocks of how many bytes, and how many bytes it reads ahead.
// @retail 0x37abd5
HRESULT __stdcall c_stream::get_info(s_stream_info *info)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	info->field_0 = 5;
	info->lookahead = hardware->lookahead();
	info->block_size = stream_settings->format.block_size;
	info->field_8 = 0;
	return 0;
}

// Tells what the stream does at the moment, as STREAM_ bits.
// @retail 0x37acd4
HRESULT __stdcall c_stream::get_status(dword *status)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->get_status(status);
}

// Hands a packet of samples to the stream, which plays it after those that it has. Fails if all places for packets are taken, or
// if too few processor voices are free. The second parameter is not used.
// @retail 0x37ad25
HRESULT __stdcall c_stream::add_packet(const void *packet, const void *)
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

// Lets the stream end when all packets that it has are played.
// @retail 0x37ac3c
HRESULT __stdcall c_stream::end_after_packets()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->end_after_packets();
}

// Stops the stream at once and gives all packets back with the status E_ABORT.
// @retail 0x37ac89
HRESULT __stdcall c_stream::flush()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	hardware->flush(0);
	return 0;
}

// Stops the stream and gives its packets back; `flags` holds FLUSH_ bits, which say how. Without any it happens at once, whatever
// the time; else at the time, or at once if that is 0 or has passed.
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

// Pauses the stream or lets it go on; `mode` is a PAUSE_ number.
// @retail 0x37ad9c
HRESULT __stdcall c_stream::pause(dword mode)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->pause(mode);
}

// Sets the pitch: 4096 for each octave above or below 48,000 samples a second.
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

// Sets one of the two oscillators.
// @retail 0x37b3c2
HRESULT __stdcall c_stream::set_oscillator(const s_oscillator *oscillator)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_oscillator(oscillator);
}

// Sets one of the two envelopes.
// @retail 0x37b414
HRESULT __stdcall c_stream::set_envelope(const s_envelope *envelope)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_envelope(envelope);
}

// Sets the filter.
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

// Sets the volumes in single mix bins.
// @retail 0x37b50a
HRESULT __stdcall c_stream::set_mixbin_volumes(const s_mixbins *volumes)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_mixbin_volumes(volumes);
}

// Sets the mix bins that the channels go to.
// @retail 0x37c576
HRESULT __stdcall c_stream::set_mixbins(const s_mixbins *mixbins)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_mixbins(mixbins);
}

// Lets the stream play into a buffer, null = not any more. A stream that plays is stopped first.
// @retail 0x37c524
HRESULT __stdcall c_stream::set_output(s_buffer *output)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_output(output);
}

// Reads the volumes and the pitch that the processor uses at the moment. Fails if the stream has no processor voices.
// @retail 0x37b55c
HRESULT __stdcall c_stream::get_levels(s_voice_levels *levels)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::get_levels(levels);
}
