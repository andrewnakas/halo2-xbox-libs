// Host controller: the free lists, and small helpers. Begin with ohci_take_control_descriptors and ohci_take_descriptor: a transfer is
// reserved its descriptors first and then takes them. A file of its own: the callers must not see these bodies, or the compiler would
// use what it learns from them.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define k_tag_free 0xff

// Puts a transfer descriptor into the free list. Those who had reserved it count it as free themselves (ohci_descriptor_done).
// @retail 0x40ebf0
void __stdcall ohci_free_descriptor(s_transfer_descriptor *descriptor)
{
	descriptor->next = -1;
	descriptor->allocation_tag = k_tag_free;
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

// Takes a block for an isochronous endpoint, its ring and the endpoint itself; 0 if there is none left.
// @retail 0x40f866
void *__stdcall ohci_take_isochronous_block()
{
	void *block = g_host_memory.isochronous_endpoints;
	if (block != 0)
		g_host_memory.isochronous_endpoints = *(void **)block;
	return block;
}

// Takes a transfer descriptor from the free list. There must be one: with an empty list it would write to address 0. That is why the
// requests reserve theirs first. `tag` tells who has it, see allocation_tag.
// @retail 0x40fec2
s_transfer_descriptor *__stdcall ohci_take_descriptor(byte tag)
{
	s_transfer_descriptor *descriptor = g_host_memory.descriptors;
	if (descriptor != 0)
		g_host_memory.descriptors = descriptor->free;
	descriptor->control.isochronous = 0;
	descriptor->allocation_tag = tag;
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

// Reserves descriptors for a bulk request; false if there are not enough. Bulk and control requests have their own shares.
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
