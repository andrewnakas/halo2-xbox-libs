// Host controller: the free lists, and small helpers. A file of its own: the callers do not see these functions.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Puts a transfer descriptor into the free list.
void __stdcall free_descriptor_40ebf0(s_transfer_descriptor *descriptor)
{
	descriptor->next = -1;
	descriptor->unknown_1f = 0xff;
	descriptor->free = host_memory_55f000.descriptors;
	host_memory_55f000.descriptors = descriptor;
}

// The lowest `count` bits in reverse order.
dword __fastcall reverse_bits_40ec9a(dword count, dword value)
{
	dword result = 0;
	for (dword i = 0; i < count; i++)
	{
		result = result * 2 + (value & 1);
		value >>= 1;
	}
	return result;
}

// The number of the current frame in 32 bits.
dword __fastcall current_frame_40f112(s_host *host)
{
	dword high = host->frame_high;
	dword frame = host->shared->frame;
	return whole_frame(frame, high);
}

void *__stdcall take_isochronous_block_40f866()
{
	void *block = host_memory_55f000.isochronous_endpoints;
	if (block != 0)
		host_memory_55f000.isochronous_endpoints = *(void **)block;
	return block;
}

// Takes a transfer descriptor from the free list.
s_transfer_descriptor *__stdcall take_descriptor_40fec2(byte index)
{
	s_transfer_descriptor *descriptor = host_memory_55f000.descriptors;
	if (descriptor != 0)
		host_memory_55f000.descriptors = descriptor->free;
	descriptor->control.isochronous = 0;
	descriptor->unknown_1f = index;
	return descriptor;
}

// Reserves descriptors for a control request; false if there are not enough.
byte __stdcall take_control_descriptors_40fee2(word count)
{
	long result;
	if (host_memory_55f000.control_left < count)
		result = 0;
	else
	{
		host_memory_55f000.control_left -= count;
		result = 1;
	}
	return (byte)result;
}

// The same for a bulk request.
byte __stdcall take_bulk_descriptors_40ff01(word count)
{
	long result;
	if (host_memory_55f000.bulk_left < count)
		result = 0;
	else
	{
		host_memory_55f000.bulk_left -= count;
		result = 1;
	}
	return (byte)result;
}
