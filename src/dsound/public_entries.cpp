// What the title calls: for the library itself, then for the device (sound_device_), the buffers (sound_buffer_) and the streams
// (sound_stream_). Most functions only find the object behind the title's pointer and call its method; what that does and returns
// in detail stands there, in device.cpp, buffer.cpp and stream.cpp. Begin with sound_create_device, sound_create_buffer and
// sound_create_stream, which stand in device.cpp because they make the device.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	void *__stdcall XGetSectionHandleA(const char *name);
	dword __stdcall XGetSectionSize(void *section);
	void *__stdcall XLoadSectionByHandle(void *section);
	long __stdcall XFreeSectionByHandle(void *section);
	dword __stdcall GetLastError();
	void *__stdcall CreateFileA(const char *name, dword access, dword share, void *security, dword creation, dword flags, void *source);
	dword __stdcall GetFileSize(void *file, dword *high);
	long __stdcall ReadFile(void *file, void *buffer, dword size, dword *read, void *overlapped);
	long __stdcall CloseHandle(void *handle);
}

#define k_invalid_handle ((void *)-1)
#define OPEN_EXISTING  3

// Public entry: chooses the 3-D functions that know no height and need no center speaker.
// @retail 0x379f5b
void sound_use_flat_3d()
{
	c_library_lock lock;
	flat_3d_install();
}

// Public entry: handles what the library may not do in an interrupt. The title has to call it regularly. Does nothing without a
// device.
// @retail 0x37b844
void sound_run_events()
{
	c_library_lock lock;
	if (g_sound_device)
		g_sound_device->run_events();
}

// Public entry: reads an effects image from a section of the executable or from a file, as `flags` says, and loads it. The memory
// into which it was read is freed again. Fails if there is no device, if the image cannot be read, or as c_effects::load_image
// does.
// @retail 0x37b86d
HRESULT __stdcall sound_load_effects_image(const char *name, const s_effect_map *map, dword flags, void **description)
{
	void *handle = 0;
	void *image = 0;
	HRESULT result = 0;
	dword size;
	c_library_lock lock;
	if (!g_sound_device)
		result = k_dserr_invalidcall;
	if (SUCCEEDED(result))
	{
		if (flags & k_image_in_section)
		{
			handle = XGetSectionHandleA(name);
			if (handle == k_invalid_handle)
				result = HRESULT_FROM_WIN32(GetLastError());
			if (SUCCEEDED(result))
			{
				size = XGetSectionSize(handle);
				if (!size)
					result = HRESULT_FROM_WIN32(GetLastError());
			}
			if (SUCCEEDED(result))
			{
				image = XLoadSectionByHandle(handle);
				if (!image)
					result = HRESULT_FROM_WIN32(GetLastError());
			}
		}
		else
		{
			handle = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
			if (handle == k_invalid_handle)
				result = HRESULT_FROM_WIN32(GetLastError());
			if (SUCCEEDED(result))
			{
				size = GetFileSize(handle, 0);
				if (!size)
					result = HRESULT_FROM_WIN32(GetLastError());
			}
			if (SUCCEEDED(result))
			{
				image = sound_allocate(data_tag, size, 0);
				result = HRESULT_FROM_POINTER(image);
			}
			if (SUCCEEDED(result))
			{
				if (!ReadFile(handle, image, size, &size, 0))
					result = HRESULT_FROM_WIN32(GetLastError());
			}
		}
	}
	if (SUCCEEDED(result))
		result = g_sound_device->load_effects_image(image, size, map, description);
	if (flags & k_image_in_section)
	{
		if (handle && handle != k_invalid_handle)
			XFreeSectionByHandle(handle);
	}
	else
	{
		if (image)
			sound_free(image);
		if (handle && handle != k_invalid_handle)
			CloseHandle(handle);
	}
	return result;
}

// Public entry: gives the device back. Returns the references that are left.
// @retail 0x379f2a
dword __stdcall sound_device_release(s_device *device)
{
	return static_cast<c_device *>(device)->release();
}

// Public entry: tells what is free and how much memory the library has taken.
// @retail 0x37b5ae
HRESULT __stdcall sound_device_get_caps(s_device *device, s_device_caps *caps)
{
	return static_cast<c_device *>(device)->get_caps(caps);
}

// Public entry: tells which speakers the console plays for, as SPEAKERS_ bits.
// @retail 0x37b5ca
HRESULT __stdcall sound_device_get_speaker_configuration(s_device *device, dword *configuration)
{
	return static_cast<c_device *>(device)->get_speaker_configuration(configuration);
}

// Public entry: reads `size` bytes of the state of an effect.
// @retail 0x37b5e6
HRESULT __stdcall sound_device_get_effect_data(s_device *device, dword effect, dword offset, void *data, dword size)
{
	return static_cast<c_device *>(device)->get_effect_data(effect, offset, data, size);
}

// Public entry: changes `size` bytes of the state of an effect; with k_effect_deferred the change waits for a commit.
// @retail 0x37b60d
HRESULT __stdcall sound_device_set_effect_data(s_device *device, dword effect, dword offset, const void *data, dword size, dword flags)
{
	return static_cast<c_device *>(device)->set_effect_data(effect, offset, data, size, flags);
}

// Public entry: sets the headroom of a mix bin. The headroom goes from 0 to 7.
// @retail 0x37b637
HRESULT __stdcall sound_device_set_mixbin_headroom(s_device *device, dword mixbin, dword headroom)
{
	return static_cast<c_device *>(device)->set_mixbin_headroom(mixbin, headroom);
}

// Public entry: starts all voices that wait for each other (_pause_for_group).
// @retail 0x37b657
HRESULT __stdcall sound_device_start_group(s_device *device)
{
	return static_cast<c_device *>(device)->start_group();
}

// Public entry: makes a buffer, a voice that plays samples from one piece of memory.
// @retail 0x37d4be
HRESULT __stdcall sound_device_create_buffer(s_device *device, const s_buffer_description *description, s_buffer **out, void *outer)
{
	return static_cast<c_device *>(device)->create_buffer(description, out, outer);
}

// Public entry: makes a stream, a voice that plays packets one after the other.
// @retail 0x37d4e2
HRESULT __stdcall sound_device_create_stream(s_device *device, const s_stream_description *description, c_stream_interface **out, void *outer)
{
	return static_cast<c_device *>(device)->create_stream(description, out, outer);
}

// Public entry: lets all 3-D and reverb values take effect that were set with k_ds3d_deferred.
// @retail 0x37d141
HRESULT __stdcall sound_device_commit_deferred_settings(s_device *device)
{
	return static_cast<c_device *>(device)->commit_deferred_settings();
}

// Public entry: sets how many meters a unit of the title's space has.
// @retail 0x37d506
HRESULT __stdcall sound_device_set_distance_factor(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->set_distance_factor(factor, deferred);
}

// Public entry: sets how strong the Doppler effect is.
// @retail 0x37d52a
HRESULT __stdcall sound_device_set_doppler_factor(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->set_doppler_factor(factor, deferred);
}

// Public entry: sets how fast voices get quieter with the distance.
// @retail 0x37d5cd
HRESULT __stdcall sound_device_set_rolloff_factor(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->set_rolloff_factor(factor, deferred);
}

// Public entry: sets the direction in which the listener looks, and the one to the top of the head.
// @retail 0x37d54e
HRESULT __stdcall sound_device_set_orientation(s_device *device, float front_x, float front_y, float front_z, float top_x, float top_y, float top_z, dword deferred)
{
	return static_cast<c_device *>(device)->set_orientation(front_x, front_y, front_z, top_x, top_y, top_z, deferred);
}

// Public entry: sets where the listener is.
// @retail 0x37d598
HRESULT __stdcall sound_device_set_position(s_device *device, float x, float y, float z, dword deferred)
{
	return static_cast<c_device *>(device)->set_position(x, y, z, deferred);
}

// Public entry: gives a buffer back. Returns the references that are left.
// @retail 0x379f45
dword __stdcall sound_buffer_release(s_buffer *buffer)
{
	return static_cast<c_buffer *>(buffer)->release();
}

// Public entry: does nothing and returns 0. The title calls it when it has written the pieces that sound_buffer_lock gave it; the
// processor reads the memory itself.
// @retail 0x379f40
HRESULT __stdcall sound_buffer_unlock(void *, void *, void *, void *, void *)
{
	return 0;
}

// Public entry: plays a buffer; `flags` holds PLAY_ bits.
// @retail 0x37b6df
HRESULT __stdcall sound_buffer_play(s_buffer *buffer, dword reserved, dword reserved_2, dword flags)
{
	return static_cast<c_buffer *>(buffer)->play(reserved, reserved_2, flags);
}

// Public entry: stops a buffer at once.
// @retail 0x37b703
HRESULT __stdcall sound_buffer_stop(s_buffer *buffer)
{
	return static_cast<c_buffer *>(buffer)->stop();
}

// Public entry: stops a buffer at a time, in the way that the STOP_ bits say; at once if the time is 0 or has passed.
// @retail 0x37b71b
HRESULT __stdcall sound_buffer_stop_at(s_buffer *buffer, qword time, dword flags)
{
	return static_cast<c_buffer *>(buffer)->stop_at(time, flags);
}

// Public entry: pauses a buffer or lets it go on; `mode` is a PAUSE_ number.
// @retail 0x37b73f
HRESULT __stdcall sound_buffer_pause(s_buffer *buffer, dword mode)
{
	return static_cast<c_buffer *>(buffer)->pause(mode);
}

// Public entry: tells what a buffer does at the moment, as BUFFER_ bits.
// @retail 0x37b75b
HRESULT __stdcall sound_buffer_get_status(s_buffer *buffer, dword *status)
{
	return static_cast<c_buffer *>(buffer)->get_status(status);
}

// Public entry: tells where a buffer plays, and from which place on the title may write new samples; both in bytes.
// @retail 0x37b777
HRESULT __stdcall sound_buffer_get_play_position(s_buffer *buffer, dword *play, dword *write)
{
	return static_cast<c_buffer *>(buffer)->get_play_position(play, write);
}

// Public entry: lets a buffer go on at another place, given in bytes.
// @retail 0x37b797
HRESULT __stdcall sound_buffer_set_play_position(s_buffer *buffer, dword position)
{
	return static_cast<c_buffer *>(buffer)->set_play_position(position);
}

// Public entry: tells where the title may write `size` bytes of samples, from `offset` on; at the end of the buffer in two pieces.
// @retail 0x37b7b3
HRESULT __stdcall sound_buffer_lock(s_buffer *buffer, dword offset, dword size, void **first, dword *first_size, void **second, dword *second_size, dword flags)
{
	return static_cast<c_buffer *>(buffer)->lock(offset, size, first, first_size, second, second_size, flags);
}

// Public entry: stops a buffer and gives it other samples, the title's or memory of its own.
// @retail 0x37cc4a
HRESULT __stdcall sound_buffer_set_data(s_buffer *buffer, void *data, dword size)
{
	return static_cast<c_buffer *>(buffer)->set_data(data, size);
}

// Public entry: sets the volume of a buffer in hundredths of a decibel, 0 or below.
// @retail 0x37b66f
HRESULT __stdcall sound_buffer_set_volume(s_buffer *buffer, long volume)
{
	return static_cast<c_buffer *>(buffer)->set_volume(volume);
}

// Public entry: sets how many samples of each channel a buffer plays in a second; 0 = as its format says.
// @retail 0x37c5c8
HRESULT __stdcall sound_buffer_set_rate(s_buffer *buffer, dword rate)
{
	return static_cast<c_buffer *>(buffer)->set_rate(rate);
}

// Public entry: sets the filter of a buffer.
// @retail 0x37b68b
HRESULT __stdcall sound_buffer_set_filter(s_buffer *buffer, const s_filter *filter)
{
	return static_cast<c_buffer *>(buffer)->set_filter(filter);
}

// Public entry: sets by how much a buffer always stays below its volume, in hundredths of a decibel.
// @retail 0x37b6a7
HRESULT __stdcall sound_buffer_set_headroom(s_buffer *buffer, dword headroom)
{
	return static_cast<c_buffer *>(buffer)->set_headroom(headroom);
}

// Public entry: sets the mix bins that the channels of a buffer go to.
// @retail 0x37c5e4
HRESULT __stdcall sound_buffer_set_mixbins(s_buffer *buffer, const s_mixbins *mixbins)
{
	return static_cast<c_buffer *>(buffer)->set_mixbins(mixbins);
}

// Public entry: sets the volumes of a buffer in single mix bins.
// @retail 0x37b6c3
HRESULT __stdcall sound_buffer_set_mixbin_volumes(s_buffer *buffer, const s_mixbins *volumes)
{
	return static_cast<c_buffer *>(buffer)->set_mixbin_volumes(volumes);
}

// Public entry: reads the volumes and the pitch that the processor uses for a buffer at the moment.
// @retail 0x37b7e3
HRESULT __stdcall sound_buffer_get_levels(s_buffer *buffer, s_voice_levels *levels)
{
	return static_cast<c_buffer *>(buffer)->get_levels(levels);
}

// Public entry: sets where a buffer is. This function and the next six need a buffer with k_voice_3d.
// @retail 0x37c668
HRESULT __stdcall sound_buffer_set_3d_position(s_buffer *buffer, float x, float y, float z, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_3d_position(x, y, z, deferred);
}

// Public entry: sets the volume outside of a buffer's cone.
// @retail 0x37c600
HRESULT __stdcall sound_buffer_set_cone_outside_volume(s_buffer *buffer, long volume, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_cone_outside_volume(volume, deferred);
}

// Public entry: sets the distance from which on a buffer gets no quieter.
// @retail 0x37c620
HRESULT __stdcall sound_buffer_set_max_distance(s_buffer *buffer, float distance, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_max_distance(distance, deferred);
}

// Public entry: sets the distance up to which a buffer is at its full volume.
// @retail 0x37c644
HRESULT __stdcall sound_buffer_set_min_distance(s_buffer *buffer, float distance, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_min_distance(distance, deferred);
}

// Public entry: sets how strong the Doppler effect of a buffer is.
// @retail 0x37c69d
HRESULT __stdcall sound_buffer_set_doppler_factor(s_buffer *buffer, float factor, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_doppler_factor(factor, deferred);
}

// Public entry: sets how fast a buffer gets quieter with the distance.
// @retail 0x37c6c1
HRESULT __stdcall sound_buffer_set_rolloff_factor(s_buffer *buffer, float factor, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_rolloff_factor(factor, deferred);
}

// Public entry: sets how a buffer takes part in the listener's reverb.
// @retail 0x37c6e5
HRESULT __stdcall sound_buffer_set_reverb(s_buffer *buffer, const s_voice_reverb_values *reverb, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_reverb(reverb, deferred);
}

// Public entry: sets the volume of a stream in hundredths of a decibel, 0 or below.
// @retail 0x37b7ff
HRESULT __stdcall sound_stream_set_volume(c_stream_interface *stream, long volume)
{
	return static_cast<c_stream *>(stream)->set_volume(volume);
}

// Public entry: sets the pitch of a stream: 4096 for each octave above or below 48,000 samples a second.
// @retail 0x37b804
HRESULT __stdcall sound_stream_set_pitch(c_stream_interface *stream, long pitch)
{
	return static_cast<c_stream *>(stream)->set_pitch(pitch);
}

// Public entry: sets one of the two oscillators of a stream.
// @retail 0x37b809
HRESULT __stdcall sound_stream_set_oscillator(c_stream_interface *stream, const s_oscillator *oscillator)
{
	return static_cast<c_stream *>(stream)->set_oscillator(oscillator);
}

// Public entry: sets one of the two envelopes of a stream.
// @retail 0x37b80e
HRESULT __stdcall sound_stream_set_envelope(c_stream_interface *stream, const s_envelope *envelope)
{
	return static_cast<c_stream *>(stream)->set_envelope(envelope);
}

// Public entry: sets the filter of a stream.
// @retail 0x37b813
HRESULT __stdcall sound_stream_set_filter(c_stream_interface *stream, const s_filter *filter)
{
	return static_cast<c_stream *>(stream)->set_filter(filter);
}

// Public entry: sets by how much a stream always stays below its volume, in hundredths of a decibel.
// @retail 0x37b818
HRESULT __stdcall sound_stream_set_headroom(c_stream_interface *stream, dword headroom)
{
	return static_cast<c_stream *>(stream)->set_headroom(headroom);
}

// Public entry: sets the mix bins that the channels of a stream go to.
// @retail 0x37c70a
HRESULT __stdcall sound_stream_set_mixbins(c_stream_interface *stream, const s_mixbins *mixbins)
{
	return static_cast<c_stream *>(stream)->set_mixbins(mixbins);
}

// Public entry: sets the volumes of a stream in single mix bins.
// @retail 0x37b81d
HRESULT __stdcall sound_stream_set_mixbin_volumes(c_stream_interface *stream, const s_mixbins *volumes)
{
	return static_cast<c_stream *>(stream)->set_mixbin_volumes(volumes);
}

// Public entry: lets a stream play into a buffer, null = not any more.
// @retail 0x37c705
HRESULT __stdcall sound_stream_set_output(c_stream_interface *stream, s_buffer *output)
{
	return static_cast<c_stream *>(stream)->set_output(output);
}

// Public entry: pauses a stream or lets it go on; `mode` is a PAUSE_ number.
// @retail 0x37b822
HRESULT __stdcall sound_stream_pause(c_stream_interface *stream, dword mode)
{
	return static_cast<c_stream *>(stream)->pause(mode);
}

// Public entry: stops a stream and gives its packets back; the FLUSH_ bits say how and when. Without any it happens at once,
// whatever the time.
// @retail 0x37b827
HRESULT __stdcall sound_stream_flush_at(c_stream_interface *stream, qword time, dword flags)
{
	return static_cast<c_stream *>(stream)->flush_at(time, flags);
}

// Public entry: reads the volumes and the pitch that the processor uses for a stream at the moment.
// @retail 0x37b83f
HRESULT __stdcall sound_stream_get_levels(c_stream_interface *stream, s_voice_levels *levels)
{
	return static_cast<c_stream *>(stream)->get_levels(levels);
}
