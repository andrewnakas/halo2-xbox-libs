// The sound library: the hardware side of buffers: where their samples are, and playing them (from another source file than the
// voices: the compiler did not see the bodies of what is called).
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C" void *memset(void *, int, unsigned int);

inline void wait_for_room(dword count) { while (APU(0x20010) >> 2 < count) {} }

// ---- buffers

void c_hardware_buffer::function_3824ee(dword offset)
{
	dword page;
	c_irql_lock lock;
	if (settings->flags & 0x180000)
	{
		offset = (dword)settings->data & 0xfff;
		page = 0x7ff;
	}
	else
	{
		offset += (dword)settings->data & 0xfff;
		page = pages->first + (offset >> 12);
		offset &= 0xfff;
	}
	address = page << 12 | offset;
}

void c_hardware_buffer::function_382560()
{
	function_382dd2(0);
	function_381e0e();
	if (flags & 0x100)
	{
		function_3824ea(&flags, 0xfeff);
		if (pages)
		{
			processor->pages.function_38085d(pages);
			pages = 0;
		}
	}
}

// how: 1 = plays the loop, 2 = from its start
void c_hardware_buffer::function_3825a3(dword how)
{
	{
		dword first, last;
		c_irql_lock lock;
		if (how & 1)
		{
			dword *control = &field_14;
			*control |= 0x2000000;
			c_buffer_settings *loop = settings;
			dword start = loop->loop_start;
			first = function_37f425(start);
			last = function_37f425(loop->loop_length + start);
			function_3808be(&flags, 0x200);
		}
		else
		{
			field_14 &= ~0x2000000;
			first = 0;
			last = function_37f425(settings->play_length);
			function_3824ea(&flags, 0xfdff);
		}
		dword step = settings->format.bits * 2 / 8;
		last--;
		wait_for_room(voice_count * 8);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(0x202f8) = voices[i];
			APU(0x202fc) = 1;
			dword value = field_14;
			if (i)
				value |= 0x400000;
			APU(0x20304) = value;
			APU(0x203a0) = address + i * step;
			APU(0x203dc) = last;
			APU(0x203a4) = first;
			if (how & 2)
				APU(0x203d8) = 0;
			APU(0x202fc) = 0;
		}
	}
	function_382303();
	stop_timer(1);
}

// starts at a position: plays silence until the voice runs, then sets the position and the volume
void c_hardware_buffer::function_3826e4(dword position, dword how)
{
	dword volumes[9];
	memset(volumes, 0xff, sizeof(volumes));
	dword i;
	c_irql_level level;
	level.function_379c90();
	field_14 |= 0x2000000;
	wait_for_room(voice_count * 10);
	for (i = 0; i < voice_count; i++)
	{
		APU(0x202f8) = voices[i];
		APU(0x202fc) = 1;
		dword value = field_14;
		if (i)
			value |= 0x400000;
		APU(0x20304) = value;
		APU(0x20360) = volumes[i];
		APU(0x20364) = volumes[i + 3];
		APU(0x20368) = volumes[i + 6];
		APU(0x203a0) = address;
		APU(0x203dc) = 0x20;
		APU(0x203a4) = 0;
		APU(0x202fc) = 0;
	}
	level.function_379cb2();
	function_382303();
	while (data_3872b0[voices[voice_count - 1]].field_00[21] & 0x100000) {}
	function_3825a3(how);
	level.function_379c90();
	function_380b97(volumes);
	dword samples = function_37f425(position);
	wait_for_room(voice_count * 7);
	for (i = 0; i < voice_count; i++)
	{
		APU(0x202f8) = voices[i];
		APU(0x202fc) = 1;
		APU(0x20360) = volumes[i];
		APU(0x20364) = volumes[i + 3];
		APU(0x20368) = volumes[i + 6];
		APU(0x203d8) = samples;
		APU(0x202fc) = 0;
	}
	level.function_379cb2();
}
