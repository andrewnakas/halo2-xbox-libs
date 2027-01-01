// What the title calls: for the library itself, then for the device (IDirectSound_), the buffers (IDirectSoundBuffer_) and the streams
// (IDirectSoundStream_). These are the public names, under which the game calls them; the few that it does not call have names of ours, such
// as sound_buffer_stop. Begin with DirectSoundCreate, DirectSoundCreateBuffer and sound_create_stream, which are in device.cpp because
// they make the device. Most functions here only find the object behind the title's pointer and call its method. What that does
// in detail, and when it fails, is there, in device.cpp, buffer.cpp and stream.cpp.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "win32_functions.h"

extern "C"
{
	void *__stdcall XGetSectionHandleA(const char *name);
	dword __stdcall XGetSectionSize(void *section);
	void *__stdcall XLoadSectionByHandle(void *section);
	long __stdcall XFreeSectionByHandle(void *section);
}

// These entries have C linkage. The movie player calls some of them from C.
extern "C"
{

// Chooses the 3-D functions that know no height and need no center speaker.
// @retail 0x379f5b
void __stdcall DirectSoundUseLightHRTF4Channel()
{
	c_library_lock lock;
	flat_3d_install();
}

// Handles what the library may not do in an interrupt. The title has to call it regularly. Does nothing without a device.
// @retail 0x37b844
void __stdcall DirectSoundDoWork()
{
	c_library_lock lock;
	if (g_sound_device)
		g_sound_device->run_events();
}

// Reads an effects image from a section of the executable or from a file, as `flags` says, and loads it. The memory into which it
// was read is freed again. The table of effects that `description` gets, if it is not null, is memory of the library, which
// c_device::load_effects_image explains. Fails if there is no device, if the image cannot be read, or if it cannot be loaded.
// @retail 0x37b86d
HRESULT __stdcall XAudioDownloadEffectsImage(const char *name, const s_effect_map *map, dword flags, void **description)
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

			// A section supplies its own storage. Get its size before loading it.
			handle = XGetSectionHandleA(name);
			if (handle == INVALID_HANDLE_VALUE)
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

			// A file needs a temporary buffer large enough for the entire image.
			handle = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
			if (handle == INVALID_HANDLE_VALUE)
				result = HRESULT_FROM_WIN32(GetLastError());
			if (SUCCEEDED(result))
			{
				size = GetFileSize(handle, 0);
				if (!size)
					result = HRESULT_FROM_WIN32(GetLastError());
			}
			if (SUCCEEDED(result))
			{
				image = sound_allocate(k_data_tag, size, 0);
				result = HRESULT_FROM_POINTER(image);
			}
			if (SUCCEEDED(result))
			{
				if (!ReadFile(handle, image, size, &size, 0))
					result = HRESULT_FROM_WIN32(GetLastError());
			}
		}
	}
	// Once either read succeeds, the device gets the image and the number of bytes available.
	if (SUCCEEDED(result))
		result = g_sound_device->load_effects_image(image, size, map, description);
	// the processor has a copy now, or there was an error: section or memory and file are given back in both cases
	if (flags & k_image_in_section)
	{
		if (handle && handle != INVALID_HANDLE_VALUE)
			XFreeSectionByHandle(handle);
	}
	else
	{
		if (image)
			sound_free(image);
		if (handle && handle != INVALID_HANDLE_VALUE)
			CloseHandle(handle);
	}
	return result;
}

// Gives back one reference to the device. Returns those that are left, or E_FAIL after the shutdown.
// @retail 0x379f2a
dword __stdcall IDirectSound_Release(s_device *device)
{
	return static_cast<c_device *>(device)->release();
}

// Gets how many processor voices and pages are free, and how much memory the library has taken.
// @retail 0x37b5ae
HRESULT __stdcall IDirectSound_GetCaps(s_device *device, s_device_caps *caps)
{
	return static_cast<c_device *>(device)->get_caps(caps);
}

// Gets which speakers the console plays for, as k_speakers_ bits.
// @retail 0x37b5ca
HRESULT __stdcall IDirectSound_GetSpeakerConfig(s_device *device, dword *configuration)
{
	return static_cast<c_device *>(device)->get_speaker_configuration(configuration);
}

// Reads bytes at an offset in the running effect's state, excluding pending writes.
// @retail 0x37b5e6
HRESULT __stdcall IDirectSound_GetEffectData(s_device *device, dword effect, dword offset, void *data, dword size)
{
	return static_cast<c_device *>(device)->get_effect_data(effect, offset, data, size);
}

// Changes `size` bytes of the state of an effect. With k_effect_deferred the change waits for a commit of the effects; see
// c_device::set_effect_data.
// @retail 0x37b60d
HRESULT __stdcall IDirectSound_SetEffectData(s_device *device, dword effect, dword offset, const void *data, dword size, dword flags)
{
	return static_cast<c_device *>(device)->set_effect_data(effect, offset, data, size, flags);
}

// Sets the headroom of a mix bin, from 0 to 7.
// @retail 0x37b637
HRESULT __stdcall IDirectSound_SetMixBinHeadroom(s_device *device, dword mixbin, dword headroom)
{
	return static_cast<c_device *>(device)->set_mixbin_headroom(mixbin, headroom);
}

// With a nonzero group count, resumes voices that have started and are paused only for the group.
// @retail 0x37b657
HRESULT __stdcall IDirectSound_SynchPlayback(s_device *device)
{
	return static_cast<c_device *>(device)->start_group();
}

// Makes a buffer, a voice that plays samples from one piece of memory. The last parameter is not used.
// @retail 0x37d4be
HRESULT __stdcall IDirectSound_CreateSoundBuffer(s_device *device, const s_buffer_description *description, s_buffer **out, void *unused)
{
	return static_cast<c_device *>(device)->create_buffer(description, out, unused);
}

// Makes a stream, a voice that plays packets one after the other. The last parameter is not used.
// @retail 0x37d4e2
HRESULT __stdcall IDirectSound_CreateSoundStream(s_device *device, const s_stream_description *description, c_media_object **out, void *unused)
{
	return static_cast<c_device *>(device)->create_stream(description, out, unused);
}

// Brings the 3-D and reverb values to the processor that were set with k_ds3d_deferred: those of the listener, and those of the voices
// that play. c_device::commit_deferred_settings says what the others miss.
// @retail 0x37d141
HRESULT __stdcall IDirectSound_CommitDeferredSettings(s_device *device)
{
	return static_cast<c_device *>(device)->commit_deferred_settings();
}

// Sets meters per game unit for the listener,
// committing pending changes unless deferred.
// @retail 0x37d506
HRESULT __stdcall IDirectSound_SetDistanceFactor(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->set_distance_factor(factor, deferred);
}

// Sets the listener's multiplier for pitch shifts due to motion, optionally deferring the change.
// @retail 0x37d52a
HRESULT __stdcall IDirectSound_SetDopplerFactor(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->set_doppler_factor(factor, deferred);
}

// Sets how fast voices get quieter with the distance.
// @retail 0x37d5cd
HRESULT __stdcall IDirectSound_SetRolloffFactor(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->set_rolloff_factor(factor, deferred);
}

// Sets the direction in which the listener looks, and the one to the top of the head.
// @retail 0x37d54e
HRESULT __stdcall IDirectSound_SetOrientation(s_device *device, float front_x, float front_y, float front_z, float top_x, float top_y,
	float top_z, dword deferred)
{
	return static_cast<c_device *>(device)->set_orientation(front_x, front_y, front_z, top_x, top_y, top_z, deferred);
}

// Moves the listener to (x, y, z) immediately or on the next commit. Returns E_FAIL after shutdown.
// @retail 0x37d598
HRESULT __stdcall IDirectSound_SetPosition(s_device *device, float x, float y, float z, dword deferred)
{
	return static_cast<c_device *>(device)->set_position(x, y, z, deferred);
}

// Gives back one reference to a buffer. Returns those that are left, or E_FAIL after the shutdown.
// @retail 0x379f45
dword __stdcall IDirectSoundBuffer_Release(s_buffer *buffer)
{
	return static_cast<c_buffer *>(buffer)->release();
}

// Does nothing and returns 0. The movie player calls it after writing the pieces from IDirectSoundBuffer_Lock.
// The processor reads the memory itself.
// @retail 0x379f40
HRESULT __stdcall sound_buffer_unlock(s_buffer *, void * /* first piece */, dword /* bytes */, void * /* second piece */, dword /* bytes */)
{
	return 0;
}

// Plays a buffer; `flags` holds k_play_ bits. The two parameters before it are not used.
// @retail 0x37b6df
HRESULT __stdcall IDirectSoundBuffer_Play(s_buffer *buffer, dword unused, dword unused_2, dword flags)
{
	return static_cast<c_buffer *>(buffer)->play(unused, unused_2, flags);
}

// Stops playback immediately. Returns E_FAIL after shutdown.
// @retail 0x37b703
HRESULT __stdcall sound_buffer_stop(s_buffer *buffer)
{
	return static_cast<c_buffer *>(buffer)->stop();
}

// Stops a buffer at a time, in the way that the k_stop_ bits say; at once if the time is 0 or has passed. The time is a system time
// in units of 100 ns; a negative one counts from now.
// @retail 0x37b71b
HRESULT __stdcall IDirectSoundBuffer_StopEx(s_buffer *buffer, qword time, dword flags)
{
	return static_cast<c_buffer *>(buffer)->stop_at(time, flags);
}

// Pauses a buffer or lets it go on; `mode` is an e_pause. For a buffer that does not play the result is `mode`.
// @retail 0x37b73f
HRESULT __stdcall IDirectSoundBuffer_Pause(s_buffer *buffer, dword mode)
{
	return static_cast<c_buffer *>(buffer)->pause(mode);
}

// Reports playback, pause and loop flags, counting a buffer still stopping as playing.
// @retail 0x37b75b
HRESULT __stdcall IDirectSoundBuffer_GetStatus(s_buffer *buffer, dword *status)
{
	return static_cast<c_buffer *>(buffer)->get_status(status);
}

// Gets where a buffer plays, and from where on the title may write new samples; both in bytes.
// @retail 0x37b777
HRESULT __stdcall sound_buffer_get_play_position(s_buffer *buffer, dword *play, dword *write)
{
	return static_cast<c_buffer *>(buffer)->get_play_position(play, write);
}

// Lets a buffer go on at another place, given in bytes.
// @retail 0x37b797
HRESULT __stdcall IDirectSoundBuffer_SetCurrentPosition(s_buffer *buffer, dword position)
{
	return static_cast<c_buffer *>(buffer)->set_play_position(position);
}

// Gets where the title may write `size` bytes of samples, from `offset` on. That can be two pieces, one at the end of the buffer
// and one at its beginning; the second is only given if neither `second` nor `second_size` is null. DSBLOCK_ bits in `flags`
// replace `offset` or `size`, see c_buffer::lock.
// @retail 0x37b7b3
HRESULT __stdcall IDirectSoundBuffer_Lock(s_buffer *buffer, dword offset, dword size, void **first, dword *first_size, void **second,
	dword *second_size, dword flags)
{
	return static_cast<c_buffer *>(buffer)->lock(offset, size, first, first_size, second, second_size, flags);
}

// Stops a buffer and gives it other samples: the title's, or for a null pointer `size` bytes of its own. Does nothing if both are
// as before.
// @retail 0x37cc4a
HRESULT __stdcall IDirectSoundBuffer_SetBufferData(s_buffer *buffer, void *data, dword size)
{
	return static_cast<c_buffer *>(buffer)->set_data(data, size);
}

// Sets the volume of a buffer in hundredths of a decibel, 0 or below.
// @retail 0x37b66f
HRESULT __stdcall IDirectSoundBuffer_SetVolume(s_buffer *buffer, long volume)
{
	return static_cast<c_buffer *>(buffer)->set_volume(volume);
}

// Sets how many samples of each channel a buffer plays in a second; 0 = as many as its format says.
// @retail 0x37c5c8
HRESULT __stdcall sound_buffer_set_rate(s_buffer *buffer, dword rate)
{
	return static_cast<c_buffer *>(buffer)->set_rate(rate);
}

// Sets the filter of a buffer; null = send the old one again.
// @retail 0x37b68b
HRESULT __stdcall IDirectSoundBuffer_SetFilter(s_buffer *buffer, const s_filter *filter)
{
	return static_cast<c_buffer *>(buffer)->set_filter(filter);
}

// Sets by how much a buffer always stays below its volume, in hundredths of a decibel.
// @retail 0x37b6a7
HRESULT __stdcall IDirectSoundBuffer_SetHeadroom(s_buffer *buffer, dword headroom)
{
	return static_cast<c_buffer *>(buffer)->set_headroom(headroom);
}

// Sets the mix bins that the channels of a buffer go to, with their volumes; null = the usual ones for this kind of buffer.
// @retail 0x37c5e4
HRESULT __stdcall IDirectSoundBuffer_SetMixBins(s_buffer *buffer, const s_mixbins *mixbins)
{
	return static_cast<c_buffer *>(buffer)->set_mixbins(mixbins);
}

// Sets the volumes of a buffer in single mix bins, in hundredths of a decibel.
// @retail 0x37b6c3
HRESULT __stdcall IDirectSoundBuffer_SetMixBinVolumes(s_buffer *buffer, const s_mixbins *volumes)
{
	return static_cast<c_buffer *>(buffer)->set_mixbin_volumes(volumes);
}

// Reads the volumes and the pitch that the processor uses at the moment for the first of a buffer's processor voices.
// @retail 0x37b7e3
HRESULT __stdcall IDirectSoundBuffer_GetVoiceProperties(s_buffer *buffer, s_voice_levels *levels)
{
	return static_cast<c_buffer *>(buffer)->get_levels(levels);
}

// Places a 3-D buffer in game coordinates. A deferred change waits for a 3-D update while the voice plays.
// An immediate change to the same voice can trigger that update.
// @retail 0x37c668
HRESULT __stdcall IDirectSoundBuffer_SetPosition(s_buffer *buffer, float x, float y, float z, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_3d_position(x, y, z, deferred);
}

// Sets the volume outside of a buffer's cone, in hundredths of a decibel.
// @retail 0x37c600
HRESULT __stdcall IDirectSoundBuffer_SetConeOutsideVolume(s_buffer *buffer, long volume, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_cone_outside_volume(volume, deferred);
}

// Sets the maximum distance of a buffer. From there on it gets no quieter, or with k_voice_mute_far it is silent.
// @retail 0x37c620
HRESULT __stdcall IDirectSoundBuffer_SetMaxDistance(s_buffer *buffer, float distance, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_max_distance(distance, deferred);
}

// Sets the minimum distance of a buffer. Up to there it is at its full volume.
// @retail 0x37c644
HRESULT __stdcall IDirectSoundBuffer_SetMinDistance(s_buffer *buffer, float distance, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_min_distance(distance, deferred);
}

// Scales the pitch shift from buffer motion in combination with the listener's Doppler factor.
// @retail 0x37c69d
HRESULT __stdcall IDirectSoundBuffer_SetDopplerFactor(s_buffer *buffer, float factor, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_doppler_factor(factor, deferred);
}

// Sets how fast a buffer gets quieter with the distance.
// @retail 0x37c6c1
HRESULT __stdcall IDirectSoundBuffer_SetRolloffFactor(s_buffer *buffer, float factor, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_rolloff_factor(factor, deferred);
}

// Sets a 3-D buffer's direct and reflected levels, obstruction and occlusion now or at the next update.
// @retail 0x37c6e5
HRESULT __stdcall IDirectSoundBuffer_SetI3DL2Source(s_buffer *buffer, const s_voice_reverb_values *reverb, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->set_reverb(reverb, deferred);
}

// Sets the volume of a stream in hundredths of a decibel, 0 or below.
// @retail 0x37b7ff
HRESULT __stdcall IDirectSoundStream_SetVolume(c_media_object *stream, long volume)
{
	return static_cast<c_stream *>(stream)->set_volume(volume);
}

// Sets the pitch of a stream: 0 = 48,000 samples a second, and 4096 more or less for each octave above or below.
// @retail 0x37b804
HRESULT __stdcall IDirectSoundStream_SetPitch(c_media_object *stream, long pitch)
{
	return static_cast<c_stream *>(stream)->set_pitch(pitch);
}

// Sets stream oscillator zero for volume, pitch and filter modulation or oscillator one for pitch alone.
// @retail 0x37b809
HRESULT __stdcall IDirectSoundStream_SetLFO(c_media_object *stream, const s_oscillator *oscillator)
{
	return static_cast<c_stream *>(stream)->set_oscillator(oscillator);
}

// Sets a stream envelope, applying pitch and filter changes only for envelope zero.
// @retail 0x37b80e
HRESULT __stdcall IDirectSoundStream_SetEG(c_media_object *stream, const s_envelope *envelope)
{
	return static_cast<c_stream *>(stream)->set_envelope(envelope);
}

// Sets the filter of a stream; null = send the old one again.
// @retail 0x37b813
HRESULT __stdcall IDirectSoundStream_SetFilter(c_media_object *stream, const s_filter *filter)
{
	return static_cast<c_stream *>(stream)->set_filter(filter);
}

// Sets by how much a stream always stays below its volume, in hundredths of a decibel.
// @retail 0x37b818
HRESULT __stdcall IDirectSoundStream_SetHeadroom(c_media_object *stream, dword headroom)
{
	return static_cast<c_stream *>(stream)->set_headroom(headroom);
}

// Sets the mix bins that the channels of a stream go to, with their volumes; null = the usual ones for this kind of stream.
// @retail 0x37c70a
HRESULT __stdcall IDirectSoundStream_SetMixBins(c_media_object *stream, const s_mixbins *mixbins)
{
	return static_cast<c_stream *>(stream)->set_mixbins(mixbins);
}

// Sets the volumes of a stream in single mix bins, in hundredths of a decibel.
// @retail 0x37b81d
HRESULT __stdcall IDirectSoundStream_SetMixBinVolumes(c_media_object *stream, const s_mixbins *volumes)
{
	return static_cast<c_stream *>(stream)->set_mixbin_volumes(volumes);
}

// Lets a stream play into a buffer, null = no longer into any.
// @retail 0x37c705
HRESULT __stdcall IDirectSoundStream_SetOutputBuffer(c_media_object *stream, s_buffer *output)
{
	return static_cast<c_stream *>(stream)->set_output(output);
}

// Pauses or resumes a stream, optionally holding packets before playback or waiting for a synchronized start.
// @retail 0x37b822
HRESULT __stdcall IDirectSoundStream_Pause(c_media_object *stream, dword mode)
{
	return static_cast<c_stream *>(stream)->pause(mode);
}

// Stops a stream and gives its packets back. The k_flush_ bits in `flags` say how; without any it happens at once, whatever the
// time. The time is a system time in units of 100 ns; a negative one counts from now. c_stream::flush_at says when the packets come
// back later, or not at all.
// @retail 0x37b827
HRESULT __stdcall IDirectSoundStream_FlushEx(c_media_object *stream, qword time, dword flags)
{
	return static_cast<c_stream *>(stream)->flush_at(time, flags);
}

// Reads the volumes and the pitch that the processor uses at the moment for the first of a stream's processor voices.
// @retail 0x37b83f
HRESULT __stdcall IDirectSoundStream_GetVoiceProperties(c_media_object *stream, s_voice_levels *levels)
{
	return static_cast<c_stream *>(stream)->get_levels(levels);
}

}
