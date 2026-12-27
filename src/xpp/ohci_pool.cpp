// Host controller: the free lists, and small helpers. A file of its own: the callers do not see these functions.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Puts a transfer descriptor into the free list.
// @retail 0x40ebf0
void __stdcall ohci_free_descriptor(s_transfer_descriptor *descriptor)
{
	descriptor->next = -1;
	descriptor->unknown_1f = 0xff;
	descriptor->free = g_host_memory.descriptors;
	g_host_memory.descriptors = descriptor;
}

// The lowest `count` bits in reverse order.
// @retail 0x40ec9a
dword __fastcall ohci_reverse_bits(dword count, dword value)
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
// @retail 0x40f112
dword __fastcall ohci_current_frame(s_host *host)
{
	dword high = host->frame_high;
	dword frame = host->shared->frame;
	return whole_frame(frame, high);
}

// @retail 0x40f866
void *__stdcall ohci_take_isochronous_block()
{
	void *block = g_host_memory.isochronous_endpoints;
	if (block != 0)
		g_host_memory.isochronous_endpoints = *(void **)block;
	return block;
}

// Takes a transfer descriptor from the free list.
// @retail 0x40fec2
s_transfer_descriptor *__stdcall ohci_take_descriptor(byte index)
{
	s_transfer_descriptor *descriptor = g_host_memory.descriptors;
	if (descriptor != 0)
		g_host_memory.descriptors = descriptor->free;
	descriptor->control.isochronous = 0;
	descriptor->unknown_1f = index;
	return descriptor;
}

// Reserves descriptors for a control request; false if there are not enough.
// @retail 0x40fee2
byte __stdcall ohci_take_control_descriptors(word count)
{
	long result;
	if (g_host_memory.control_left < count)
		result = 0;
	else
	{
		g_host_memory.control_left -= count;
		result = 1;
	}
	return (byte)result;
}

// The same for a bulk request.
// @retail 0x40ff01
byte __stdcall ohci_take_bulk_descriptors(word count)
{
	long result;
	if (g_host_memory.bulk_left < count)
		result = 0;
	else
	{
		g_host_memory.bulk_left -= count;
		result = 1;
	}
	return (byte)result;
}
