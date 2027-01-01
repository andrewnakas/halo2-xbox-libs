// The device, of which there is one: begin with c_device::open. The methods that a title calls take the library's lock themselves
// and do nothing but fail after the console has begun to shut down. At the end are the public entries that make the device; they
// hold the lock while it is made or shared.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C" dword __stdcall IDirectSoundBuffer_Release(s_buffer *buffer);    // public_entries.cpp
extern "C" HRESULT __stdcall sound_buffer_stop(s_buffer *buffer);     // public_entries.cpp

extern const s_wave_format g_silence_format;   // of the device's own buffers: one channel, samples of 16 bits

// Registers the device as the only one, g_sound_device; it has no voices yet. It begins with two references: the caller's, and
// one of its own.
// @retail 0x37a132
c_device::c_device() : c_object(2)
{
	g_sound_device = this;
	LIST_INIT(voices);
}

// Gives back the processor and the settings.
// @retail 0x37a196
c_device::~c_device()
{
	g_sound_device = 0;
	RELEASE(processor);
	RELEASE(settings);
}

// Makes the settings, the processor, and four short buffers that play silence into all mix bins but the last, so that these
// always run. Fails if one of them cannot be made; what was made so far stays with the device.
// @retail 0x37d5f1
HRESULT __stdcall c_device::open()
{
	settings = new c_device_settings;
	HRESULT result = HRESULT_FROM_POINTER(settings);
	if (SUCCEEDED(result))
	{
		processor = new c_processor(settings);
		result = HRESULT_FROM_POINTER(processor);
	}
	if (SUCCEEDED(result))
		result = processor->open();
	if (SUCCEEDED(result))
	{
		s_buffer_description description;
		s_mixbin_volume entries[k_mixbins_per_voice];
		s_mixbins bins;
		memset(&description, 0, sizeof(description));
		memset(entries, 0, sizeof(entries));
		description.size = sizeof(description);
		description.format = &g_silence_format;
		description.mixbins = &bins;
		bins.count = k_mixbins_per_voice;
		bins.entries = entries;
		silence_data = sound_allocate(k_object_tag, k_silence_size, 1);
		result = HRESULT_FROM_POINTER(silence_data);
		if (SUCCEEDED(result))
		{
			for (dword i = 0; SUCCEEDED(result) && i < k_silence_buffers; i++)
			{
				for (dword j = 0; j < k_mixbins_per_voice; j++)
					entries[j].mixbin = i * k_mixbins_per_voice + j;
				if (entries[k_mixbins_per_voice - 1].mixbin == _mixbin_mixing)
					bins.count--;
				result = create_buffer(&description, &silence[i], 0);
				if (SUCCEEDED(result))
					result = silence[i]->set_data(silence_data, k_silence_size);
				if (SUCCEEDED(result))
					result = silence[i]->play(0, 0, k_play_looping);
			}
		}
	}
	return result;
}

// Returns the only device in `out`; the first call makes it. If its open fails the device can stay anyway: its own
// reference is given back only when all four buffers of silence are there. Then the next call gives out this device, which is not
// complete, and returns 0.
// @retail 0x37d72a
HRESULT __stdcall sound_share_device(c_device **out)
{
	HRESULT result = 0;
	if (g_sound_device)
		*out = SHARE(c_device, g_sound_device);
	else
	{
		c_device *device = new c_device;
		result = HRESULT_FROM_POINTER(device);
		if (SUCCEEDED(result))
			result = device->open();
		if (SUCCEEDED(result))
			*out = device;
		else if (device)
			device->release();
	}
	return result;
}

// Counts one more reference and returns how many there are, or E_FAIL after the shutdown.
// @retail 0x37a14f
dword __stdcall c_device::add_reference()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return c_object::add_reference();
}

// Gives back one reference and returns those that are left, or E_FAIL after the shutdown. Its own reference and those of its four
// buffers do not keep the device: when only they are left it stops and frees the buffers, and then itself.
// @retail 0x37c70f
dword __stdcall c_device::release()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	dword count = c_object::release();
	if (count == 1 + k_silence_buffers)     // its own reference, and one of each buffer
	{
		dword i, status;
		for (i = 0; i < k_silence_buffers; i++)
			sound_buffer_stop(silence[i]);
		for (i = 0; i < k_silence_buffers; i++)
		{
			do
				run_events();
			while (SUCCEEDED(silence[i]->get_status(&status)) && (status & k_buffer_playing));
			if (silence[i])
			{
				IDirectSoundBuffer_Release(silence[i]);
				silence[i] = 0;
			}
		}
		FREE(silence_data);
		count = c_object::release();
	}
	return count;
}

// Gets how many processor voices and pages are free, and how much memory the library has taken.
// @retail 0x37a1d0
HRESULT __stdcall c_device::get_caps(s_device_caps *caps)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	caps->free_voices = g_free_voices;
	caps->free_3d_voices = g_free_3d_voices;
	caps->free_pages = g_free_pages;
	caps->memory = g_pool_bytes + g_contiguous_bytes;
	return 0;
}

// Gets which speakers the console plays for, as k_speakers_ bits.
// @retail 0x37a23c
HRESULT __stdcall c_device::get_speaker_configuration(dword *configuration)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	*configuration = g_speaker_configuration & ~k_speakers_no_rear;
	return 0;
}

// Loads the title's effects. `map` tells which of them have a purpose for the library, null = none. If `description` is not null
// it gets a pointer to a table of the effects on success. The table belongs to the library: it is good until effects are loaded
// again, even without success, or until the device is gone. Fails as c_effects::load_image does.
// @retail 0x37a289
HRESULT __stdcall c_device::load_effects_image(void *image, dword size, const s_effect_map *map, void **description)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	settings->set_effect_map(map);
	return processor->load_effects_image(image, size, description);
}

// Changes `size` bytes of an effect's state, from `offset` on. With k_effect_deferred the processor does not get them until
// commit_effect_data, or until something else brings all such changes to it: commit_deferred_settings if the listener's reverb has
// changed and one of the effects is that reverb, or XAudioSetEffectData for a reverb. Fails if there is no such effect; the
// title must have loaded an image with at least one effect before (c_effects::find_effect).
// @retail 0x37a2ed
HRESULT __stdcall c_device::set_effect_data(dword effect, dword offset, const void *data, dword size, dword flags)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return processor->effects->set_data(effect, offset, data, size, flags);
}

// Reads `size` bytes of an effect's state, from `offset` on, out of the processor's own memory: a change that still waits for its commit
// is not in them. Fails if there is no such effect; as for set_effect_data, an image with at least one effect must have been loaded before.
// @retail 0x37a34f
HRESULT __stdcall c_device::get_effect_data(dword effect, dword offset, void *data, dword size)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return processor->effects->get_data(effect, offset, data, size);
}

// Asks the effects processor to take over what was changed with k_effect_deferred, in whole dwords: up to three bytes at the end are
// left out (c_effects::commit). Waits until it has done what it was asked before, but not for this. Does nothing if there is
// no such change.
// @retail 0x37a3ae
HRESULT __stdcall c_device::commit_effect_data()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	processor->effects->commit(0, 0);
	return 0;
}

// Sets the headroom of a mix bin, from 0 to 7; only the low three bits count. The code does not show the unit.
// @retail 0x37a3fe
HRESULT __stdcall c_device::set_mixbin_headroom(dword mixbin, dword headroom)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	settings->headroom[mixbin] = (byte)headroom;
	return processor->update_headroom(mixbin);
}

// Starts all voices that wait for each other (_pause_for_group) and for nothing else, all at the same sample. Fails if there is no
// memory for the list of them.
// @retail 0x37a45d
HRESULT __stdcall c_device::start_group()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	return processor->start_group();
}

// Handles the events of the voices: what the library may not do in an interrupt, such as giving packets and processor voices
// back.
// @retail 0x37a4aa
void __stdcall c_device::run_events()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return;
	processor->run_events();
}

// Makes a buffer. If that fails `out` stays as it was. The last parameter is not used.
// @retail 0x37d159
HRESULT __stdcall c_device::create_buffer(const s_buffer_description *description, s_buffer **out, void *unused)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	c_buffer *buffer = new c_buffer(this);
	HRESULT result = HRESULT_FROM_POINTER(buffer);
	if (SUCCEEDED(result))
		result = buffer->open(description);
	if (SUCCEEDED(result))
		*out = buffer;
	else if (buffer)
		buffer->release();
	return result;
}

// Makes a stream. If that fails `out` stays as it was. The last parameter is not used.
// @retail 0x37d1f5
HRESULT __stdcall c_device::create_stream(const s_stream_description *description, c_media_object **out, void *unused)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	c_stream *stream = new c_stream(this);
	HRESULT result = HRESULT_FROM_POINTER(stream);
	if (SUCCEEDED(result))
		result = stream->open(description);
	if (SUCCEEDED(result))
		*out = stream;
	else if (stream)
		stream->release();
	return result;
}

// Brings all 3-D and reverb values to the processor that were set with k_ds3d_deferred, those of the listener and those of the
// voices. A voice that does not play is left out. It keeps the marks of its own changes until it starts, but those of the
// listener are cleared here. So, as in the original, a voice that starts again after the listener has moved still sounds as from
// the old place of the listener, until one of the two is moved again.
// @retail 0x37cd15
HRESULT __stdcall c_device::commit_deferred_settings()
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	c_fpu_state state;
	sound_3d_locate(&settings->listener, 0);
	processor->update_reverb();
	for (s_list *entry = voices.next; entry != &voices; entry = entry->next)
		space_voice(entry)->update_3d();
	settings->listener.dirty = 0;
	settings->reverb.dirty = 0;
	return 0;
}

// Sets how many meters a unit of the title's space has. This value and the next four belong to the listener. With k_ds3d_deferred
// in `deferred` the change is only marked; else it reaches the processor at once, with all others that are marked.
// @retail 0x37d286
HRESULT __stdcall c_device::set_distance_factor(float factor, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	settings->listener.values.distance_factor = factor;
	settings->listener.dirty |= k_changed_all_distance_factors;
	if (!(deferred & k_ds3d_deferred))
		commit_deferred_settings();
	return 0;
}

// Sets how strong the Doppler effect is.
// @retail 0x37d2e5
HRESULT __stdcall c_device::set_doppler_factor(float factor, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	settings->listener.values.doppler_factor = factor;
	settings->listener.dirty |= k_changed_all_doppler_factors;
	if (!(deferred & k_ds3d_deferred))
		commit_deferred_settings();
	return 0;
}

// Sets how fast voices get quieter with the distance.
// @retail 0x37d344
HRESULT __stdcall c_device::set_rolloff_factor(float factor, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	settings->listener.values.rolloff_factor = factor;
	settings->listener.dirty |= k_changed_all_rolloff_factors;
	if (!(deferred & k_ds3d_deferred))
		commit_deferred_settings();
	return 0;
}

// Sets the direction in which the listener looks, and the one to the top of the head.
// @retail 0x37d3a3
HRESULT __stdcall c_device::set_orientation(float front_x, float front_y, float front_z, float top_x, float top_y, float top_z, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	settings->listener.values.front.x = front_x;
	settings->listener.values.front.y = front_y;
	settings->listener.values.front.z = front_z;
	settings->listener.values.top.x = top_x;
	settings->listener.values.top.y = top_y;
	settings->listener.values.top.z = top_z;
	settings->listener.dirty |= k_changed_listener_orientation;
	if (!(deferred & k_ds3d_deferred))
		commit_deferred_settings();
	return 0;
}

// Sets the listener's coordinates and applies the change unless deferred. Returns E_FAIL after shutdown.
// @retail 0x37d430
HRESULT __stdcall c_device::set_position(float x, float y, float z, dword deferred)
{
	c_library_lock lock;
	if (g_sound_shut_down)
		return E_FAIL;
	settings->listener.values.position.x = x;
	settings->listener.values.position.y = y;
	settings->listener.values.position.z = z;
	settings->listener.dirty |= k_changed_listener_position;
	if (!(deferred & k_ds3d_deferred))
		commit_deferred_settings();
	return 0;
}

// ---- the public entries: the title calls these three

// Returns the device in `out`; the first call makes it. Fails as sound_share_device does. The other two parameters are not used.
// @retail 0x37d797
extern "C" HRESULT __stdcall DirectSoundCreate(void *unused, s_device **out, void *unused_2)
{
	c_library_lock lock;
	c_device *device;
	HRESULT result = sound_share_device(&device);
	if (SUCCEEDED(result))
		*out = device;
	return result;
}

// Makes a buffer, and the device if there is none yet. The buffer holds a reference to the device. If one of them cannot be made
// the function fails, and `out` stays as it was.
// @retail 0x37d7de
extern "C" HRESULT __stdcall DirectSoundCreateBuffer(const s_buffer_description *description, s_buffer **out)
{
	c_device *device = 0;
	c_library_lock lock;
	HRESULT result = sound_share_device(&device);
	if (SUCCEEDED(result))
		result = device->create_buffer(description, out, 0);
	if (device)
		device->release();
	return result;
}

// Makes a stream, and the device if there is none yet. The stream holds a reference to the device. If one of them cannot be made
// the function fails, and `out` stays as it was.
// @retail 0x37d835
extern "C" HRESULT __stdcall sound_create_stream(const s_stream_description *description, c_media_object **out)
{
	c_device *device = 0;
	c_library_lock lock;
	HRESULT result = sound_share_device(&device);
	if (SUCCEEDED(result))
		result = device->create_stream(description, out, 0);
	if (device)
		device->release();
	return result;
}
