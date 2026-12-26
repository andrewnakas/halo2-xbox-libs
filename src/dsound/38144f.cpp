// The sound library: the hardware voices, second half: oscillators, envelopes, filters, position, what the voice does at the
// moment, taking hardware voices, starting and stopping, the output into another buffer, 3-D changes.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
}

void __stdcall function_37ca0a(s_listener *listener, s_voice_3d *voice);
void __stdcall function_37ae57(const s_listener *listener, const s_voice_3d *voice, const s_reverb *reverb, const s_voice_reverb *voice_reverb, s_voice_3d_result *result);

void __fastcall function_3824ea(volatile word *flags, word kept) { *(word *)flags &= kept; }

inline void wait_for_room(dword count) { while (APU(0x20010) >> 2 < count) {} }


inline c_hardware_voice *input_voice(s_list *entry) { return (c_hardware_voice *)((byte *)entry - 0x5c); }

// ---- the values of mix bins, volumes and pitch. These three stand in front of their callers because the compiler looks into them
// to see that nothing keeps the addresses they are given.

// the numbers of the eight mix bins, those that are not used filled up with others
void c_hardware_voice::function_380ae6(dword *bins, dword *more_bins)
{
	dword used[8];
	dword count, i;
	for (count = 0; count < settings->mixbin_count; count++)
		used[count] = settings->mixbins[count];
	for (dword mixbin = 0; count < 8; mixbin++)
	{
		for (i = 0; i < count; i++)
		{
			if (mixbin == used[i])
				break;
		}
		if (i >= count)
			used[count++] = mixbin;
	}
	*bins = 0;
	for (i = 0; i < 3; i++)
		*bins |= used[i] << i * 5;
	for (; i < 6; i++)
		*bins |= used[i] << i * 5 + 1;
	*more_bins &= ~0x3ff;
	for (; i < 8; i++)
		*more_bins |= used[i] << i * 5 - 30;
}

inline long limit(long value, long low, long high) { return value < low ? low : value > high ? high : value; }

// the volumes of the eight mix bins as the voices take them: 12 bits each, of the last two four bits in each value
void c_hardware_voice::function_380b97(dword *volumes)
{
	dword values[8];
	long placed = 0;
	long all, front, rear, center, low;
	if (settings->result_3d && (settings->flags & 0x1000000))
	{
		all = settings->result_3d->cone_volume + settings->result_3d->distance_volume;
		all = limit(all, -10000, 0);
		front = settings->result_3d->field_1c + settings->result_3d->field_14 + settings->result_3d->front_volume + all;
		front = limit(front, -10000, 0);
		rear = settings->result_3d->field_1c + settings->result_3d->rear_volume + all;
		rear = limit(rear, -10000, 0);
		center = settings->result_3d->field_1c + settings->result_3d->field_18 + settings->result_3d->front_volume + all;
		center = limit(center, -10000, 0);
		low = settings->result_3d->field_20 + all;
		low = limit(low, -10000, 0);
		placed = 1;
	}
	dword each = settings->mixbin_count / voice_count;
	for (dword v = 0; v < voice_count; v++)
	{
		for (dword i = 0; i < 8; i++)
		{
			if (i >= v * each && i < (v + 1) * each)
			{
				values[i] = -(settings->volumes[settings->mixbins[i]] + settings->volume);
				if (placed)
				{
					switch (settings->mixbins[i])
					{
					default:
						values[i] -= all;
						break;
					case 6:
					case 7:
						values[i] -= front;
						break;
					case 8:
					case 9:
						values[i] -= rear;
						break;
					case 10:
						values[i] -= low;
						break;
					case 2:
						values[i] -= center;
						break;
					}
				}
				values[i] = values[i] * 64 / 100;
				if (values[i] > 0xfff)
					values[i] = 0xfff;
			}
			else
				values[i] = 0xfff;
		}
		volumes[v] = values[1] << 20 | (values[7] & 0xf) << 16 | (values[0] & 0xfff) << 4 | values[6] & 0xf;
		volumes[v + 3] = values[3] << 20 | (values[7] >> 4 & 0xf) << 16 | (values[2] & 0xfff) << 4 | values[6] >> 4 & 0xf;
		volumes[v + 6] = values[5] << 20 | (values[7] >> 8 & 0xf) << 16 | (values[4] & 0xfff) << 4 | values[6] >> 8 & 0xf;
	}
}

void c_hardware_voice::function_380deb(dword *pitch)
{
	long value;
	if (settings->flags & 0x182000)
		value = 0;
	else
	{
		value = settings->pitch;
		if (settings->result_3d && (settings->flags & 0x1000000))
			value += settings->result_3d->doppler_pitch;
		if (settings->output && settings->output->hardware)
		{
			c_hardware_buffer *output = settings->output->hardware;
			value += output->settings->pitch;
			if (output->settings->result_3d)
				value += output->settings->result_3d->doppler_pitch;
		}
		value = limit(value, -32767, 8191);
	}
	*pitch = value << 16;
}

// ---- setting the voice

struct s_oscillator { dword index; dword delay; dword delta; long pitch; long filter; long volume; };   // the public LFO

HRESULT c_hardware_voice::function_38144f(dword in)
{
	const s_oscillator *values = (const s_oscillator *)in;
	c_irql_lock lock;
	if (values->index == 0)
	{
		lfo_restarts = values->delay != 0;
		lfo_delay = values->delay;
		lfo_delta = values->delta;
		lfo_pitch = (byte)values->volume;
		lfo_filter = (byte)values->pitch;
		lfo_volume = (byte)values->filter;
	}
	else if (values->index == 1)
	{
		lfo_2_restarts = values->delay != 0;
		lfo_2_delay = values->delay;
		lfo_2_delta = values->delta;
		lfo_2_pitch = (byte)values->pitch;
	}
	if (flags & 1)
	{
		wait_for_room(voice_count * 7);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			APU(0x20318) = field_18;
			APU(0x20350) = field_2c;
			APU(0x2036c) = field_30;
			APU(0x20370) = field_34;
			APU(0x202fc) = 0;
		}
	}
	return 0;
}

struct s_envelope { dword index; dword mode; dword attack; dword delay; dword decay; dword hold; dword release; dword sustain; long pitch; long filter; };   // the public one

HRESULT c_hardware_voice::function_38157e(dword in)
{
	const s_envelope *values = (const s_envelope *)in;
	c_irql_lock lock;
	if (values->index == 0)
	{
		envelope_mode = values->mode;
		envelope_release = values->release;
		envelope_pitch = values->pitch;
		envelope_delay = values->delay;
		envelope_attack = values->attack;
		envelope_filter = values->filter;
		envelope_hold = values->hold;
		envelope_decay = values->decay;
		envelope_sustain = values->sustain;
	}
	else if (values->index == 1)
	{
		envelope_2_mode = values->mode;
		envelope_2_release = values->release;
		envelope_2_delay = values->delay;
		envelope_2_attack = values->attack;
		envelope_2_hold = values->hold;
		envelope_2_decay = values->decay;
		envelope_2_sustain = values->sustain;
	}
	if (flags & 1)
	{
		wait_for_room(voice_count * 9);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			APU(0x20318) = field_18;
			APU(0x20308) = field_1c;
			APU(0x2030c) = field_20;
			APU(0x20310) = field_24;
			APU(0x20314) = field_28;
			APU(0x2036c) = field_30;
			APU(0x202fc) = 0;
		}
	}
	return 0;
}

struct s_filter_values { dword mode; dword kind; dword coefficients[4]; };   // the public ones

// without new values: sets the old ones again, with the coefficients of the voice's place
HRESULT c_hardware_voice::function_381710(dword in)
{
	s_filter_values values;
	c_irql_lock lock;
	if (in)
		values = *(const s_filter_values *)in;
	else
	{
		values.mode = filter_mode;
		values.kind = filter_kind;
		values.coefficients[0] = filter_0;
		values.coefficients[1] = filter_1;
		values.coefficients[2] = filter_2;
		values.coefficients[3] = filter_3;
	}
	if ((settings->flags & 0x200010) && !values.mode)
		values.mode = 3;
	filter_mode = values.mode;
	filter_kind = values.kind;
	field_38 = values.coefficients[0] & 0xffff;
	field_38 |= values.coefficients[1] << 16;
	if (settings->result_3d && (settings->flags & 0x1000000))
	{
		field_3c = settings->result_3d->field_30 & 0xffff;
		field_3c |= settings->result_3d->field_34 << 16;
	}
	else
	{
		field_3c = values.coefficients[2] & 0xffff;
		field_3c |= values.coefficients[3] << 16;
	}
	if (flags & 1)
	{
		wait_for_room(voice_count * 6);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			APU(0x20318) = field_18;
			APU(0x20374) = field_38;
			APU(0x20378) = field_3c;
			APU(0x202fc) = 0;
		}
	}
	return 0;
}

// how many bytes were played
dword c_hardware_voice::function_38185a()
{
	dword result = 0;
	c_irql_lock lock;
	if ((flags & 1) && !(data_3872b0[voices[voice_count - 1]].field_00[21] & 0x100000))
	{
		APU_WAIT(12);
		APU(0x202f8) = voices[0];
		APU(0x202fc) = 1;
		dword samples = data_3872b0[voices[0]].field_00[22] & 0xffffff;
		APU(0x202fc) = 0;
		result = function_37f43e(samples);
	}
	return result;
}

struct s_voice_properties                      // 0x5c bytes, the public ones
{
	dword mixbin_count;
	s_mixbin_volume volumes[8];
	long pitch;                   // 0x44
	long distance_volume;
	long cone_volume;
	long doppler_pitch;           // 0x50
	long field_54;
	long field_58;
};

HRESULT c_hardware_voice::function_3818e5(dword out)
{
	HRESULT result = 0;
	if (!(flags & 1))
		result = 0x88780032;
	else
	{
		s_voice_properties *properties = (s_voice_properties *)out;
		dword values[8];
		dword a = data_3872b0[voices[0]].field_00[10];
		dword b = data_3872b0[voices[0]].field_00[11];
		dword c = data_3872b0[voices[0]].field_00[12];
		dword pitch = data_3872b0[voices[0]].field_00[31];
		dword i;
		values[0] = a >> 4 & 0xfff;
		values[1] = a >> 20;
		values[2] = b >> 4 & 0xfff;
		values[3] = b >> 20;
		values[4] = c >> 4 & 0xfff;
		values[5] = c >> 20;
		values[6] = a & 0xf;
		values[7] = a >> 16 & 0xf;
		values[6] |= (b & 0xf) << 4;
		values[7] |= (b & 0xf) << 4;
		values[6] |= (c & 0xf) << 8;
		values[7] |= (c >> 16 & 0xf) << 8;
		for (dword k = 0; k < 8; k++)
			values[k] = values[k] * 100 >> 6;
		properties->mixbin_count = settings->mixbin_count;
		for (i = 0; i < settings->mixbin_count; i++)
		{
			properties->volumes[i].mixbin = settings->mixbins[i];
			properties->volumes[i].volume = -(long)values[i];
		}
		for (; i < 8; i++)
		{
			properties->volumes[i].mixbin = 0xffffffff;
			properties->volumes[i].volume = -10000;
		}
		properties->pitch = (short)(pitch >> 16);
		if (settings->result_3d && (settings->flags & 0x1000000))
		{
			properties->distance_volume = settings->result_3d->distance_volume;
			properties->cone_volume = settings->result_3d->cone_volume;
			properties->doppler_pitch = settings->result_3d->doppler_pitch;
			properties->field_54 = settings->result_3d->field_1c;
			properties->field_58 = settings->result_3d->field_20;
		}
		else
		{
			properties->distance_volume = 0;
			properties->cone_volume = 0;
			properties->doppler_pitch = 0;
			properties->field_54 = 0;
			properties->field_58 = 0;
		}
	}
	return result;
}

// ---- notifications

void c_notifier::function_381a74(dword first, dword in_count)
{
	entries = &((s_notification *)data_387280[4].address)[first];
	count = in_count;
	function_3808e4();
}

void c_notifier::function_381a92(word voice)
{
	function_381a74(voice * 4 + 2, 4);
}

// ---- taking hardware voices and setting them

HRESULT c_hardware_voice::function_381aa9()
{
	HRESULT result = 0;
	c_irql_lock lock;
	if (!(flags & 1))
	{
		result = processor->function_37e737(this);
		if (SUCCEEDED(result))
		{
			dword bins, pitch, volumes[9];
			notifier.function_381a92(voices[0]);
			function_3808be(&flags, 1);
			function_380ae6(&bins, &field_14);
			function_380b97(volumes);
			function_380deb(&pitch);
			for (dword i = 0; i < voice_count; i++)
			{
				APU_WAIT(0x48);
				APU(0x202f8) = voices[i];
				dword value = field_14;
				if (i)
					value |= 0x400000;
				APU(0x20304) = value;
				APU(0x20318) = field_18;
				APU(0x20308) = field_1c;
				APU(0x2030c) = field_20;
				APU(0x20310) = field_24;
				APU(0x20314) = field_28;
				APU(0x20350) = field_2c;
				APU(0x2036c) = field_30;
				APU(0x20370) = field_34;
				APU(0x20374) = field_38;
				APU(0x20378) = field_3c;
				APU(0x20300) = bins;
				APU(0x20360) = volumes[i];
				APU(0x20364) = volumes[i + 3];
				APU(0x20368) = volumes[i + 6];
				APU(0x2037c) = pitch;
				APU(0x2031c) = 0xffff;
			}
			if (settings->flags & 0x200010)
				function_3812e0(0, 0);
		}
	}
	return result;
}

HRESULT c_hardware_voice::function_381c23()
{
	c_irql_lock lock;
	if (flags & 1)
	{
		dword bins, volumes[9];
		function_380ae6(&bins, &field_14);
		function_380b97(volumes);
		wait_for_room(voice_count * 8);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			APU(0x20300) = bins;
			dword value = field_14;
			if (i)
				value |= 0x400000;
			APU(0x20304) = value;
			APU(0x20360) = volumes[i];
			APU(0x20364) = volumes[i + 3];
			APU(0x20368) = volumes[i + 6];
			APU(0x202fc) = 0;
		}
	}
	return 0;
}

HRESULT c_hardware_voice::function_381ce4()
{
	c_irql_lock lock;
	if (flags & 1)
	{
		dword volumes[9];
		function_380b97(volumes);
		wait_for_room(voice_count * 6);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			APU(0x20360) = volumes[i];
			APU(0x20364) = volumes[i + 3];
			APU(0x20368) = volumes[i + 6];
			APU(0x202fc) = 0;
		}
	}
	return 0;
}

// the pitch; of a buffer that mixes other voices: that of all of them
HRESULT c_hardware_voice::function_381d7c()
{
	c_irql_lock lock;
	if (settings->flags & 0x182000)
	{
		for (s_list *entry = list_44.next; entry != &list_44; entry = entry->next)
			input_voice(entry)->function_381d7c();
	}
	else if (flags & 1)
	{
		dword pitch;
		function_380deb(&pitch);
		wait_for_room(voice_count * 2);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x2037c) = pitch;
		}
	}
	return 0;
}

void c_hardware_voice::function_381e0e()
{
	if (flags & 1)
	{
		while (flags & 0x8000)
			function_3811a6();
	}
}

void c_hardware_voice::function_381e2a()
{
	if (settings->result_3d->dirty & 0x1f)
		function_381ce4();
	if (settings->result_3d->dirty & 0x20)
		function_381d7c();
	if (settings->result_3d->dirty & 0x40)
		function_3812e0(0, 0);
	if (settings->result_3d->dirty & 0x80)
		function_381710(0);
	settings->result_3d->dirty = 0;
}

c_hardware_voice::c_hardware_voice(c_processor *in_processor, c_voice_settings *in_settings)
{
	processor = SHARE(c_processor, in_processor);
	settings = SHARE(c_voice_settings, in_settings);
	LIST_INIT(list_4c);
	LIST_INIT(list_54);
	LIST_INIT(list_5c);
	LIST_INIT(list_44);
	list_index = 0xff;
	for (dword i = 0; i < 3; i++)
		voices[i] = 0xffff;
}

// ends the notes of the voice; it stops when its release is over
void c_hardware_voice::function_381ef8(dword wait)
{
	c_irql_level level;
	function_3811fa(flags & ~0x40);
	if ((flags & 3) == 3)
	{
		level.function_379c90();
		processor->busy++;
		function_3824ea(&flags, 0x3111);
		field_14 &= ~0x2800000;
		if (list_index < 3)
		{
			function_3808be(&flags, 0x8000);
			wait_for_room(voice_count * 3);
			for (dword i = 0; i < voice_count; i++)
			{
				APU(0x202f8) = voices[i];
				dword value = field_14;
				if (i)
					value |= 0x400000;
				APU(0x20304) = value;
				APU(0x20128) = voices[i];
			}
		}
		processor->busy--;
		KeQuerySystemTime(&stop_time);
		if (!wait)
			start_timer(0, 0, 0);
		if (settings->output)
		{
			c_hardware_buffer *output = settings->output->hardware;
			if (output && (output->settings->flags & 0x82000))
			{
				s_list *entry;
				for (entry = output->list_44.next; entry != &output->list_44; entry = entry->next)
				{
					if ((input_voice(entry)->flags & 3) == 3)
						goto used;
				}
				output->function_382dd2(0);
			}
		}
	used:
		level.function_379cb2();
	}
	else if (!(flags & 0x8000))
		stop_timer(0);
	if (wait)
		function_381e0e();
}

void c_hardware_voice::function_382032()
{
	c_fpu_state state;
	if ((flags & 3) == 3)
	{
		function_37ca0a(&processor->settings->listener, settings->voice_3d);
		function_37ae57(&processor->settings->listener, settings->voice_3d, &processor->settings->reverb, &settings->voice_3d->reverb, settings->result_3d);
		settings->voice_3d->dirty = 0;
		settings->voice_3d->reverb.dirty = 0;
		function_381e2a();
	}
}

// ---- the output into another buffer

HRESULT c_hardware_voice::function_3820b7()
{
	c_irql_lock lock;
	c_hardware_buffer *output;
	if (!settings->output)
		output = 0;
	else
		output = settings->output->hardware;
	if ((flags & 3) == 3)
		function_381ef8(0);
	list_insert_before(&output->list_44, &list_5c);
	if (flags & 1)
	{
		dword bins, pitch, volumes[9];
		function_380ae6(&bins, &field_14);
		function_380b97(volumes);
		function_380deb(&pitch);
		wait_for_room(voice_count * 9);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			APU(0x20300) = bins;
			dword value = field_14;
			if (i)
				value |= 0x400000;
			APU(0x20304) = value;
			APU(0x20360) = volumes[i];
			APU(0x20364) = volumes[i + 3];
			APU(0x20368) = volumes[i + 6];
			APU(0x2037c) = pitch;
			APU(0x202fc) = 0;
		}
	}
	return 0;
}

HRESULT c_hardware_voice::function_3821c4()
{
	c_irql_lock lock;
	if (settings->output && settings->output->hardware)
	{
		if ((flags & 3) == 3)
			function_381ef8(0);
		function_379c60(&list_5c);
		if (flags & 1)
		{
			dword bins, pitch, volumes[9];
			function_380ae6(&bins, &field_14);
			function_380b97(volumes);
			function_380deb(&pitch);
			wait_for_room(voice_count * 9);
			for (dword i = 0; i < voice_count; i++)
			{
				APU(0x202f8) = voices[i];
				APU(0x202fc) = 1;
			APU(0x20300) = bins;
				dword value = field_14;
				if (i)
					value |= 0x400000;
				APU(0x20304) = value;
				APU(0x20360) = volumes[i];
				APU(0x20364) = volumes[i + 3];
				APU(0x20368) = volumes[i + 6];
				APU(0x2037c) = pitch;
				APU(0x202fc) = 0;
			}
		}
	}
	return 0;
}

c_hardware_voice::~c_hardware_voice()
{
	function_3821c4();
	RELEASE(settings);
	RELEASE(processor);
}

// ---- starting

void c_hardware_voice::function_382303()
{
	c_irql_level level;
	if (!(flags & 2))
	{
		function_381e0e();
		function_3808be(&flags, 2);
		if (settings->flags & 0x10)
			function_382032();
		if (settings->output)
		{
			c_hardware_buffer *output = settings->output->hardware;
			if (output && (output->settings->flags & 0x82000))
				output->function_382d22(0);
		}
		level.function_379c90();
		APU_WAIT(0x80);
		processor->busy++;
		notifier.function_3808e4();
		if (flags & 0x10)
			field_14 |= 0x800000;
		else
			field_14 &= ~0x800000;
		byte list;
		c_hardware_voice *after;
		dword place;
		function_380e6d(&list, &after);
		if (after)
			place = after->voices[after->voice_count - 1];
		else
			place = (list + 1) << 16 & 0x30000 | 0xffff;
		dword pause = flags & 0x444 ? 0x40000 : 0;
		wait_for_room(voice_count * 7);
		for (long i = voice_count - 1; i >= 0; i--)
		{
			dword start = field_40 & 0xffff0000 | voices[i];
			pause = pause & 0xffff0000 | voices[i];
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			dword value = field_14;
			if (i)
				value |= 0x400000;
			APU(0x20304) = value;
			APU(0x20120) = place;
			APU(0x20124) = start;
			APU(0x20140) = pause;
			APU(0x202fc) = 0;
		}
		if (after)
			list_insert_head(&after->list_4c, &list_4c);
		else
			list_insert_head(&processor->active[list], &list_4c);
		list_index = list;
		APU_WAIT(0x80);
		processor->busy--;
		level.function_379cb2();
		flags;
	}
}
