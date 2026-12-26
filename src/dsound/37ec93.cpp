// The sound library: the rest of the processor object (head room, voices that start together, timers, interrupts, setting up)
// and the hardware side of streams: packets of the title become parts of a voice's list that play in turn.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
}

void __stdcall function_37b138(const s_reverb *reverb, s_reverb_program *program);
void __stdcall function_37e612(s_list *list, s_list *entry);
dword __stdcall function_384588(void *address, dword size, dword *offset, dword *length);
BOOLEAN __stdcall function_37e911(void *context);

inline void wait_for_room(dword count) { while (APU(0x20010) >> 2 < count) {} }

// ---- the processor

HRESULT c_processor::function_37ec93(dword headroom)
{
	c_irql_lock lock;
	APU_WAIT(4);
	APU(0x20280) = headroom & 7;
	return 0;
}

HRESULT c_processor::function_37ecca(dword mixbin)
{
	c_irql_lock lock;
	APU_WAIT(4);
	(&APU(0x20200))[mixbin] = settings->headroom[mixbin] & 7;
	return 0;
}

// voices that will start together: at most 29 fit into the queue
HRESULT c_processor::function_37ed0f(c_hardware_voice *voice)
{
	HRESULT result;
	dword before, count;
	result = 0;
	count = voice->voice_count;
	before = paused_count;
	if (count + before > 29)
		result = 0x88780032;
	else
		paused_count = before + count;
	return result;
}

void c_processor::function_37ed36(c_hardware_voice *voice)
{
	paused_count -= voice->voice_count;
}

HRESULT c_processor::function_37ed47()
{
	HRESULT result = 0;
	word *numbers = 0;
	dword value = 0;
	if (paused_count)
	{
		numbers = (word *)function_37d952(data_tag, paused_count * 2, 1);
		result = HRESULT_FROM_POINTER(numbers);
		if (SUCCEEDED(result))
		{
			c_irql_lock lock;
			busy++;
			dword i, count = 0;
			for (i = 0; i < 256; i++)
			{
				c_hardware_voice *voice = voices[i];
				if (voice)
				{
					if ((voice->flags & 0x447) == 0x43)
					{
						for (dword j = 0; j < voice->voice_count; j++)
							numbers[count++] = voice->voices[j];
					}
					voice->flags &= ~0x40;
				}
			}
			paused_count = 0;
			wait_for_room(count + 3);
			APU(0x202f8) = numbers[0];
			APU(0x202fc) = 1;
			for (i = 0; i < count; i++)
			{
				value = value & 0xffff0000 | numbers[i];
				APU(0x20140) = value;
			}
			APU(0x202fc) = 0;
			busy--;
		}
		if (numbers)
			function_37d9ba(numbers);
	} 
	return result;
}

// hands the listener's reverb to the effects processor
void c_processor::function_37ee86()
{
	c_fpu_state state;
	dword effect;
	if ((settings->reverb.dirty & 0xfff) && (effect = settings->effect_map.field_0) != 0xffffffff)
	{
		s_reverb_program program;
		if (SUCCEEDED(effects->function_37e5d8(effect, 0, &program, 0x118)))
		{
			function_37b138(&settings->reverb, &program);
			program.flags |= 4;
			effects->function_37e52f(settings->effect_map.field_0, 0x10, &program.flags, sizeof(program.flags), 1);
			effects->function_37e52f(settings->effect_map.field_0, 0x118, program.parameters, sizeof(program.parameters), 1);
			effects->function_37e3c5(0, 0);
		}
	}
}

void __stdcall function_37ef3d(PKDPC, void *context, void *, void *)
{
	((c_processor *)context)->function_37eb69();
}

void __stdcall function_37ef49(PHAL_SHUTDOWN_REGISTRATION registration)
{
	c_processor *processor = CONTAINING_RECORD(registration, c_processor, shutdown);
	data_386b0c = 1;
	processor->function_37e6d4();
}

extern KINTERRUPT data_3871f8;

c_processor::~c_processor()
{
	function_37e6d4();
	if (data_3871f8.ServiceRoutine)
	{
		KeDisconnectInterrupt(&data_3871f8);
		data_3871f8.ServiceRoutine = 0;
	}
	KeCancelTimer(&timer);
	if (dpc.Type == 0x13)
	{
		KeRemoveQueueDpc(&dpc);
		dpc.Type = ~dpc.Type;
	}
	if (timer_dpc.Type == 0x13)
	{
		KeRemoveQueueDpc(&timer_dpc);
		timer_dpc.Type = ~dpc.Type;
	}
	if (shutdown.NotificationRoutine)
	{
		HalRegisterShutdownNotification(&shutdown, 0);
		shutdown.NotificationRoutine = 0;
	}
	*field_58 = 0;
	*field_5c = 0;
}

void c_processor::function_37f010()
{
	for (;;)
	{
		KeSynchronizeExecution(&data_3871f8, function_37e911, this);
		if (!(pending & 1))
			break;
		if (pending & 0x40)
			function_37e898();
		pending = 0;
	}
}

void c_processor::function_37f052(dword method, dword value)
{
	if (method == 0x8000)
		function_37ea92(value);
}

void c_processor::function_37f068(s_voice_timer *old)
{
	c_irql_lock lock;
	if (old->flags & 2)
	{
		if (old->flags & 1)
			function_379c60(&old->entry);
		else
			function_37eb07(old);
	}
	old->flags &= ~2;
}

void __stdcall function_37f0ac(PKDPC, void *context, void *, void *)
{
	((c_processor *)context)->function_37f010();
}

// the front end stopped at a method it does not know
void c_processor::function_37f0d3()
{
	dword state = APU(0x1100);
	dword method = APU(0x1300);
	dword value = APU(0x1304);
	if ((state & 0xf00) == 0xf00)
		function_37f052(method & 0xffff, value);
	function_3844cb(0);
	function_3844cb(1);
}

// a time below 0 counts from now; returns false if the time has passed
long c_processor::function_37f11a(s_voice_timer *added)
{
	LARGE_INTEGER now;
	long waits;
	if (added->time)
	{
		KeQuerySystemTime(&now);
		if ((int64)added->time <= 0)
			added->time = now.QuadPart - added->time;
		if ((int64)added->time > now.QuadPart)
		{
			waits = 1;
			if (added->flags & 2)
				function_37f068(added);
			s_list *entry = timers.next;
			while (entry != &timers && (int64)((s_voice_timer *)entry)->time <= (int64)added->time)
				entry = entry->next;
			list_insert_before(entry, &added->entry);
			if (&added->entry == timers.next)
				KeSetTimer(&timer, *(LARGE_INTEGER *)&added->time, &timer_dpc);
		}
		else
			waits = 0;
	}
	else
		waits = 0;
	return waits;
}

// what the interrupt does at once
dword c_processor::function_37f1f0()
{
	dword state = APU(0x1000);
	dword ours = state & 1;
	if (ours)
	{
		APU(0x1000) = state;
		interrupts |= state;
		if (state & 0x10)
			function_37f0d3();
		if (state & 8)
			function_37e93d();
		if (state & 0x40)
			KeInsertQueueDpc(&dpc, 0, 0);
		APU(0x1000);
	}
	return ours;
}

long c_processor::function_37f245(s_voice_timer *added)
{
	c_irql_lock lock;
	long waits;
	if (added->flags & 1)
		waits = function_37eae2(added);
	else
		waits = function_37f11a(added);
	if (waits)
		added->flags |= 2;
	return waits;
}

BOOLEAN __stdcall function_37f28c(PKINTERRUPT, void *context)
{
	return (BOOLEAN)((c_processor *)context)->function_37f1f0();
}

HRESULT c_processor::function_37f298()
{
	HRESULT result = function_384bab();
	if (SUCCEEDED(result))
	{
		result = pages.function_38029c(0x7ff);
		if (SUCCEEDED(result))
		{
			KIRQL irql;
			KeInitializeDpc(&dpc, function_37f0ac, this);
			KeInitializeTimerEx(&timer, NotificationTimer);
			KeInitializeDpc(&timer_dpc, function_37ef3d, this);
			dword vector = HalGetInterruptVector(5, &irql);
			KeInitializeInterrupt(&data_3871f8, function_37f28c, this, vector, irql, LevelSensitive, 1);
			if (!KeConnectInterrupt(&data_3871f8))
				result = 0x80004005;
			if (SUCCEEDED(result))
			{
				APU(0x1000) = 0xffffffff;
				function_38445d(1);
				shutdown.NotificationRoutine = function_37ef49;
				HalRegisterShutdownNotification(&shutdown, 1);
				result = function_37ec93(0);
			}
		}
	}
	for (dword i = 0; i < 32 && SUCCEEDED(result); i++)
		result = function_37ecca(i);
	return result;
}

// ---- packets

typedef void (__stdcall *packet_function)(void *context, void *packet_context, dword status);

void __stdcall function_37f38a(const s_packet *packet)
{
	if (packet->done)
		*packet->done = 0;
	if (packet->status)
		*packet->status = 0x8000000a;
}

void __stdcall function_37f3a8(const s_packet *packet, dword done, packet_function callback, void *context, dword status)
{
	if (packet->done)
		*packet->done = done;
	if (packet->status)
		*packet->status = status;
	if (callback)
		callback(context, packet->context, status);
	else if (packet->context)
		NtSetEvent(packet->context, 0);
}

// moves the first entry to the end of another list; returns the list itself if it is empty
s_list *__stdcall function_37f3ec(s_list *to, s_list *from)
{
	s_list *entry = from->next;
	if (entry != from)
		function_37e612(to, entry);
	return entry;
}


// ---- voices

dword c_hardware_voice::function_37f425(dword bytes)
{
	dword samples = bytes / settings->format.field_8;
	if (settings->format.tag == 0x69)
		samples *= 64;
	return samples;
}

dword c_hardware_voice::function_37f43e(dword samples)
{
	if (settings->format.tag == 0x69)
		return samples / 64 * settings->format.field_8;
	return settings->format.field_8 * samples;
}

// ---- streams


HRESULT c_hardware_stream::function_37f478()
{
	HRESULT result = c_hardware_voice::function_380900(1);
	if (SUCCEEDED(result))
	{
		packets = (s_stream_packet *)function_37d952(data_tag, settings->packet_count * sizeof(s_stream_packet), 1);
		result = HRESULT_FROM_POINTER(packets);
	}
	if (SUCCEEDED(result))
	{
		for (dword i = 0; i < settings->packet_count; i++)
			list_insert_tail(&free, &packets[i].entry);
		if (!(settings->flags & 0x40000))
			result = function_381aa9();
	}
	return result;
}

HRESULT c_hardware_stream::function_37f51f(dword how)
{
	c_irql_lock lock;
	if ((flags & 3) == 3)
	{
		if (how & 6)
		{
			if (how & 4)
				flags |= 0x1000;
			else
				flags &= ~0x1000;
			function_381122();
		}
		else
			function_381ef8(0);
		if (!(how & 4))
			start_timer(3, 0, 0);
	}
	return 0;
}

HRESULT c_hardware_stream::function_37f591(dword *status)
{
	dword now = flags;
	if (free.next != &free)
		*status = 1;
	else
		*status = 0;
	if (now & 0x2000)
		*status |= 0x80000;
	if ((now & 3) == 3)
	{
		if (now & 0x444)
		{
			*status |= 0x20000;
			if (now & 0x400)
				*status |= 0x40000;
		}
		else
			*status |= 0x10000;
	}
	else if ((now & 0x8001) == 0x8001)
		*status |= 0x10000;
	return 0;
}

void c_hardware_stream::function_37f5eb()
{
	function_381ef8(0);
	part = 0;
	if (settings->flags & 0x40000)
		start_timer(1, 0, 0);
}

inline dword min_of(dword a, dword b) { return a < b ? a : b; }
inline void write_piece(dword place, dword address, dword value)
{
	APU(0x20190) = place & 0x3fffc0;
	(&APU(0x20600))[(place & 63) * 2] = address;
	(&APU(0x20604))[(place & 63) * 2] = value;
}

// cuts a packet into pieces of continuous memory and adds them to a part, as many as fit
dword c_hardware_stream::function_37f618(dword number, s_stream_packet *packet)
{
	dword written = 0;
	s_stream_part *to = &parts[number];
	byte *data = (byte *)packet->packet.data;
	dword size = packet->packet.size;
	if (packet->position)
	{
		data += packet->position;
		size -= packet->position;
	}
	dword most = function_37f43e(0xffff);
	while (written < size && to->count < 16)
	{
		dword length;
		dword address = function_384588(data + written, size - written < most ? size - written : most, 0, &length);
		dword samples = function_37f425(length);
		length = function_37f43e(samples);
		if (!samples)
			break;
		dword step = settings->format.bits * 2 / 8;
		wait_for_room(voice_count * 3);
		for (dword i = 0; i < voice_count; i++)
		{
			dword place = (number + voices[i] * 2) * 16 + to->count;
			dword value = field_84 & 0xffff0000 | samples;
			APU(0x20190) = place & 0x3fffc0;
			(&APU(0x20600))[(place & 63) * 2] = address;
			address += step;
			(&APU(0x20604))[(place & 63) * 2] = value;
		}
		written += length;
		to->bytes += length;
		#ifndef last
		to->count++;
		#endif
		#undef last
	}
	if (written >= size)
		function_37e612(&to->packets, &packet->entry);
	else
		packet->position += written;
	return written;
	#undef data
	#undef size
}

// tells the processor that a part is filled
void c_hardware_stream::function_37f77b(dword number)
{
	wait_for_room(voice_count * 2);
	for (dword i = 0; i < voice_count; i++)
	{
		dword value = (number + voices[i] * 2) << 12 & 0xffff00 | parts[number].count & 0xff;
		APU(0x202f8) = voices[i];
		if (!number)
			APU(0x20320) = value;
		else
			APU(0x2035c) = value;
	}
	notifier.entries[number].state = 0x80;
	if (!parts_filled++)
		part = number;
	if (!(settings->flags & 0x40000000))
		start_timer(2, 0, 0);
	function_382303();
	function_3811fa(flags & ~0x400);
}

void c_hardware_stream::function_37f850(s_stream_packet *packet, dword status)
{
	if (packet->status != 0x8000000a)
		status = packet->status;
	MmLockUnlockBufferPages(packet->packet.data, packet->packet.size, 1);
	function_37f3a8(&packet->packet, packet->packet.size, (packet_function)settings->field_c0, (void *)settings->field_c4, status);
}

void c_hardware_stream::function_37f89c()
{
	function_381ef8(1);
	for (dword i = 0; i < 6; i++)
	{
		if (timers[i].flags & 1)
			stop_timer(i);
	}
	function_3824ea(&flags, 0x3111);
	function_380a5e();
}

long c_hardware_stream::start_timer(dword index, qword time, dword value)
{
	s_voice_timer *timer = &timers[index];
	timer->time = time;
	timer->value = value;
	return processor->function_37f245(timer);
}

void c_hardware_stream::stop_timer(dword index)
{
	processor->function_37f068(&timers[index]);
}

c_hardware_stream::c_hardware_stream(c_processor *processor, c_stream_settings *settings) : c_hardware_voice(processor, settings)
{
	dword i;
	this->settings = SHARE(c_stream_settings, settings);
	LIST_INIT(free);
	LIST_INIT(waiting);
	LIST_INIT(finished);
	for (i = 0; i < 2; i++)
		LIST_INIT(parts[i].packets);
	for (i = 0; i < 6; i++)
	{
		timers[i].index = i;
		LIST_INIT(timers[i].entry);
		timers[i].voice = this;
	}
	timers[0].flags |= 5;
	timers[1].flags |= 1;
	timers[2].flags |= 5;
	timers[3].flags |= 5;
	function_3808be(&flags, 0x10);
}

HRESULT c_hardware_stream::function_37f9d0(qword time, dword how)
{
	HRESULT result = 0;
	if (!time || !start_timer(4, time, how))
		result = function_37f51f(how);
	return result;
}

// fills a part with the packets that wait; true if anything was added
long c_hardware_stream::function_37fa09(dword number)
{
	long added = 0;
	if (!parts[number].count)
	{
		while (parts[number].count < 16 && waiting.next != &waiting && function_37f618(number, (s_stream_packet *)waiting.next))
		{
			added = 1;
			if (settings->flags & 0x60000000)
				break;
		} 
		if (added)
			function_37f77b(number);
	}
	return added;
}

// moves packets on: to the finished ones, or from there back to the free ones, which tells the title
void c_hardware_stream::function_37fa70(s_list *list, dword status)
{
	c_irql_level level;
	s_list *entry;
	s_list *done = &finished;
	list = list;
	level.function_379c90();
	if (done == list)
	{
		while (true)
		{
			entry = function_37f3ec(&free, list);
			level.function_379cb2();
			if (entry == list)
				break;
			function_37f850((s_stream_packet *)entry, status);
			level.function_379c90();
		} 
	}
	else
	{
		while ((entry = function_37f3ec(done, list)) != list)
			((s_stream_packet *)entry)->status = status;
		level.function_379cb2();
	}
}

void c_hardware_stream::function_37fae6()
{
	if ((flags & 3) != 3)
		stop_timer(2);
	function_37fa70(&finished, 0x8000000a);
}

HRESULT c_hardware_stream::function_37fb0e()
{
	HRESULT result = 0;
	if (function_37f460())
		function_3808be(&flags, 0x800);
	else
		result = function_37f51f(1);
	return result;
}

// empties a part
void c_hardware_stream::function_37fb3b(dword number, dword status)
{
	c_irql_lock lock;
	if (parts[number].count)
	{
		wait_for_room(voice_count * 2);
		for (dword i = 0; i < voice_count; i++)
		{
			dword value = (number + voices[i] * 2) << 12 & 0xffff00;
			APU(0x202f8) = voices[i];
			if (!number)
				APU(0x20320) = value;
			else
				APU(0x2035c) = value;
		}
		function_37fa70(&parts[number].packets, status);
		parts[number].bytes = 0;
		parts[number].count = 0;
		parts_filled--;
		part = part - 1 & 1;
	}
}

// gives all packets back
void c_hardware_stream::function_37fbfe(dword keep)
{
	byte irql = current_irql();
	c_irql_level level;
	if (flags & 1)
	{
		dword i;
		level.function_379c90();
		for (i = 0; i < 6; i++)
			stop_timer(i);
		dword number = part;
		for (i = 0; i < 2; i++)
		{
			function_37fb3b(number, 0x80004004);
			number = number - 1 & 1;
		}
		part = 0;
		function_381ef8(0);
		level.function_379cb2();
		function_381e0e();
		function_37fa70(&waiting, 0x80004004);
		if (settings->flags & 0x40000)
		{
			if (!irql)
				function_37f89c();
			else
				start_timer(1, 0, 0);
		}
		if (!irql)
			function_37fae6();
		else
			start_timer(2, 0, 0);
	}
	if (!keep)
		flags &= 0xcfff;
}

void c_hardware_stream::function_37fcde()
{
	if (!(flags & 0x8002))
		function_37fbfe(0);
}

// gives back the parts that were played and fills them again; bit 0: something was played, bit 1: something was filled
dword c_hardware_stream::function_37fcee()
{
	dword result = 0;
	long more = 1;
	c_irql_lock lock;
	do
	{
		dword i;
		dword number = part;
		for (i = 0; i < 2; i++)
		{
			if (!notifier.function_37f407(number))
				break;
			function_37fb3b(number, 0);
			result |= 1;
			if ((flags & 0x1000) && !notifier.entries[number].field_e)
			{
				flags &= ~0x1000;
				flags |= 0x2000;
			}
			number = number - 1 & 1;
		}
		if (flags & 0x2000)
			break;
		number = parts_filled + part & 1;
		for (i = 0; i < 2; i++)
		{
			if (!function_37fa09(number))
			{
				more = 0;
				break;
			}
			result |= 2;
			number = number - 1 & 1;
		}
	}
	while (more);
	if (settings->flags & 0x40000000)
		function_37fae6();
	return result;
}

dword c_hardware_stream::poll()
{
	if (notifier.function_37f407(3))
	{
		notifier.entries[3].state = 0x80;
		if (flags & 0x1000)
		{
			flags &= ~0x1000;
			flags |= 0x2000;
		}
		function_37fbfe(1);
	}
	else if ((flags & 3) == 3)
	{
		if ((function_37fcee() & 3) == 1 && !parts_filled)
		{
			if (flags & 0x2800)
				function_37f5eb();
			else if (!(flags & 0x400))
				function_3811fa(0x400);
		}
	}
	return 1;
}

c_hardware_stream::~c_hardware_stream()
{
	for (dword i = 0; i < 6; i++)
		stop_timer(i);
	function_37fbfe(0);
	function_37f89c();
	RELEASE(settings);
	FREE(packets);
}

HRESULT c_hardware_stream::set_format()
{
	dword had_voices = flags & 1;
	if (had_voices)
	{
		function_37fbfe(0);
		if ((byte)(((settings->format.channels - 1) >> 1) + 1) != voice_count)
			function_37f89c();
	}
	HRESULT result = c_hardware_voice::set_format();
	if (SUCCEEDED(result))
	{
		switch (settings->format.tag)
		{
		case 1:
			switch (settings->format.bits)
			{
			case 8:
				piece_size = 0;
				break;
			case 16:
				piece_size = 1;
				break;
			case 32:
				piece_size = 3;
				break;
			}
			break;
		case 0x69:
			piece_size = 2;
			break;
		}
		piece_channels = settings->format.channels - 1;
		if (settings->format.channels > 1)
			piece_stereo = 1;
		else
			piece_stereo = 0;
		if (had_voices)
			return function_381aa9();
	}
	return result;
}

inline void fill_packet(s_packet *out, const s_packet *packet) { *out = *packet; }
inline void fill(s_stream_packet *out, const s_packet *packet) { out->packet = *packet; out->position = 0; out->status = 0x8000000a; }
inline void fill2(s_stream_packet *out, const s_packet *packet) { fill_packet(&out->packet, packet); out->position = 0; out->status = 0x8000000a; }
inline void lock_packet(s_packet *packet) { MmLockUnlockBufferPages(packet->data, packet->size, 0); }
inline void lock_packet2(s_stream_packet *packet) { MmLockUnlockBufferPages(packet->packet.data, packet->packet.size, 0); }
inline void lock_packet3(void *data, dword size) { MmLockUnlockBufferPages(data, size, 0); }

// takes a packet of the title
HRESULT c_hardware_stream::function_37ffa6(const void *in)
{
	c_irql_level level;
	const s_packet *packet = (const s_packet *)in;
	function_37f38a(packet);
	if (!(flags & 0x2000))
	{
		function_3824ea(&flags, 0xf7ff);
		stop_timer(3);
		stop_timer(1);
	}
	HRESULT result = function_381aa9();
	if (SUCCEEDED(result))
	{
		level.function_379c90();
		s_stream_packet *taken = (s_stream_packet *)list_remove_379c60(free.next);
		level.function_379cb2();
		taken->packet = *packet;
		taken->position = 0;
		taken->status = 0x8000000a;
		dword *size = &taken->packet.size;
		MmLockUnlockBufferPages(taken->packet.data, *size, 0);
		level.function_379c90();
		list_insert_before(&waiting, &taken->entry);
		level.function_379cb2();
		if (!(flags & 0x20))
			function_37fcee();
	}
	return result;
}
