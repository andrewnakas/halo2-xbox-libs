// The sound library: locks, reference counts, unit conversion, the calls into the 3-D sound functions the title registered,
// and the methods of the device, of buffers and of streams that take the library's lock.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C" void *memcpy(void *, const void *, unsigned int);
extern "C" double log10(double);

// ---- lists, memory, locks

void __stdcall function_379c60(s_list *entry)
{
	if (entry->next != entry)
	{
		entry->next->prev = entry->prev;
		entry->prev->next = entry->next;
		entry->next = entry->prev = entry;
	}
}

void *__cdecl operator new(unsigned int size)
{
	return function_37d952(object_tag, size, 1);
}

// @retail 0x4112dc
dword __stdcall c_object::release()
{
	if (references > 0 && --references == 0)
	{
		destroy();
		return 0;
	}
	return references;
}

void __stdcall c_object::destroy()
{
	references = 0;
	delete this;
}

// ---- units

long __stdcall function_379d4b(float value)
{
	__asm cvttss2si eax, value
}

// a factor from 0 to 1 in hundredths of a decibel
long __stdcall function_379d54(float factor)
{
	if (factor <= 0.0f)
		return -10000;
	if (factor >= 1.0f)
		return 0;
	return function_379d4b((float)log10(factor) * 2000.0f);
}

// ---- the registered 3-D functions

typedef void (__stdcall *angles_function)(dword mode, const s_vector *, const s_vector *, const s_vector *, const s_vector *, float, float *, float *);
typedef void (__stdcall *distance_function)(float, float, float, const float *, dword, float, dword, long *);
typedef void (__stdcall *cone_function)(dword, dword, long, float, long *);
typedef void (__stdcall *pan_function)(float, float, float, float, dword, long *, long *);
typedef void (__stdcall *filter_function)(float, float, long *, long *);
typedef void (__stdcall *doppler_function)(float, float, float, long *);
extern angles_function data_3871cc;
extern distance_function data_3871d8;
extern cone_function data_3871dc;
extern pan_function data_3871e0;
extern filter_function data_3871e4;
extern doppler_function data_3871e8;

void __stdcall function_379da1(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset, float distance, float *azimuth, float *elevation)
{
	data_3871cc(mode, front, top, right, offset, distance, azimuth, elevation);
}

void __stdcall function_379dca(float rolloff, float min_distance, float max_distance, const float *points, dword count, float distance, dword flag, long *volume)
{
	data_3871d8(rolloff, min_distance, max_distance, points, count, distance, flag, volume);
}

void __stdcall function_379e01(dword inside, dword outside, long outside_volume, float angle, long *volume)
{
	data_3871dc(inside, outside, outside_volume, angle, volume);
}

void __stdcall function_379e21(float factor, float distance, float azimuth, float elevation, dword flag, long *front, long *rear)
{
	data_3871e0(factor, distance, azimuth, elevation, flag, front, rear);
}

void __stdcall function_379e55(float azimuth, float elevation, long *a, long *b)
{
	data_3871e4(azimuth, elevation, a, b);
}

void __stdcall function_379e77(float distance_factor, float doppler_factor, float speed, long *pitch)
{
	data_3871e8(distance_factor, doppler_factor, speed, pitch);
}

// ---- the library's lock

long function_379e9e()
{
	if (current_irql() != 0)
		return 0;
	RtlEnterCriticalSection(&data_386b18);
	return 1;
}

HRESULT c_processor::function_379ebc(void *image, dword size, void **description)
{
	HRESULT result = effects->function_37e496(image, size, description);
	if (SUCCEEDED(result))
		flags |= 1;
	else
		flags &= ~1;
	return result;
}

dword c_hardware_stream::function_379eeb()
{
	return (settings->block_size() * 32 > settings->format.field_8 ? settings->block_size() * 32 : settings->format.field_8) * 2;
}

dword __stdcall function_379f2a(s_device *device)
{
	return static_cast<c_device *>(device)->release();
}

HRESULT __stdcall function_379f40(void *, void *, void *, void *, void *)
{
	return 0;
}

dword __stdcall function_379f45(s_buffer *buffer)
{
	return static_cast<c_buffer *>(buffer)->release();
}

void function_37e126();

void function_379f5b()
{
	c_library_lock lock;
	function_37e126();
}

long __stdcall function_3801df(float ratio);

// the pitch of a sample rate; 48000 per second is 0
long __stdcall function_379f7a(dword rate)
{
	c_fpu_state state;
	if (rate == 48000)
		return 0;
	return function_3801df(rate * 2.0833333e-05f);
}

// ---- the device

void c_device_settings::function_37a110(const s_effect_map *map)
{
	if (map)
		effect_map = *map;
	else
		memset(&effect_map, -1, sizeof(effect_map));
}

c_device::c_device() : c_object(2)
{
	data_387198 = this;
	LIST_INIT(voices);
}

// @retail 0x41058f
dword __stdcall c_device::add_reference()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return c_object::add_reference();
}

c_device::~c_device()
{
	data_387198 = 0;
	RELEASE(processor);
	RELEASE(settings);
}

extern dword data_386ae0, data_386ae4, data_386af0, data_386af4, data_386af8;

HRESULT __stdcall c_device::function_37a1d0(s_stream_status *caps)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	caps->field_0 = data_386af0;
	caps->field_4 = data_386af4;
	caps->field_8 = data_386af8;
	caps->field_c = data_386ae0 + data_386ae4;
	return 0;
}

HRESULT __stdcall c_device::function_37a23c(dword *configuration)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	*configuration = data_386b04 & 0x7fffffff;
	return 0;
}

HRESULT __stdcall c_device::function_37a289(void *image, dword size, const s_effect_map *map, void **description)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	settings->function_37a110(map);
	return processor->function_379ebc(image, size, description);
}

HRESULT __stdcall c_device::function_37a2ed(dword effect, dword offset, const void *data, dword size, dword flags)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return processor->effects->function_37e52f(effect, offset, data, size, flags);
}

HRESULT __stdcall c_device::function_37a34f(dword effect, dword offset, void *data, dword size)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return processor->effects->function_37e5d8(effect, offset, data, size);
}

HRESULT __stdcall c_device::function_37a3ae()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	processor->effects->function_37e3c5(0, 0);
	return 0;
}

HRESULT __stdcall c_device::function_37a3fe(dword mixbin, dword headroom)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	settings->headroom[mixbin] = (byte)headroom;
	return processor->function_37ecca(mixbin);
}

HRESULT __stdcall c_device::function_37a45d()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return processor->function_37ed47();
}

void __stdcall c_device::function_37a4aa()
{
	c_library_lock lock;
	if (data_386b0c)
		return;
	processor->function_37ebeb();
}

// ---- voices

void c_voice_settings::function_37a4db(const s_mixbins *in)
{
	for (dword i = 0; i < in->count; i++)
		volumes[in->entries[i].mixbin] = in->entries[i].volume;
}

// sends every channel that is left without a mix bin to this one
void c_voice_settings::function_37a500(dword mixbin)
{
	dword used = 0;
	c_irql_lock lock;
	for (dword i = 0; i < mixbin_count; i++)
		if (mixbin == mixbins[i])
			used++;
	if (used < format.channels)
	{
		dword missing = format.channels - used;
		if (mixbin_count + missing > 8)
			mixbin_count = 8 - missing;
		while (missing--)
			mixbins[mixbin_count++] = (byte)mixbin;
	}
}

c_voice::~c_voice()
{
	function_379c60(&entry);
	RELEASE(voice);
	RELEASE(settings);
	RELEASE(device);
}

HRESULT __stdcall c_voice::function_37a5bb(long pitch)
{
	settings->pitch = pitch;
	return voice->function_381d7c();
}

HRESULT __stdcall c_voice::function_37a5d4(long volume)
{
	settings->volume = volume - settings->headroom;
	return voice->function_381ce4();
}

HRESULT __stdcall c_voice::function_37a5f0(dword value)
{
	return voice->function_38144f(value);
}

HRESULT __stdcall c_voice::function_37a603(dword value)
{
	return voice->function_38157e(value);
}

HRESULT __stdcall c_voice::function_37a616(dword value)
{
	return voice->function_381710(value);
}

HRESULT __stdcall c_voice::function_37a629(dword headroom)
{
	c_voice_settings *s = settings;
	long old = s->headroom;
	s->headroom = headroom;
	s->volume += old - headroom;
	return voice->function_381ce4();
}

HRESULT __stdcall c_voice::function_37a64c(const s_mixbins *volumes)
{
	settings->function_37a4db(volumes);
	return voice->function_381ce4();
}

HRESULT __stdcall c_voice::function_37a669()
{
	voice->function_382032();
	return 0;
}

HRESULT __stdcall c_voice::function_37a67a(dword value)
{
	return voice->function_3818e5(value);
}

// ---- buffers

// keeps a copy of the positions, sorted
HRESULT c_buffer_settings::function_37a68d(dword count, const s_segment *in)
{
	HRESULT result = 0;
	dword i = 0;
	if (segments)
	{
		function_37d9ba(segments);
		segments = 0;
	}
	segment_count = count;
	if (count)
	{
		dword size = count * sizeof(s_segment);
		segments = (s_segment *)function_37d952(data_tag, size, 0);
		result = HRESULT_FROM_POINTER(segments);
		if (SUCCEEDED(result))
		{
			memcpy(segments, in, size);
			while (i < segment_count - 1)
			{
				if (segments[i].position > segments[i + 1].position)
				{
					s_segment segment = segments[i];
					segments[i] = segments[i + 1];
					segments[i + 1] = segment;
					i = 0;
				}
				else
					i++;
			}
		}
	}
	return result;
}

c_buffer::~c_buffer()
{
	RELEASE(hardware);
	RELEASE(buffer_settings);
}

dword __stdcall c_buffer::release()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return c_voice::release();
}

HRESULT __stdcall c_buffer::function_37a7df(dword, dword, dword flags)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_382d22(flags);
}

HRESULT __stdcall c_buffer::function_37a830()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_382dd2(0);
}

HRESULT __stdcall c_buffer::function_37a87f(dword a, dword b, dword c)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_38303b(a, b, c);
}

HRESULT __stdcall c_buffer::function_37a8d8(dword *value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_382863(value);
}

HRESULT __stdcall c_buffer::function_37a929(dword *status)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_3828d6(status);
}

HRESULT __stdcall c_buffer::function_37a97a(dword *play, dword *write)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_382918(play, write);
}

// the one or two parts of the ring that a write of `size` bytes at `offset` covers
HRESULT __stdcall c_buffer::function_37a9cf(dword offset, dword size, void **first, dword *first_size, void **second, dword *second_size, dword flags)
{
	HRESULT result = 0;
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	if (flags & 1)
		result = function_37a97a(0, &offset);
	if (SUCCEEDED(result))
	{
		dword total = (flags & 2) ? buffer_settings->size : size;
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

HRESULT __stdcall c_buffer::function_37aab1(dword position)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_382e62(position);
}

// ---- streams

c_stream::~c_stream()
{
	RELEASE(hardware);
	RELEASE(stream_settings);
}

dword __stdcall c_stream::add_reference()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return c_voice::add_reference();
}

dword __stdcall c_stream::release()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return c_voice::release();
}

HRESULT __stdcall c_stream::function_37abd5(s_stream_status *info)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	info->field_0 = 5;
	info->field_c = hardware->function_379eeb();
	info->field_4 = stream_settings->format.field_8;
	info->field_8 = 0;
	return 0;
}

HRESULT __stdcall c_stream::function_37ac3c()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_37fb0e();
}

HRESULT __stdcall c_stream::function_37ac89()
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	hardware->function_37fbfe(0);
	return 0;
}

HRESULT __stdcall c_stream::function_37acd4(dword *status)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_37f591(status);
}

HRESULT __stdcall c_stream::function_37ad25(const void *packet, const void *)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	dword status;
	HRESULT result = hardware->function_37f591(&status);
	if (SUCCEEDED(result) && !(status & 1))
		result = 0x88780032;
	if (SUCCEEDED(result))
		result = hardware->function_37ffa6(packet);
	return result;
}

HRESULT __stdcall c_stream::function_37ad9c(dword value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return hardware->function_380074(value);
}

HRESULT __stdcall c_stream::function_37aded(qword time, dword flags)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	HRESULT result;
	if (flags)
		result = hardware->function_37f9d0(time, flags);
	else
	{
		hardware->function_37fbfe(0);
		result = 0;
	}
	return result;
}

// ---- placing a voice in space

void __stdcall function_38368b(float distance, float room_rolloff, float hf_reference, const s_voice_reverb *reverb, long *a, long *b, long *c, long *d);

// works out what changed since the last call and notes it in *out
void __stdcall function_37ae57(const s_listener *listener, const s_voice_3d *voice, const s_reverb *reverb, const s_voice_reverb *voice_reverb, s_voice_3d_result *out)
{
	c_fpu_state state;
	s_voice_3d_result now;
	dword changed = listener->dirty | voice->dirty;
	if (changed & 0x400000)
		changed |= 0xffff0000;

	if (changed & 0x15200010)
	{
		if (voice->values.mode != 2)
			function_379dca(listener->values.rolloff_factor * voice->values.rolloff_factor, voice->values.min_distance, voice->values.max_distance,
				voice->rolloff_points, voice->rolloff_count, voice->distance, (voice->flags >> 2) & 1, &now.distance_volume);
		else
			now.distance_volume = 0;
		if (now.distance_volume != out->distance_volume)
		{
			out->dirty |= 1;
			out->distance_volume = now.distance_volume;
		}
	}
	if (changed & 0x40140000)
	{
		if (voice->values.mode != 2)
			function_379e01(voice->values.inside_cone, voice->values.outside_cone, voice->values.cone_outside_volume, voice->cone_angle, &now.cone_volume);
		else
			now.cone_volume = 0;
		if (now.cone_volume != out->cone_volume)
		{
			out->dirty |= 2;
			out->cone_volume = now.cone_volume;
		}
	}
	if (changed & 0x34800008)
	{
		if (voice->values.mode != 2)
			function_379e21(listener->values.distance_factor * voice->values.distance_factor, voice->distance, voice->azimuth, voice->elevation,
				voice->flags & 1, &now.front_volume, &now.rear_volume);
		else
		{
			now.front_volume = 0;
			now.rear_volume = 0;
		}
		if (now.front_volume != out->front_volume || now.rear_volume != out->rear_volume)
		{
			out->dirty |= 4;
			out->front_volume = now.front_volume;
			out->rear_volume = now.rear_volume;
		}
	}
	if (changed & 0x24000000)
	{
		if (voice->values.mode != 2 && (voice->flags & 2))
			function_379e55(voice->azimuth, voice->elevation, &now.field_14, &now.field_18);
		else
		{
			now.field_14 = 0;
			now.field_18 = 0;
		}
		if (now.field_14 != out->field_14 || now.field_18 != out->field_18)
		{
			out->dirty |= 8;
			out->field_14 = now.field_14;
			out->field_18 = now.field_18;
		}
	}
	if (changed & 0x82800028)
	{
		if (voice->values.mode != 2)
			function_379e77(listener->values.distance_factor * voice->values.distance_factor, listener->values.doppler_factor * voice->values.doppler_factor,
				voice->field_6c, &now.doppler_pitch);
		else
			now.doppler_pitch = 0;
		if (now.doppler_pitch != out->doppler_pitch)
		{
			out->dirty |= 0x20;
			out->doppler_pitch = now.doppler_pitch;
		}
	}
	if (changed & 0x20000000)
	{
		if (voice->values.mode != 2)
		{
			now.azimuth = voice->azimuth;
			now.elevation = voice->elevation;
		}
		else
		{
			now.azimuth = 0;
			now.elevation = 0;
		}
		if (now.azimuth != out->azimuth || now.elevation != out->elevation)
		{
			out->dirty |= 0x40;
			out->azimuth = now.azimuth;
			out->elevation = now.elevation;
		}
	}
	if (reverb && voice_reverb && ((changed & 0x14000000) || ((reverb->dirty | voice_reverb->dirty) & 0x7f0804)))
	{
		if (voice->values.mode != 2)
		{
			function_38368b(voice->distance, reverb->values.field_8, reverb->values.field_2c, voice_reverb, &now.field_1c, &now.field_20, &now.field_30, &now.field_34);
			if (voice->flags & 2)
				now.field_34 = now.field_30;
		}
		else
		{
			now.field_1c = 0;
			now.field_20 = 0;
			now.field_30 = 0;
			now.field_34 = 0;
		}
		if (now.field_1c != out->field_1c || now.field_20 != out->field_20)
		{
			out->dirty |= 0x10;
			out->field_1c = now.field_1c;
			out->field_20 = now.field_20;
		}
		if (now.field_30 != out->field_30 || now.field_34 != out->field_34)
		{
			out->dirty |= 0x80;
			out->field_30 = now.field_30;
			out->field_34 = now.field_34;
		}
	}
}
