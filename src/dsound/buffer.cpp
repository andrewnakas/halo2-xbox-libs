// The buffers of the title. Begin with c_buffer::open. Each method takes the library's lock, but for a caller at a raised
// interrupt level (see c_library_lock), and leaves the work to c_voice or to the hardware side; only `lock` finds the place for
// new samples by itself. After the console has begun to shut down all but the constructor and the destructor return E_FAIL.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Takes a reference to the device; open does the rest.
// @retail 0x37c1d7
c_buffer::c_buffer(c_device *device) : c_voice(device)
{
}

// Gives back the hardware side and the settings.
// @retail 0x37a762
c_buffer::~c_buffer()
{
	RELEASE(hardware);
	RELEASE(buffer_settings);
}

// Makes the settings and the hardware side from a description. Fails if there is no memory, or if too few processor voices or
// pages are free. What was made so far then stays until the buffer is given back.
// @retail 0x37cf56
HRESULT __stdcall c_buffer::open(const s_buffer_description *description)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	buffer_settings = new c_buffer_settings;
	HRESULT result = HRESULT_FROM_POINTER(buffer_settings);
	if (SUCCEEDED(result))
		result = buffer_settings->open(description);
	if (SUCCEEDED(result))
	{
		hardware = new c_hardware_buffer(device->processor, buffer_settings);
		result = HRESULT_FROM_POINTER(hardware);
	}
	if (SUCCEEDED(result))
		result = hardware->open();
	if (SUCCEEDED(result))
		attach(hardware, buffer_settings);
	return result;
}

// Counts one more reference and returns how many there are, or E_FAIL after the shutdown. The linker of the original has made one function of
// this and c_device::add_reference, because their code is the same.
dword __stdcall c_buffer::add_reference()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::add_reference();
}

// Gives back one reference and returns those that are left; the last one frees the buffer. Returns E_FAIL after the shutdown.
// @retail 0x37a795
dword __stdcall c_buffer::release()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::release();
}

// Stops the buffer and gives it other samples, `size` bytes; with a size of 0 it has none. If `data` is not null the samples are the
// title's, which must keep the memory as long as the buffer uses it; else the buffer allocates the memory itself. Does nothing if
// both are as before. Fails if there is no memory, or if too few processor voices or pages are free.
// @retail 0x37c937
HRESULT __stdcall c_buffer::set_data(void *data, dword size)
{
	HRESULT result = 0;
	long has_new_data = data || size;
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	if (data != buffer_settings->data || size != buffer_settings->size)
	{
		result = hardware->release_data(has_new_data);
		if (SUCCEEDED(result))
			result = buffer_settings->set_data(data, size);
		if (SUCCEEDED(result) && has_new_data)
			result = hardware->data_changed();
	}
	return result;
}

// Plays the buffer; `flags` holds k_play_ bits, which do not count for a buffer that reads a mix bin. A buffer that was stopped goes
// on where it was, unless k_play_from_start is set or it has to wait, as with k_play_with_group. Fails if too few processor voices
// or pages are free, or if the group with which it is to start is too large. The first two parameters are not used.
// @retail 0x37a7df
HRESULT __stdcall c_buffer::play(dword unused, dword unused_2, dword flags)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->play(flags);
}

// Stops the buffer at once. It keeps its position for the next start, unless it reads a mix bin.
// @retail 0x37a830
HRESULT __stdcall c_buffer::stop()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->stop(0);
}

// Stops at a time, in the way that the k_stop_ bits say; at once if the time is 0 or has passed. The time is a system time in units
// of 100 ns; a negative one counts from now. Can fail only if it is to stop at once and to leave its loop first; then it plays on.
// @retail 0x37a87f
HRESULT __stdcall c_buffer::stop_at(qword time, dword flags)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->stop_at(time, flags);
}

// Pauses the buffer or lets it go on; `mode` is an e_pause. Fails for _pause_before_start, which is for streams only, and if
// the group with which the buffer is to start is too large; in the second case it pauses anyway. For a buffer that does not
// play it does nothing and returns `mode` itself.
// @retail 0x37a8d8
HRESULT __stdcall c_buffer::pause(dword mode)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->pause(mode);
}

// Gets what the buffer does at the moment, as k_buffer_ bits.
// @retail 0x37a929
HRESULT __stdcall c_buffer::get_status(dword *status)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->get_status(status);
}

// Gets where the buffer plays, and from where on the title may write new samples; both in bytes. Either pointer may be null. If
// the buffer does not play both are the place where it will go on. With a loop that does not begin at 0 the second can be wrong: see
// c_hardware_buffer::get_position.
// @retail 0x37a97a
HRESULT __stdcall c_buffer::get_play_position(dword *play, dword *write)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->get_position(play, write);
}

// Lets the buffer go on at another place, given in bytes. A stopped buffer begins there when it is started again. One that loops leaves
// its loop first if the place is the end of the loop or lies after it; if that fails, so does this.
// @retail 0x37aab1
HRESULT __stdcall c_buffer::set_play_position(dword position)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return hardware->set_position(position);
}

// Gets where to write `size` bytes from `offset` on. After its end the buffer goes on at its beginning, so that may be two
// pieces. The second one is only given if neither `second` nor `second_size` is null; it is null and 0 if one piece is enough.
// DSBLOCK_FROMWRITECURSOR takes the second position of get_play_position, not `offset`, and DSBLOCK_ENTIREBUFFER takes the size of
// the buffer, not `size`. The memory is not locked: the buffer plays on.
// @retail 0x37a9cf
HRESULT __stdcall c_buffer::lock(dword offset, dword size, void **first, dword *first_size, void **second, dword *second_size, dword flags)
{
	HRESULT result = 0;
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	if (flags & DSBLOCK_FROMWRITECURSOR)
		result = get_play_position(0, &offset);
	if (SUCCEEDED(result))
	{
		dword total = (flags & DSBLOCK_ENTIREBUFFER) ? buffer_settings->size : size;
		*first = (byte *)buffer_settings->data + offset;
		*first_size = total < buffer_settings->size - offset ? total : buffer_settings->size - offset;
		if (second && second_size)
		{
			if (*first_size < total)
			{
				*second = buffer_settings->data;
				*second_size = total - *first_size;
			}
			else
			{
				*second = 0;
				*second_size = 0;
			}
		}
	}
	return result;
}

// Sets the volume in hundredths of a decibel, 0 or below.
// @retail 0x37b198
HRESULT __stdcall c_buffer::set_volume(long volume)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_volume(volume);
}

// Sets how many samples of each channel are played in a second; 0 = as many as the format says.
// @retail 0x37c225
HRESULT __stdcall c_buffer::set_rate(dword rate)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_rate(rate);
}

// Sets the filter; null = send the old one again.
// @retail 0x37b1e6
HRESULT __stdcall c_buffer::set_filter(const s_filter *filter)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_filter(filter);
}

// Sets by how much the buffer always stays below its volume, in hundredths of a decibel.
// @retail 0x37b234
HRESULT __stdcall c_buffer::set_headroom(dword headroom)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_headroom(headroom);
}

// Sets the volumes in single mix bins, in hundredths of a decibel.
// @retail 0x37b282
HRESULT __stdcall c_buffer::set_mixbin_volumes(const s_mixbins *volumes)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_mixbin_volumes(volumes);
}

// Sets the mix bins that the channels go to, with their volumes; null = the usual ones for this kind of buffer.
// @retail 0x37c273
HRESULT __stdcall c_buffer::set_mixbins(const s_mixbins *mixbins)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_mixbins(mixbins);
}

// Reads the volumes and the pitch that the processor uses at the moment for the first of the buffer's processor voices. The volume of an
// eighth mix bin comes back wrong, see c_hardware_voice::get_levels. Fails if the buffer has no processor voices.
// @retail 0x37b2d0
HRESULT __stdcall c_buffer::get_levels(s_voice_levels *levels)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::get_levels(levels);
}

// Sets where the buffer is, in units of the title's space. This function and those below need a buffer with k_voice_3d. With
// k_ds3d_deferred in `deferred` the change is only marked: it takes effect with c_device::commit_deferred_settings, with the next
// change by one of these functions without that flag, or when the buffer starts.
// @retail 0x37c3bf
HRESULT __stdcall c_buffer::set_3d_position(float x, float y, float z, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_3d_position(x, y, z, deferred);
}

// Sets the volume outside of the cone, in hundredths of a decibel.
// @retail 0x37c2c1
HRESULT __stdcall c_buffer::set_cone_outside_volume(long volume, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_cone_outside_volume(volume, deferred);
}

// Sets the maximum distance. From there on the buffer gets no quieter, or with k_voice_mute_far it is silent.
// @retail 0x37c313
HRESULT __stdcall c_buffer::set_max_distance(float distance, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_max_distance(distance, deferred);
}

// Sets the minimum distance. Up to there the buffer is at its full volume.
// @retail 0x37c369
HRESULT __stdcall c_buffer::set_min_distance(float distance, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_min_distance(distance, deferred);
}

// Sets how strong the Doppler effect is for this buffer, 1 = as in nature. The listener's factor is multiplied with it.
// @retail 0x37c426
HRESULT __stdcall c_buffer::set_doppler_factor(float factor, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_doppler_factor(factor, deferred);
}

// Sets how fast the buffer gets quieter with the distance. The listener's factor is multiplied with it.
// @retail 0x37c47c
HRESULT __stdcall c_buffer::set_rolloff_factor(float factor, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_rolloff_factor(factor, deferred);
}

// Sets how the buffer takes part in the listener's reverb.
// @retail 0x37c4d2
HRESULT __stdcall c_buffer::set_reverb(const s_voice_reverb_values *reverb, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_voice::set_reverb(reverb, deferred);
}
