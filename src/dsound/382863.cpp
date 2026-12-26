// The sound library: the hardware side of a buffer, and the conversion of the public reverb parameters into those of the
// reverb program that runs on the audio processor.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	double cos(double);
	double sqrt(double);
	double log10(double);
}
#pragma intrinsic(cos, sqrt, log10)

long __stdcall function_379d4b(float value)
{
	__asm cvttss2si eax, value
}

// ---- the hardware side of a buffer

HRESULT c_hardware_buffer::function_382863(dword *in)
{
	dword mode = (dword)in;
	HRESULT result;
	c_irql_lock lock;
	if ((flags & 3) == 3)
	{
		if (mode == 0)
			return function_3811fa(flags & ~0x44);
		if (mode == 1)
			return function_3811fa(flags & ~0x40 | 4);
		if (mode == 2)
			return function_3811fa(flags & ~4 | 0x40);
		return 0x80004005;
	}
	return mode;
}

HRESULT c_hardware_buffer::function_3828d6(dword *status)
{
	dword state = flags;
	if ((state & 3) == 3)
	{
		if (state & 0x444)
			*status = 2;
		else
			*status = 1;
		if (state & 0x200)
			*status |= 4;
	}
	else
		*status = (state & 0x8001) == 0x8001;
	return 0;
}

HRESULT c_hardware_buffer::function_382918(dword *play, dword *write)
{
	c_irql_lock lock;
	if ((flags & 3) == 3)
	{
		dword now = function_38185a();
		if (play)
			*play = now;
		if (write)
		{
			dword ahead = function_37f43e(0x20);
			if (ahead < settings->format.field_8)
				ahead = settings->format.field_8;
			*write = now + ahead;
			if ((flags & 0x200) && now >= settings->loop_start && now < settings->loop_start + settings->loop_length)
			{
				*write %= settings->loop_length;
				*write += settings->loop_start;
			}
			else
				*write %= settings->size;
		}
	}
	else
	{
		if (play)
			*play = position;
		if (write)
			*write = position;
	}
	return 0;
}

dword c_hardware_buffer::poll()
{
	dword result = notifier.function_37f407(3);
	if (result)
	{
		notifier.entries[3].state = 0x80;
		function_381ef8(0);
		if (settings->flags & 0x40000)
			start_timer(1, 0, 0);
	}
	return result;
}

// passes the segments up to a position
void c_hardware_buffer::function_382a3e(dword to, dword signal)
{
	while (segment < settings->segment_count)
	{
		s_segment *next = &settings->segments[segment];
		if (next->position == -1 || next->position >= to)
			break;
		if (signal)
			NtSetEvent((HANDLE)next->value, 0);
		segment++;
	}
	last_position = to;
}

// the segments at the end that wait for the stop
void c_hardware_buffer::function_382a9f()
{
	for (dword i = settings->segment_count; i > 0; i--)
	{
		s_segment *next = &settings->segments[i];
		if (next[-1].position != -1)
			break;
		NtSetEvent((HANDLE)next[-1].value, 0);
	}
}

long c_hardware_buffer::start_timer(dword index, qword time, dword value)
{
	s_voice_timer *timer = &timers[index];
	timer->time = time;
	timer->value = value;
	return processor->function_37f245(timer);
}

void c_hardware_buffer::stop_timer(dword index)
{
	processor->function_37f068(&timers[index]);
}

c_hardware_buffer::c_hardware_buffer(c_processor *processor, c_buffer_settings *in) : c_hardware_voice(processor, in)
{
	settings = SHARE(c_buffer_settings, in);
	for (dword i = 0; i < 6; i++)
	{
		timers[i].index = i;
		LIST_INIT(timers[i].entry);
		timers[i].voice = this;
	}
	timers[0].flags |= 5;
	timers[1].flags |= 5;
	timers[2].flags |= 5;
}

HRESULT c_hardware_buffer::function_382b7e()
{
	HRESULT result = 0;
	if (!(flags & 0x100))
	{
		function_3808be(&flags, 0x100);
		pages = processor->pages.function_3806be(settings->data, settings->size);
		if (!pages)
			result = 0x8007000e;
		else
			function_3824ee(settings->play_start);
		if (FAILED(result))
			function_382560();
	}
	return result;
}

void c_hardware_buffer::function_382be3()
{
	if (!(flags & 0x100))
	{
		function_3808be(&flags, 0x100);
		dword bytes = function_37f43e(0x20);
		settings->function_37c8ab((byte *)data_387280[11].address + (settings->input_mixbin - 11) * bytes, bytes);
		function_3824ee(settings->play_start);
	}
}

void c_hardware_buffer::function_382c35()
{
	if (settings->segment_count)
	{
		dword start, end, now;
		if (field_14 & 0x2000000)
		{
			start = settings->loop_start;
			end = settings->loop_length + start;
		}
		else
		{
			end = settings->play_length;
			start = 0;
		}
		function_382918(&now, 0);
		if (now > last_position || last_position > end)
			function_382a3e(now, 1);
		else if (now < last_position)
		{
			function_382a3e(end, 1);
			segment = 0;
			function_382a3e(start, 0);
			function_382a3e(now, 1);
		}
		if (!(flags & 0x8002))
		{
			stop_timer(2);
			function_382a9f();
		}
	}
}

HRESULT c_hardware_buffer::function_382cd4()
{
	HRESULT result = function_381aa9();
	if (SUCCEEDED(result) && !(settings->flags & 0x2000))
	{
		if (settings->flags & 0x180000)
			function_382be3();
		else if (settings->data && settings->size)
			result = function_382b7e();
	}
	return result;
}

HRESULT c_hardware_buffer::function_382d22(dword play_flags)
{
	if (settings->flags & 0x182000)
		play_flags = 1;
	HRESULT result = function_382cd4();
	if (SUCCEEDED(result) && (play_flags & 4) && !(flags & 0x42))
		result = function_3811fa(0x40);
	if (SUCCEEDED(result))
	{
		if (settings->flags & 0x2000)
			function_382303();
		else
		{
			dword start = (play_flags & 2) || (flags & 0x446) ? 0 : position;
			position = 0;
			if (start)
				function_3826e4(start, play_flags);
			else
				function_3825a3(play_flags);
			if (settings->segment_count)
				start_timer(2, 0, 0);
		}
	}
	return result;
}

HRESULT c_hardware_buffer::function_382dd2(dword stop_flags)
{
	HRESULT result = 0;
	if ((flags & 3) == 3)
	{
		if (stop_flags & 1)
		{
			if ((stop_flags & 2) && (flags & 0x203) == 0x203)
				result = function_382d22(0);
			if (SUCCEEDED(result))
				function_381122();
		}
		else
		{
			if (!(settings->flags & 0x182000))
				function_382918(&position, 0);
			function_381ef8(0);
			function_382c35();
			if (settings->flags & 0x40000)
				start_timer(1, 0, 0);
		}
	}
	return result;
}

HRESULT c_hardware_buffer::function_382e62(dword to)
{
	HRESULT result = 0;
	c_irql_level level;
	if ((flags & 3) == 3)
	{
		volatile dword *state = &data_3872b0[voices[voice_count - 1]].field_00[21];
		while (*state & 0x100000) {}
		if ((flags & 0x203) == 0x203 && to >= settings->loop_start + settings->loop_length)
			result = function_382d22(0);
		if (SUCCEEDED(result))
		{
			dword sample = function_37f425(to);
			level.function_379c90();
			while (APU(0x20010) >> 2 < voice_count * 4u) {}
			for (dword i = 0; i < voice_count; i++)
			{
				APU(0x202f8) = voices[i];
				APU(0x202fc) = 1;
				APU(0x203d8) = sample;
				APU(0x202fc) = 0;
			}
			level.function_379cb2();
		}
	}
	else
		position = to;
	function_382c35();
	return result;
}

HRESULT c_hardware_buffer::function_382f58()
{
	HRESULT result = c_hardware_voice::function_380900(0);
	if (SUCCEEDED(result) && !(settings->flags & 0x40000))
		result = function_382cd4();
	return result;
}

HRESULT c_hardware_buffer::function_382f7c()
{
	HRESULT result = 0;
	position = 0;
	if (!(settings->flags & 0x40000))
		result = function_382cd4();
	return result;
}

void c_hardware_buffer::function_382f96()
{
	function_382dd2(0);
	function_381e0e();
	for (dword i = 0; i < 6; i++)
		if (timers[i].flags & 1)
			stop_timer(i);
	function_382560();
	function_3824ea(&flags, 0x3111);
	function_380a5e();
}

HRESULT c_hardware_buffer::set_format()
{
	HRESULT result;
	long active = flags & 1;
	if (active)
	{
		result = function_382dd2(0);
		if (FAILED(result))
			return result;
		function_381e0e();
		if ((byte)((settings->format.channels - 1 >> 1) + 1) != voice_count)
			function_382f96();
	}
	result = c_hardware_voice::set_format();
	if (SUCCEEDED(result) && active)
		result = function_382cd4();
	return result;
}

HRESULT c_hardware_buffer::function_38303b(qword time, dword stop_flags)
{
	HRESULT result = 0;
	if (!time || !start_timer(4, time, stop_flags))
		result = function_382dd2(stop_flags);
	return result;
}

void c_hardware_buffer::function_383074()
{
	if (flags & 1)
	{
		if (!(flags & 0x8002))
			function_382f96();
	}
	else
		stop_timer(1);
}

c_hardware_buffer::~c_hardware_buffer()
{
	function_382f96();
	for (dword i = 0; i < 6; i++)
		stop_timer(i);
	RELEASE(settings);
}

HRESULT c_hardware_buffer::function_3830cc(long data)
{
	if (!data && (settings->flags & 0x40000))
		function_382f96();
	else
		function_382560();
	position = 0;
	return 0;
}

void c_hardware_buffer::handle(dword message, dword value)
{
	switch (message)
	{
	case 0:
		function_3811a6();
		break;
	case 1:
		function_383074();
		break;
	case 2:
		function_382c35();
		break;
	case 3:
		function_382d22(value);
		break;
	case 4:
		function_382dd2(value);
		break;
	case 5:
		function_382863((dword *)value);
		break;
	}
}

// ---- the reverb

struct s_comb { float volume, base, delay, line, slope; };
const float data_3869e0 = 8388608.0f;
const float data_3869e4 = 65536.0f;
extern s_comb data_3869e8[4];
extern float data_386a38[4][2];
extern float data_386a68[2][4];

// hundredths of a decibel as a factor
float __stdcall function_383167(long volume)
{
	float exponent = volume * 0.0005f;
	float base = 3.3219280948873626f;
	float one = 1.0f;
	float whole;
	float result;
	float rest;
	__asm
	{
		fld base
		fmul exponent
		frndint
		fst whole
		fwait
		fld1
		fscale
		fxch st(1)
		fstp rest
		fld base
		fmul exponent
		fsub whole
		f2xm1
		fadd one
		fmulp st(1), st
		fstp result
		fwait
	}
	return result;
}

void c_reverb_converter::function_3831b5(float time)
{
	float factor = time < 2.5f ? (time - 0.8f) * 0.588235259f : 1.0f;
	for (long i = 0; i < 4; i++)
		for (long j = 0; j < 2; j++)
			(&program->pairs[i].first)[j] = function_379d4b(factor * data_386a68[j][i] * 24000.0f);
	program->field_160 = function_379d4b(factor * 24000.0f);
}

void c_reverb_converter::function_383243(float volume)
{
	for (long i = 0; i < 4; i++)
		program->field_18c[i] = function_379d4b(volume * data_3869e8[i].volume * data_3869e4);
}

void c_reverb_converter::function_38327c(float seconds)
{
	program->taps[0] = function_379d4b(seconds * 24000.0f);
}

void c_reverb_converter::function_38329a(float volume)
{
	float factor = volume * data_3869e4;
	program->field_19c = function_379d4b(factor);
	program->field_1a0 = function_379d4b(factor);
}

void c_reverb_converter::function_3832d2(float seconds)
{
	long i;
	program->tap = function_379d4b(seconds * 24000.0f);
	for (i = 0; i < 4; i++)
		program->taps[i + 1] = function_379d4b(program->tap * data_3869e8[i].delay);
	for (i = 0; i < 4; i++)
		program->field_150[i] = function_379d4b((seconds * data_3869e8[i].slope + data_3869e8[i].line) * 24000.0f);
}

void c_reverb_converter::function_38336c(float diffusion)
{
	for (long i = 0; i < 4; i++)
		for (long j = 0; j < 2; j++)
			program->signs[i][j] = function_379d4b(diffusion * data_386a38[i][j] * data_3869e0);
	program->field_188 = function_379d4b(diffusion * 1677721.625f);
	program->field_184 = function_379d4b((1.0f - diffusion) * data_3869e0);
}

void c_reverb_converter::function_3833e9()
{
	dword i;
	for (i = 0; i < 14; i++)
	{
		program->lines[i].end--;
		program->lines[i].end >>= 2;
		program->lines[i].end++;
	}
	program->field_1a4 = 4;
	for (i = 0; i < 10; i++)
		program->filters[i].field_0 = 0;
}

// the two coefficients of a low-pass filter with a volume at 0 Hz and one at a given frequency
void c_reverb_converter::function_383436(long volume, long high_volume, float frequency, float rate, float *a, float *b)
{
	double angle = frequency / rate * 6.283185482f;
	if (volume <= -10000)
	{
		*a = 0.0f;
		*b = 0.0f;
	}
	else if (volume == 0 && high_volume == 0)
	{
		*a = 0.0f;
		*b = 1.0f;
	}
	else if (high_volume == 0)
	{
		*a = 0.0f;
		*b = function_383167(volume);
	}
	else
	{
		double gain = function_383167(volume);
		double high = function_383167(high_volume * 2);
		double c = cos(angle);
		double pole = (1.0 - c * high - sqrt(2.0 * ((1.0 - c) * high) - (1.0 - c * c) * high * high)) / (1.0 - high);
		*a = (float)pole;
		*b = (float)((1.0 - pole) * gain);
	}
}

long __stdcall function_3834f3(long volume, long high_volume, float frequency, float rate)
{
	long result = 0;
	if (volume > -10000 && *(volatile long *)&high_volume != 0)
	{
		double c = cos(frequency / rate * 6.283185482f);
		double high = function_383167(high_volume * 2);
		float pole = (float)((1.0 - c * high - sqrt(2.0 * ((1.0 - c) * high) - (1.0 - c * c) * high * high)) / (1.0 - high));
		if (pole >= 1.0f)
			result = 0xffff;
		else
			result = function_379d4b(pole * data_3869e4);
	}
	return result;
}

void c_reverb_converter::function_38357f(long volume, float frequency)
{
	float a, b;
	function_383436(0, volume, frequency, 48000.0f, &a, &b);
	program->filters[0].field_4 = function_379d4b(a * data_3869e0);
	program->filters[0].field_8 = function_379d4b(b * data_3869e0);
}

void c_reverb_converter::function_3835e0(s_reverb_filter *out, dword samples, float decay, float ratio, float frequency)
{
	float a, b;
	float volume = samples * (1.0f / 24000.0f);
	volume = volume / decay * -6000.0f;
	long low = function_379d4b(volume);
	if (ratio < 1.0f)
		volume /= ratio;
	long high = function_379d4b(volume) - low;
	function_383436(low, high, frequency, 24000.0f, &a, &b);
	out->field_4 = function_379d4b(a * data_3869e0);
	out->field_8 = function_379d4b(b * data_3869e0);
}

void __stdcall function_38368b(float distance, float room_rolloff, float hf_reference, const s_voice_reverb *reverb, long *a, long *b, long *c, long *d)
{
	const s_voice_reverb_values *values = &reverb->values;
	distance = distance * values->field_10 * room_rolloff;
	float obstruction = values->field_14 * values->field_18;
	float occlusion = *(long *)&values->field_1c * values->field_20;
	*a = function_379d4b(obstruction + occlusion) + values->field_0;
	float high_obstruction = values->field_14 * (1.0f - values->field_18);
	float high_occlusion = *(long *)&values->field_1c * (1.0f - values->field_20);
	long high = function_379d4b(high_obstruction + high_occlusion) + values->field_4;
	if (high < -10000)
		high = -10000;
	else if (high > 0)
		high = 0;
	float room = occlusion;
	if (distance > 1.0f)
	{
		long volume;
		if (distance <= 1e-05f)
			volume = -10000;
		else
			volume = function_379d4b((float)log10(distance) * 2000.0f);
		room = volume + occlusion;
	}
	*b = function_379d4b(room) + values->field_8;
	long high_room = function_379d4b(high_occlusion) + values->field_8;
	if (high_room < -10000)
		high_room = -10000;
	else if (high_room > 0)
		high_room = 0;
	*c = function_3834f3(0, high, hf_reference, 48000.0f);
	*d = function_3834f3(0, high_room, hf_reference, 48000.0f);
}

void c_reverb_converter::function_3837ba(float decay, float ratio, float frequency)
{
	s_reverb_filter filter;
	long i;
	function_3835e0(&filter, program->field_160 >> 2, decay, ratio, frequency);
	for (i = 0; i < 3; i++)
	{
		program->filters[i + 1].field_4 = filter.field_4;
		program->filters[i + 1].field_8 = filter.field_8;
	}
	function_3835e0(&filter, program->field_160, decay, ratio, frequency);
	for (i = 0; i < 2; i++)
	{
		program->filters[i + 8].field_4 = filter.field_4;
		program->filters[i + 8].field_8 = filter.field_8;
	}
	for (i = 0; i < 4; i++)
		function_3835e0(&program->filters[i + 4], program->lines[i + 8].end, decay, ratio, frequency);
}

void c_reverb_converter::function_3838a4(const s_reverb *reverb, s_reverb_program *to)
{
	long i, j;
	dword k;
	program = to;
	float diffusion = reverb->values.field_24 * 0.01f;
	float time = (2.0f - reverb->values.field_28 * 0.01f) * ((reverb->values.field_c - 1.0f) * 5.0f);
	if (time < 1.0f)
		time = 1.0f;
	if (time > 60.0f)
		time = 60.0f;
	function_3833e9();
	function_38357f(reverb->values.field_4, reverb->values.field_2c);
	function_383243(function_383167(reverb->values.field_14 + reverb->values.field_0));
	function_38327c(reverb->values.field_18);
	function_38329a(function_383167(reverb->values.field_1c + reverb->values.field_0));
	function_3832d2(reverb->values.field_20);
	function_3831b5(time);
	function_3837ba(reverb->values.field_c, reverb->values.field_10, reverb->values.field_2c);
	function_38336c(diffusion);

	// everything in units of four samples, no line longer than its memory
	for (k = 0; k < 14; k++)
		program->lines[k].end = (program->lines[k].end + 1) & ~3;
	for (i = 0; i < 5; i++)
		program->taps[i] = (program->taps[i] + 1) & ~3;
	for (i = 0; i < 8; i++)
		(&program->pairs[0].first)[i] = ((&program->pairs[0].first)[i] + 1) & ~3;
	program->tap = (program->tap + 1) & ~3;
	for (i = 0; i < 4; i++)
		program->field_150[i] = (program->field_150[i] + 1) & ~3;
	program->field_160 = (program->field_160 + 1) & ~3;
	for (k = 0; k < 14; k++)
		program->lines[k].end--;
	for (i = 1; i < 5; i++)
		program->taps[i] += program->taps[0];
	program->tap += program->taps[0];

	dword previous = 0;
	for (i = 0; i < 4; i++)
	{
		dword last = program->pairs[i].second;
		dword first = program->pairs[i].first;
		dword longest = first > program->pairs[i].second ? first : program->pairs[i].second;
		if (longest - previous > program->lines[i].end)
		{
			float scale = (float)program->lines[i].end / (float)(longest - previous);
			program->pairs[i].first = function_379d4b((float)(program->pairs[i].first - previous) * scale);
			program->pairs[i].second = function_379d4b((float)(program->pairs[i].second - previous) * scale);
			for (j = 0; j < 2; j++)
			{
				dword *value = &program->pairs[i].first + j;
				*value = (*value + 1) & ~3;
			}
		}
		else
		{
			program->pairs[i].first -= previous;
			program->pairs[i].second -= previous;
		}
		previous = last;
	}
	for (i = 0; i < 4; i++)
		if (program->field_150[i] > program->lines[i + 4].end)
			program->field_150[i] = program->lines[i + 4].end;
	if (program->field_160 > program->lines[12].end)
		program->field_160 = program->lines[12].end;
	for (i = 0; i < 8; i++)
	{
		if (program->signs[0][i] > 0x7fffff)
			program->signs[0][i] = 0x7fffff;
		else if (program->signs[0][i] < -0x7fffff)
			program->signs[0][i] = -0x7fffff;
	}

	for (k = 0; k < 5; k++)
		program->taps[k] <<= 2;
	program->tap <<= 2;
	for (k = 0; k < 8; k++)
		(&program->pairs[0].first)[k] <<= 2;
	for (k = 0; k < 4; k++)
		program->field_150[k] <<= 2;
	program->field_160 <<= 2;
}
