// The sound library: methods of buffers and streams that take the library's lock, the functions the title calls,
// loading the effects image, effect parameters, mix bins and output of a voice, the 3-D parameters of a voice.
// @flags /O1 /Oi
#include "dsound_lib.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	double pow(double, double);
	double sin(double);
	double cos(double);
	double sinh(double);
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
#define INVALID_HANDLE ((void *)-1)

inline dword parameters_size() { return sizeof(((s_reverb_program *)0)->parameters); }

#pragma auto_inline(off)
// @symbol __CIpow 0x372d48
// @symbol __CIsinh 0x372d2c

long __stdcall function_379d54(float factor);
long __stdcall function_379f7a(dword rate);

extern dword data_386b14;

void __stdcall function_37b138(const s_reverb *reverb, s_reverb_program *program)
{
	c_reverb_converter converter;
	c_fpu_state state;
	if (data_386b14)
		converter.function_3833e9();
	converter.function_3838a4(reverb, program);
}

c_object *__stdcall function_37b16f(c_object *object)
{
	if (object)
		object->add_reference();
	return object;
}

// ---- buffers and streams under the lock

HRESULT __stdcall c_buffer::function_37b198(long volume)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a5d4(volume);
}

HRESULT __stdcall c_buffer::function_37b1e6(dword value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a616(value);
}

HRESULT __stdcall c_buffer::function_37b234(dword headroom)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a629(headroom);
}

HRESULT __stdcall c_buffer::function_37b282(const s_mixbins *volumes)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a64c(volumes);
}

HRESULT __stdcall c_buffer::function_37b2d0(dword value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a67a(value);
}

HRESULT __stdcall c_stream::function_37b31e(long pitch)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a5bb(pitch);
}

HRESULT __stdcall c_stream::function_37b370(long volume)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a5d4(volume);
}

HRESULT __stdcall c_stream::function_37b3c2(dword value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a5f0(value);
}

HRESULT __stdcall c_stream::function_37b414(dword value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a603(value);
}

HRESULT __stdcall c_stream::function_37b466(dword value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a616(value);
}

HRESULT __stdcall c_stream::function_37b4b8(dword headroom)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a629(headroom);
}

HRESULT __stdcall c_stream::function_37b50a(const s_mixbins *volumes)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a64c(volumes);
}

HRESULT __stdcall c_stream::function_37b55c(dword value)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37a67a(value);
}

// ---- what the title calls

HRESULT __stdcall function_37b5ae(s_device *device, s_stream_status *caps)
{
	return static_cast<c_device *>(device)->function_37a1d0(caps);
}

HRESULT __stdcall function_37b5ca(s_device *device, dword *configuration)
{
	return static_cast<c_device *>(device)->function_37a23c(configuration);
}

HRESULT __stdcall function_37b5e6(s_device *device, dword effect, dword offset, void *data, dword size)
{
	return static_cast<c_device *>(device)->function_37a34f(effect, offset, data, size);
}

HRESULT __stdcall function_37b60d(s_device *device, dword effect, dword offset, const void *data, dword size, dword flags)
{
	return static_cast<c_device *>(device)->function_37a2ed(effect, offset, data, size, flags);
}

HRESULT __stdcall function_37b637(s_device *device, dword mixbin, dword headroom)
{
	return static_cast<c_device *>(device)->function_37a3fe(mixbin, headroom);
}

HRESULT __stdcall function_37b657(s_device *device)
{
	return static_cast<c_device *>(device)->function_37a45d();
}

HRESULT __stdcall function_37b66f(s_buffer *buffer, long volume)
{
	return static_cast<c_buffer *>(buffer)->function_37b198(volume);
}

HRESULT __stdcall function_37b68b(s_buffer *buffer, dword value)
{
	return static_cast<c_buffer *>(buffer)->function_37b1e6(value);
}

HRESULT __stdcall function_37b6a7(s_buffer *buffer, dword headroom)
{
	return static_cast<c_buffer *>(buffer)->function_37b234(headroom);
}

HRESULT __stdcall function_37b6c3(s_buffer *buffer, const s_mixbins *volumes)
{
	return static_cast<c_buffer *>(buffer)->function_37b282(volumes);
}

HRESULT __stdcall function_37b6df(s_buffer *buffer, dword a, dword b, dword flags)
{
	return static_cast<c_buffer *>(buffer)->function_37a7df(a, b, flags);
}

HRESULT __stdcall function_37b703(s_buffer *buffer)
{
	return static_cast<c_buffer *>(buffer)->function_37a830();
}

HRESULT __stdcall function_37b71b(s_buffer *buffer, dword a, dword b, dword c)
{
	return static_cast<c_buffer *>(buffer)->function_37a87f(a, b, c);
}

HRESULT __stdcall function_37b73f(s_buffer *buffer, dword *value)
{
	return static_cast<c_buffer *>(buffer)->function_37a8d8(value);
}

HRESULT __stdcall function_37b75b(s_buffer *buffer, dword *status)
{
	return static_cast<c_buffer *>(buffer)->function_37a929(status);
}

HRESULT __stdcall function_37b777(s_buffer *buffer, dword *play, dword *write)
{
	return static_cast<c_buffer *>(buffer)->function_37a97a(play, write);
}

HRESULT __stdcall function_37b797(s_buffer *buffer, dword position)
{
	return static_cast<c_buffer *>(buffer)->function_37aab1(position);
}

HRESULT __stdcall function_37b7b3(s_buffer *buffer, dword offset, dword size, void **first, dword *first_size, void **second, dword *second_size, dword flags)
{
	return static_cast<c_buffer *>(buffer)->function_37a9cf(offset, size, first, first_size, second, second_size, flags);
}

HRESULT __stdcall function_37b7e3(s_buffer *buffer, dword value)
{
	return static_cast<c_buffer *>(buffer)->function_37b2d0(value);
}

HRESULT __stdcall function_37b7ff(c_stream_interface *stream, long volume)
{
	return static_cast<c_stream *>(stream)->function_37b370(volume);
}

HRESULT __stdcall function_37b804(c_stream_interface *stream, long pitch)
{
	return static_cast<c_stream *>(stream)->function_37b31e(pitch);
}

HRESULT __stdcall function_37b809(c_stream_interface *stream, dword value)
{
	return static_cast<c_stream *>(stream)->function_37b3c2(value);
}

HRESULT __stdcall function_37b80e(c_stream_interface *stream, dword value)
{
	return static_cast<c_stream *>(stream)->function_37b414(value);
}

HRESULT __stdcall function_37b813(c_stream_interface *stream, dword value)
{
	return static_cast<c_stream *>(stream)->function_37b466(value);
}

HRESULT __stdcall function_37b818(c_stream_interface *stream, dword headroom)
{
	return static_cast<c_stream *>(stream)->function_37b4b8(headroom);
}

HRESULT __stdcall function_37b81d(c_stream_interface *stream, const s_mixbins *volumes)
{
	return static_cast<c_stream *>(stream)->function_37b50a(volumes);
}

HRESULT __stdcall function_37b822(c_stream_interface *stream, dword value)
{
	return static_cast<c_stream *>(stream)->function_37ad9c(value);
}

HRESULT __stdcall function_37b827(c_stream_interface *stream, qword time, dword flags)
{
	return static_cast<c_stream *>(stream)->function_37aded(time, flags);
}

HRESULT __stdcall function_37b83f(c_stream_interface *stream, dword value)
{
	return static_cast<c_stream *>(stream)->function_37b55c(value);
}

void function_37b844()
{
	c_library_lock lock;
	if (data_387198)
		data_387198->function_37a4aa();
}

// reads the effects image from a section of the executable (flag 1) or from a file and hands it to the processor
HRESULT __stdcall function_37b86d(const char *name, const s_effect_map *map, dword flags, void **description)
{
	void *handle = 0;
	void *image = 0;
	HRESULT result = 0;
	dword size;
	c_library_lock lock;
	if (!data_387198)
		result = 0x88780032;
	if (SUCCEEDED(result))
	{
		if (flags & 1)
		{
			handle = XGetSectionHandleA(name);
			if (handle == INVALID_HANDLE)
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
			handle = CreateFileA(name, 0x80000000, 1, 0, 3, 0, 0);
			if (handle == INVALID_HANDLE)
				result = HRESULT_FROM_WIN32(GetLastError());
			if (SUCCEEDED(result))
			{
				size = GetFileSize(handle, 0);
				if (!size)
					result = HRESULT_FROM_WIN32(GetLastError());
			}
			if (SUCCEEDED(result))
			{
				image = function_37d952(data_tag, size, 0);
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
		result = data_387198->function_37a289(image, size, map, description);
	if (flags & 1)
	{
		if (handle && handle != INVALID_HANDLE)
			XFreeSectionByHandle(handle);
	}
	else
	{
		if (image)
			function_37d9ba(image);
		if (handle && handle != INVALID_HANDLE)
			CloseHandle(handle);
	}
	return result;
}

// ---- effect parameters

extern double data_385760;        // two pi

// a factor from -1 to 1 as a 24-bit fraction
static dword __stdcall function_379fc4(double value)
{
	if (value >= 1.0)
		return 0x7fffff;
	if (value <= -1.0)
		return 0x800000;
	if (value >= 0.0)
		return (dword)(value * 8388608.0) & 0xffffff;
	return 0xffffff - (dword)(value * -8388608.0);
}

// the five coefficients of a peaking filter as 24-bit fractions
static void __stdcall function_37a032(float frequency, float q, float gain, dword *out)
{
	double a = pow(10.0, gain * 0.025);
/*V*/	double angle = 2.0833333333333333e-05 * frequency * data_385760;
/*E*/	double alpha = sinh(1.0 / (q + q)) * sin(angle);
	double middle = cos(angle) * -2.0;
	double low = alpha / a;
	double scale = 0.5 / (low + 1.0);
	double high = alpha * a;
	out[0] = function_379fc4((high + 1.0) * scale);
	out[1] = function_379fc4(scale * middle);
	out[2] = function_379fc4((1.0 - high) * scale);
	out[3] = function_379fc4(-(scale * middle));
	out[4] = function_379fc4(-((1.0 - low) * scale));
}

struct s_filter { float gain, bandwidth, frequency; };

struct s_effect_description
{
	dword type;
	union
	{
		struct { float frequency, gain, q; } filter;
		struct { float volume, frequency_1, gain_1, q_1, frequency_2, gain_2, q_2; } filters;
		s_reverb_values reverb;
		byte data[1];
	};
};

struct s_effect_result { dword type; byte data[1]; };

// @symbol ?size@?1??function_37ba6f@@YGJKPBUs_effect_description@@PAUs_effect_result@@@Z@4KA 0x385768
HRESULT __stdcall function_37ba6f(dword effect, const s_effect_description *description, s_effect_result *out)
{
	HRESULT result = 0;
	static dword size = parameters_size();
	union
	{
		dword filter[5];
		struct { dword volume; dword filter_1[5]; dword filter_2[5]; } filters;
	};
	if (!data_387198)
		result = 0x88780032;
	else
	{
		switch (description->type)
		{
		case 12:
		{
			s_reverb_program program;
			s_reverb reverb;
			c_reverb_converter converter;
			if (FAILED(data_387198->function_37a34f(effect, 0, &program, 0x118)))
				break;
			reverb.values = description->reverb;
			converter.function_3838a4(&reverb, &program);
			program.flags |= 4;
			result = data_387198->function_37a2ed(effect, 0x10, &program.flags, 4, 1);
			if (SUCCEEDED(result))
				result = data_387198->function_37a2ed(effect, 0x118, program.parameters, size, 1);
			if (SUCCEEDED(result))
				result = data_387198->function_37a3ae();
			if (out)
			{
				out->type = description->type;
				memcpy(out->data, program.parameters, size);
			}
			break;
		}
		case 10:
		{
			function_37a032(description->filter.frequency, description->filter.q, description->filter.gain, filter);
			result = data_387198->function_37a2ed(effect, 0x1c, filter, sizeof(filter), 0);
			if (out)
			{
				out->type = description->type;
				memcpy(out->data, filter, sizeof(filter));
			}
			break;
		}
		case 4:
		{
			filters.volume = function_379fc4(description->filters.volume);
			function_37a032(description->filters.frequency_1, description->filters.q_1, description->filters.gain_1, filters.filter_1);
			function_37a032(description->filters.frequency_2, description->filters.q_2, description->filters.gain_2, filters.filter_2);
			result = data_387198->function_37a2ed(effect, 0x1c, &filters, sizeof(filters), 0);
			if (out)
			{
				out->type = description->type;
				memcpy(out->data, &filters, sizeof(filters));
			}
			break;
		}
		default:
			result = 0x88780032;
			break;
		}
	}
	return result;
}

// ---- mix bins and output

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

void c_voice_settings::function_37bd54(c_buffer *new_output)
{
	c_irql_lock lock;
	if (output)
	{
		if (output->buffer_settings->flags & 0x82000)
		{
			dword mixbin = output->buffer_settings->input_mixbin;
			byte kept[8];
			dword count = 0;
			for (dword i = 0; i < mixbin_count; i++)
				if (mixbin != mixbins[i])
					kept[count++] = mixbins[i];
			memcpy(mixbins, kept, sizeof(kept));
			mixbin_count = count;
		}
		output->release();
		output = 0;
	}
	output = SHARE(c_buffer, new_output);
	if (output && (output->buffer_settings->flags & 0x82000))
	{
		dword mixbin = output->buffer_settings->input_mixbin;
		mixbin_count = 0;
		function_37a500(mixbin);
		volumes[mixbin] = function_379d54(1.0f / format.channels);
	}
}

// ---- voices

c_voice::c_voice(c_device *in)
{
	LIST_INIT(entry);
	device = SHARE(c_device, in);
}

void __stdcall c_voice::function_37be6c(c_hardware_voice *in_voice, c_voice_settings *in_settings)
{
	voice = SHARE(c_hardware_voice, in_voice);
	settings = SHARE(c_voice_settings, in_settings);
	if (settings->flags & 0x10)
	{
		list_insert_before(&device->voices, &entry);
		if (((data_386b04 & 0xffff) == 2 || (data_386b04 & 0x10000)) && !(data_386b04 & 0x80000000))
		{
			settings->voice_3d->flags |= 1;
			settings->voice_3d->dirty |= 0x4000000;
		}
		if (settings->flags & 0x20000)
		{
			settings->voice_3d->flags |= 4;
			settings->voice_3d->dirty |= 0x4000000;
		}
	}
}

HRESULT __stdcall c_voice::function_37bf03(dword rate)
{
	if (!rate)
		rate = settings->format.rate;
	return function_37a5bb(function_379f7a(rate));
}

HRESULT __stdcall c_voice::function_37bf27(s_buffer *in)
{
	c_buffer *output = static_cast<c_buffer *>(in);
	HRESULT result = 0;
	if (output != settings->output)
	{
		if (settings->output)
			result = voice->function_3821c4();
		if (SUCCEEDED(result))
		{
			settings->function_37bd54(output);
			if (output)
				result = voice->function_3820b7();
		}
	}
	return result;
}

HRESULT __stdcall c_voice::function_37bf7b(const s_mixbins *mixbins)
{
	settings->function_37bc89(mixbins);
	return voice->function_381c23();
}

HRESULT __stdcall c_voice::function_37bf98(long volume, dword deferred)
{
	settings->voice_3d->values.cone_outside_volume = volume;
	settings->voice_3d->dirty |= 0x100000;
	if (!(deferred & 1))
		function_37a669();
	return 0;
}

HRESULT __stdcall c_voice::function_37bfcb(float distance, dword deferred)
{
	settings->voice_3d->values.max_distance = distance;
	settings->voice_3d->dirty |= 0x200000;
	if (!(deferred & 1))
		function_37a669();
	return 0;
}

HRESULT __stdcall c_voice::function_37bffe(float distance, dword deferred)
{
	settings->voice_3d->values.min_distance = distance;
	settings->voice_3d->dirty |= 0x200000;
	if (!(deferred & 1))
		function_37a669();
	return 0;
}

HRESULT __stdcall c_voice::function_37c031(float x, float y, float z, dword deferred)
{
	settings->voice_3d->values.position.x = x;
	settings->voice_3d->values.position.y = y;
	settings->voice_3d->values.position.z = z;
	settings->voice_3d->dirty |= 0x10000;
	if (!(deferred & 1))
		function_37a669();
	return 0;
}

HRESULT __stdcall c_voice::function_37c083(float factor, dword deferred)
{
	settings->voice_3d->values.doppler_factor = factor;
	settings->voice_3d->dirty |= 0x2000000;
	if (!(deferred & 1))
		function_37a669();
	return 0;
}

HRESULT __stdcall c_voice::function_37c0b6(float factor, dword deferred)
{
	settings->voice_3d->values.rolloff_factor = factor;
	settings->voice_3d->dirty |= 0x1000000;
	if (!(deferred & 1))
		function_37a669();
	return 0;
}

HRESULT __stdcall c_voice::function_37c0e9(const s_voice_reverb_values *reverb, dword deferred)
{
	settings->voice_3d->reverb.values.field_0 = reverb->field_0;
	settings->voice_3d->reverb.values.field_4 = reverb->field_4;
	settings->voice_3d->reverb.values.field_8 = reverb->field_8;
	settings->voice_3d->reverb.values.field_c = reverb->field_c;
	settings->voice_3d->reverb.values.field_10 = reverb->field_10;
	settings->voice_3d->reverb.values.field_14 = reverb->field_14;
	settings->voice_3d->reverb.values.field_18 = reverb->field_18;
	settings->voice_3d->reverb.values.field_1c = reverb->field_1c;
	settings->voice_3d->reverb.values.field_20 = reverb->field_20;
	settings->voice_3d->reverb.dirty |= 0x7f0000;
	if (!(deferred & 1))
		function_37a669();
	return 0;
}

void c_buffer_settings::function_37c1b3(dword start, dword length)
{
	play_start = start;
	play_length = length;
	loop_start = 0;
	loop_length = length;
}

c_buffer::c_buffer(c_device *device) : c_voice(device)
{
}

HRESULT __stdcall c_buffer::function_37c225(dword rate)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37bf03(rate);
}

HRESULT __stdcall c_buffer::function_37c273(const s_mixbins *mixbins)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37bf7b(mixbins);
}

HRESULT __stdcall c_buffer::function_37c2c1(long volume, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37bf98(volume, deferred);
}

HRESULT __stdcall c_buffer::function_37c313(float distance, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37bfcb(distance, deferred);
}

HRESULT __stdcall c_buffer::function_37c369(float distance, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37bffe(distance, deferred);
}

HRESULT __stdcall c_buffer::function_37c3bf(float x, float y, float z, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37c031(x, y, z, deferred);
}

HRESULT __stdcall c_buffer::function_37c426(float factor, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37c083(factor, deferred);
}

HRESULT __stdcall c_buffer::function_37c47c(float factor, dword deferred)
{
	c_library_lock lock;
	if (data_386b0c)
		return 0x80004005;
	return function_37c0b6(factor, deferred);
}
