// The sound library: the rest of the 3-D methods of buffers, setting up the settings objects, buffers, streams and the device,
// working out where a voice stands relative to the listener, and the functions that create all of them.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	dword __stdcall XGetAudioFlags();
}

inline c_voice *voice_of_entry(s_list *entry) { return (c_voice *)((byte *)entry - 0x14); }
inline bool differ(const s_vector *a, const s_vector *b) { return memcmp(a, b, sizeof(s_vector)) != 0; }

HRESULT __stdcall c_buffer::function_37c4d2(const s_voice_reverb_values *reverb, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37c0e9(reverb, deferred);
}

HRESULT __stdcall c_stream::function_37c524(s_buffer *output)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37bf27(output);
}

HRESULT __stdcall c_stream::function_37c576(const s_mixbins *mixbins)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37bf7b(mixbins);
}

// ---- what the title calls

HRESULT __stdcall function_37c5c8(s_buffer *buffer, dword rate)
{
	return static_cast<c_buffer *>(buffer)->function_37c225(rate);
}

HRESULT __stdcall function_37c5e4(s_buffer *buffer, const s_mixbins *mixbins)
{
	return static_cast<c_buffer *>(buffer)->function_37c273(mixbins);
}

HRESULT __stdcall function_37c600(s_buffer *buffer, long volume, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->function_37c2c1(volume, deferred);
}

HRESULT __stdcall function_37c620(s_buffer *buffer, float distance, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->function_37c313(distance, deferred);
}

HRESULT __stdcall function_37c644(s_buffer *buffer, float distance, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->function_37c369(distance, deferred);
}

HRESULT __stdcall function_37c668(s_buffer *buffer, float x, float y, float z, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->function_37c3bf(x, y, z, deferred);
}

HRESULT __stdcall function_37c69d(s_buffer *buffer, float factor, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->function_37c426(factor, deferred);
}

HRESULT __stdcall function_37c6c1(s_buffer *buffer, float factor, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->function_37c47c(factor, deferred);
}

HRESULT __stdcall function_37c6e5(s_buffer *buffer, const s_voice_reverb_values *reverb, dword deferred)
{
	return static_cast<c_buffer *>(buffer)->function_37c4d2(reverb, deferred);
}

HRESULT __stdcall function_37c705(c_stream_interface *stream, s_buffer *output)
{
	return static_cast<c_stream *>(stream)->function_37c524(output);
}

HRESULT __stdcall function_37c70a(c_stream_interface *stream, const s_mixbins *mixbins)
{
	return static_cast<c_stream *>(stream)->function_37c576(mixbins);
}

dword __stdcall function_379f45(s_buffer *buffer);
HRESULT __stdcall function_37b703(s_buffer *buffer);

// the device's own four buffers hold it; when only they are left they are stopped and released first
// @retail 0x4112dc
dword __stdcall c_device::release()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	dword count = c_object::release();
	if (count == 5)
	{
		dword i, status;
		for (i = 0; i < 4; i++)
			function_37b703(noise[i]);
		for (i = 0; i < 4; i++)
		{
			do
				function_37a4aa();
			while (SUCCEEDED(noise[i]->get_status(&status)) && (status & 1));
			if (noise[i])
			{
				function_379f45(noise[i]);
				noise[i] = 0;
			}
		}
		FREE(noise_data);
		count = c_object::release();
	}
	return count;
}

// ---- voice settings

c_voice_settings::~c_voice_settings()
{
	if (output)
		function_37bd54(0);
	FREE(voice_3d);
	FREE(envelopes);
}

// stands in this file because the compiler looks into it: function_37c825 comes out differently without its body
extern s_mixbins data_38589c;     // for voices placed in space
extern s_mixbins data_38577c;     // none
extern s_mixbins *data_38576c[];  // by the number of channels / 2

void c_voice_settings::function_37bc89(const s_mixbins *in)
{
	if (!in)
	{
		if (flags & 0x200010)
			in = &data_38589c;
		else if (output)
			in = &data_38577c;
		else
			in = data_38576c[format.channels >> 1];
	}
	for (dword i = 0; i < in->count; i++)
	{
		mixbins[i] = (byte)in->entries[i].mixbin;
		volumes[mixbins[i]] = in->entries[i].volume;
	}
	mixbin_count = in->count;
	if (output && (output->buffer_settings->flags & 0x82000))
		function_37a500(output->buffer_settings->input_mixbin);
	if (flags & 0x10)
	{
		if (mixbin_count >= 5 && mixbins[4] == 2)
		{
			if (!(voice_3d->flags & 2))
			{
				voice_3d->flags |= 2;
				voice_3d->dirty |= 0x4000000;
			}
		}
		else if (voice_3d->flags & 2)
		{
			voice_3d->flags &= ~2;
			voice_3d->dirty |= 0x4000000;
		}
	}
}

static dword __fastcall function_379d9d(dword mask)
{
	__asm bsf eax, ecx
}

dword __stdcall function_37da87(s_voice_format *out, const s_wave_format *format);
long __stdcall function_379f7a(dword rate);

// takes over the format; true if the mix bins were set from its channel mask
long c_voice_settings::function_37c825(const s_wave_format *in, long set_mixbins)
{
	long done = 0;
	dword mask = function_37da87(&format, in);
	if (mask && !(flags & 0x200010) && set_mixbins)
	{
		s_mixbin_volume entries[8];
		s_mixbins bins;
		bins.count = 0;
		bins.entries = entries;
		while (mask && bins.count < 8)
		{
			entries[bins.count].mixbin = function_379d9d(mask);
			entries[bins.count].volume = 0;
			mask &= ~(1 << entries[bins.count].mixbin);
			bins.count++;
		}
		function_37bc89(&bins);
		done = 1;
	}
	pitch = function_379f7a(format.rate);
	return done;
}

// uses the title's memory, or allocates its own if there is only a size
HRESULT c_buffer_settings::function_37c8ab(void *in, dword in_size)
{
	HRESULT result = 0;
	if (flags & 0x80000000)
		data = 0;
	else
		FREE(data);
	size = in_size;
	if (size)
	{
		if (in)
		{
			flags |= 0x80000000;
			data = in;
		}
		else
		{
			flags &= ~0x80000000;
			data = function_37d952(data_tag, size, 0);
			result = HRESULT_FROM_POINTER(data);
		}
	}
	function_37c1b3(0, size);
	return result;
}

HRESULT __stdcall c_buffer::function_37c937(void *data, dword size)
{
	HRESULT result = 0;
	long any = data || size;
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	if (data != buffer_settings->data || size != buffer_settings->size)
	{
		result = hardware->function_3830cc(any);
		if (SUCCEEDED(result))
			result = buffer_settings->function_37c8ab(data, size);
		if (SUCCEEDED(result) && any)
			result = hardware->function_382f7c();
	}
	return result;
}

c_stream::c_stream(c_device *device) : c_voice(device)
{
}

// ---- where a voice stands relative to the listener

typedef void (__stdcall *offset_function)(dword mode, const s_vector *listener, const s_vector *voice, s_vector *offset, float *distance);
typedef void (__stdcall *cone_angle_function)(const s_vector *orientation, const s_vector *offset, float *angle);
typedef void (__stdcall *speed_function)(dword mode, const s_vector *listener, const s_vector *voice, const s_vector *offset, float *speed);
extern offset_function data_3871c8;
extern cone_angle_function data_3871d0;
extern speed_function data_3871d4;
void __stdcall function_379da1(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset, float distance, float *azimuth, float *elevation);
void __stdcall function_37db87(const s_vector *a, const s_vector *b, s_vector *product);

// computes again what depends on a changed parameter; the high halves of the flags belong to the voice
void __stdcall function_37ca0a(s_listener *listener, s_voice_3d *voice)
{
	c_fpu_state state;
	s_listener new_listener;
	s_voice_3d new_voice;
	dword changed = listener->dirty;
	dword known = listener->dirty_4;
	if (voice)
	{
		changed |= voice->dirty;
		known |= voice->dirty_4;
	}
	if ((changed & 4) || !(known & 0x40))
	{
		function_37db87(&listener->values.front, &listener->values.top, &new_listener.right);
		if (differ(&new_listener.right, &listener->right))
		{
			changed |= 0x40;
			listener->right = new_listener.right;
		}
		known |= 0x40;
	}
	if (changed & 0x400000)
	{
		if (voice->values.mode != 2)
			changed |= 0x7ff0000;
		else
			changed &= 0x400000;
	}
	if (voice && voice->values.mode != 2)
	{
		if ((changed & 0x410001) || (known & 0x18000000) != 0x18000000)
		{
			data_3871c8(voice->values.mode, &listener->values.position, &voice->values.position, &new_voice.offset, &new_voice.distance);
			if (differ(&new_voice.offset, &voice->offset))
			{
				changed |= 0x8000000;
				voice->offset = new_voice.offset;
			}
			if (new_voice.distance != voice->distance)
			{
				changed |= 0x10000000;
				voice->distance = new_voice.distance;
			}
			known |= 0x18000000;
		}
		if ((changed & 0x18400044) || (known & 0x20000000) != 0x20000000)
		{
			function_379da1(voice->values.mode, &listener->values.front, &listener->values.top, &listener->right, &voice->offset, voice->distance,
				&new_voice.azimuth, &new_voice.elevation);
			if (new_voice.azimuth != voice->azimuth || new_voice.elevation != voice->elevation)
			{
				changed |= 0x20000000;
				voice->azimuth = new_voice.azimuth;
				voice->elevation = new_voice.elevation;
			}
			known |= 0x20000000;
		}
		if ((changed & 0x8080000) || (known & 0x40000000) != 0x40000000)
		{
			data_3871d0(&voice->values.cone_orientation, &voice->offset, &new_voice.cone_angle);
			if (new_voice.cone_angle != voice->cone_angle)
			{
				changed |= 0x40000000;
				voice->cone_angle = new_voice.cone_angle;
			}
			known |= 0x40000000;
		}
		if ((changed & 0x8420002) || (known & 0x80000000) != 0x80000000)
		{
			data_3871d4(voice->values.mode, &listener->values.velocity, &voice->values.velocity, &voice->offset, &new_voice.field_6c);
			if (new_voice.field_6c != voice->field_6c)
			{
				changed |= 0x80000000;
				voice->field_6c = new_voice.field_6c;
			}
			known |= 0x80000000;
		}
	}
	if (changed & 0x7f)
		listener->dirty = changed & 0x7f;
	if (known & 0x7f)
		listener->dirty_4 = known & 0x7f;
	if (changed & 0xffff0000)
		voice->dirty = changed & 0xffff0000;
	if (known & 0xffff0000)
		voice->dirty_4 = known & 0xffff0000;
}

HRESULT __stdcall function_37cc4a(s_buffer *buffer, void *data, dword size)
{
	return static_cast<c_buffer *>(buffer)->function_37c937(data, size);
}

// ---- setting up

extern const s_listener_values data_3857ec;
extern const s_reverb_values data_3857b8;
extern const s_voice_3d_values data_385854;
extern const s_voice_reverb_values data_385828;
extern const s_wave_format data_385748;   // of buffers that mix other voices
extern const s_wave_format data_385784;   // of the device's own buffers

c_device_settings::c_device_settings()
{
	listener.values = data_3857ec;
	listener.dirty = 0x3f;
	reverb.dirty = 0xfff;
	reverb.values = data_3857b8;
	listener.dirty = 0x3f;
	reverb.dirty = 0xfff;
	dword configuration = data_386b08;
	if ((configuration & 0xffff) > 2 || (configuration & 0xfffc0000))
		configuration = XGetAudioFlags();
	data_386b04 = configuration;
	for (dword i = 0; i < 31; i++)
		headroom[i] = 1;
	headroom[31] = 0;
	function_37a110(0);
}

HRESULT __stdcall c_device::function_37cd15()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	c_fpu_state state;
	function_37ca0a(&settings->listener, 0);
	processor->function_37ee86();
	for (s_list *entry = voices.next; entry != &voices; entry = entry->next)
		voice_of_entry(entry)->function_37a669();
	settings->listener.dirty = 0;
	settings->reverb.dirty = 0;
	return 0;
}

HRESULT c_voice_settings::function_37cdca(dword in_flags, const s_wave_format *in_format, const s_mixbins *in_mixbins)
{
	HRESULT result = 0;
	flags = in_flags;
	if (flags & 0x182000)
		headroom = 0;
	else if (flags & 0x200010)
		headroom = 0;
	else
		headroom = 600;
	if (flags & 0x10)
	{
		voice_3d = (s_voice_space *)function_37d952(data_tag, sizeof(s_voice_space), 1);
		result = HRESULT_FROM_POINTER(voice_3d);
		if (SUCCEEDED(result))
		{
			voice_3d->values = data_385854;
			voice_3d->reverb.values = data_385828;
			voice_3d->dirty = 0x7ff0000;
			voice_3d->reverb.dirty = 0x7f0000;
		}
	}
	if (SUCCEEDED(result) && (flags & 0x400010))
	{
		envelopes = (dword *)function_37d952(data_tag, 0x38, 1);
		result = HRESULT_FROM_POINTER(envelopes);
		flags |= 0x1000000;
	}
	if (SUCCEEDED(result))
	{
		if (!function_37c825(in_format, in_mixbins == 0))
			function_37bc89(in_mixbins);
		volume = -headroom;
	}
	return result;
}

c_buffer_settings::~c_buffer_settings()
{
	function_37c8ab(0, 0);
	function_37a68d(0, 0);
}

HRESULT c_buffer_settings::function_37cef1(const s_buffer_description *description)
{
	const s_wave_format *format = &data_385748;
	if (!(description->flags & 0x182000))
		format = description->format;
	HRESULT result = function_37cdca(description->flags, format, description->mixbins);
	if (SUCCEEDED(result))
	{
		if (description->flags & 0x180000)
			input_mixbin = description->input_mixbin;
		else if (description->flags & 0x2000)
			input_mixbin = 0x1f;
		if (description->bytes)
			result = function_37c8ab(0, description->bytes);
	}
	return result;
}

HRESULT __stdcall c_buffer::function_37cf56(const s_buffer_description *description)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	buffer_settings = new c_buffer_settings;
	HRESULT result = HRESULT_FROM_POINTER(buffer_settings);
	if (SUCCEEDED(result))
		result = buffer_settings->function_37cef1(description);
	if (SUCCEEDED(result))
	{
		hardware = new c_hardware_buffer(device->processor, buffer_settings);
		result = HRESULT_FROM_POINTER(hardware);
	}
	if (SUCCEEDED(result))
		result = hardware->function_382f58();
	if (SUCCEEDED(result))
		function_37be6c(hardware, buffer_settings);
	return result;
}

HRESULT c_stream_settings::function_37d05e(const s_stream_description *description)
{
	HRESULT result = function_37cdca(description->flags, description->format, description->mixbins);
	if (SUCCEEDED(result))
	{
		packet_count = description->packet_count;
		field_c0 = description->field_c;
		field_c4 = description->field_10;
	}
	return result;
}

HRESULT __stdcall c_stream::function_37d097(const s_stream_description *description)
{
	stream_settings = new c_stream_settings;
	HRESULT result = HRESULT_FROM_POINTER(stream_settings);
	if (SUCCEEDED(result))
		result = stream_settings->function_37d05e(description);
	if (SUCCEEDED(result))
	{
		hardware = new c_hardware_stream(device->processor, stream_settings);
		result = HRESULT_FROM_POINTER(hardware);
	}
	if (SUCCEEDED(result))
		result = hardware->function_37f478();
	if (SUCCEEDED(result))
		function_37be6c(hardware, stream_settings);
	return result;
}

HRESULT __stdcall function_37d141(s_device *device)
{
	return static_cast<c_device *>(device)->function_37cd15();
}

// ---- the device

HRESULT __stdcall c_device::function_37d159(const s_buffer_description *description, s_buffer **out, void *)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	c_buffer *buffer = new c_buffer(this);
	HRESULT result = HRESULT_FROM_POINTER(buffer);
	if (SUCCEEDED(result))
		result = buffer->function_37cf56(description);
	if (SUCCEEDED(result))
		*out = buffer;
	else if (buffer)
		buffer->release();
	return result;
}

HRESULT __stdcall c_device::function_37d1f5(const s_stream_description *description, c_stream_interface **out, void *)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	c_stream *stream = new c_stream(this);
	HRESULT result = HRESULT_FROM_POINTER(stream);
	if (SUCCEEDED(result))
		result = stream->function_37d097(description);
	if (SUCCEEDED(result))
		*out = stream;
	else if (stream)
		stream->release();
	return result;
}

HRESULT __stdcall c_device::function_37d286(float factor, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	settings->listener.values.distance_factor = factor;
	settings->listener.dirty |= 8;
	if (!(deferred & 1))
		function_37cd15();
	return 0;
}

HRESULT __stdcall c_device::function_37d2e5(float factor, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	settings->listener.values.doppler_factor = factor;
	settings->listener.dirty |= 0x20;
	if (!(deferred & 1))
		function_37cd15();
	return 0;
}

HRESULT __stdcall c_device::function_37d344(float factor, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	settings->listener.values.rolloff_factor = factor;
	settings->listener.dirty |= 0x10;
	if (!(deferred & 1))
		function_37cd15();
	return 0;
}

HRESULT __stdcall c_device::function_37d3a3(float front_x, float front_y, float front_z, float top_x, float top_y, float top_z, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	settings->listener.values.front.x = front_x;
	settings->listener.values.front.y = front_y;
	settings->listener.values.front.z = front_z;
	settings->listener.values.top.x = top_x;
	settings->listener.values.top.y = top_y;
	settings->listener.values.top.z = top_z;
	settings->listener.dirty |= 4;
	if (!(deferred & 1))
		function_37cd15();
	return 0;
}

HRESULT __stdcall c_device::function_37d430(float x, float y, float z, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	settings->listener.values.position.x = x;
	settings->listener.values.position.y = y;
	settings->listener.values.position.z = z;
	settings->listener.dirty |= 1;
	if (!(deferred & 1))
		function_37cd15();
	return 0;
}

HRESULT __stdcall function_37d4be(s_device *device, const s_buffer_description *description, s_buffer **out, void *outer)
{
	return static_cast<c_device *>(device)->function_37d159(description, out, outer);
}

HRESULT __stdcall function_37d4e2(s_device *device, const s_stream_description *description, c_stream_interface **out, void *outer)
{
	return static_cast<c_device *>(device)->function_37d1f5(description, out, outer);
}

HRESULT __stdcall function_37d506(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->function_37d286(factor, deferred);
}

HRESULT __stdcall function_37d52a(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->function_37d2e5(factor, deferred);
}

HRESULT __stdcall function_37d54e(s_device *device, float front_x, float front_y, float front_z, float top_x, float top_y, float top_z, dword deferred)
{
	return static_cast<c_device *>(device)->function_37d3a3(front_x, front_y, front_z, top_x, top_y, top_z, deferred);
}

HRESULT __stdcall function_37d598(s_device *device, float x, float y, float z, dword deferred)
{
	return static_cast<c_device *>(device)->function_37d430(x, y, z, deferred);
}

HRESULT __stdcall function_37d5cd(s_device *device, float factor, dword deferred)
{
	return static_cast<c_device *>(device)->function_37d344(factor, deferred);
}

// settings, processor, and four short buffers that play silence into all mix bins but the last
HRESULT __stdcall c_device::function_37d5f1()
{
	settings = new c_device_settings;
	HRESULT result = HRESULT_FROM_POINTER(settings);
	if (SUCCEEDED(result))
	{
		processor = new c_processor(settings);
		result = HRESULT_FROM_POINTER(processor);
	}
	if (SUCCEEDED(result))
		result = processor->function_37f298();
	if (SUCCEEDED(result))
	{
		s_buffer_description description;
		s_mixbin_volume entries[8];
		s_mixbins bins;
		memset(&description, 0, sizeof(description));
		memset(entries, 0, sizeof(entries));
		description.size = sizeof(description);
		description.format = &data_385784;
		description.mixbins = &bins;
		bins.count = 8;
		bins.entries = entries;
		noise_data = function_37d952(object_tag, 0x40, 1);
		result = HRESULT_FROM_POINTER(noise_data);
		if (SUCCEEDED(result))
		{
			for (dword i = 0; SUCCEEDED(result) && i < 4; i++)
			{
				for (dword j = 0; j < 8; j++)
					entries[j].mixbin = i * 8 + j;
				if (entries[7].mixbin == 31)
					bins.count--;
				result = function_37d159(&description, &noise[i], 0);
				if (SUCCEEDED(result))
					result = noise[i]->set_data(noise_data, 0x40);
				if (SUCCEEDED(result))
					result = noise[i]->play(0, 0, 1);
			}
		}
	}
	return result;
}

// the one device; the first call creates it
HRESULT __stdcall function_37d72a(c_device **out)
{
	HRESULT result = 0;
	if (data_387198)
		*out = SHARE(c_device, data_387198);
	else
	{
		c_device *device = new c_device;
		result = HRESULT_FROM_POINTER(device);
		if (SUCCEEDED(result))
			result = device->function_37d5f1();
		if (SUCCEEDED(result))
			*out = device;
		else if (device)
			device->release();
	}
	return result;
}

HRESULT __stdcall function_37d797(void *, s_device **out, void *)
{
	c_library_lock lock;
	c_device *device;
	HRESULT result = function_37d72a(&device);
	if (SUCCEEDED(result))
		*out = device;
	return result;
}

HRESULT __stdcall function_37d7de(const s_buffer_description *description, s_buffer **out)
{
	c_device *device = 0;
	c_library_lock lock;
	HRESULT result = function_37d72a(&device);
	if (SUCCEEDED(result))
		result = device->function_37d159(description, out, 0);
	if (device)
		device->release();
	return result;
}

HRESULT __stdcall function_37d835(const s_stream_description *description, c_stream_interface **out)
{
	c_device *device = 0;
	c_library_lock lock;
	HRESULT result = function_37d72a(&device);
	if (SUCCEEDED(result))
		result = device->function_37d1f5(description, out, 0);
	if (device)
		device->release();
	return result;
}
