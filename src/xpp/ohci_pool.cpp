// Host controller: the free lists of descriptors and isochronous blocks, and small helpers. Begin with
// ohci_reserve_control_descriptors and ohci_take_descriptor: a transfer first reserves as many descriptors as it needs, and
// then takes them one by one. The functions stand in a file of their own because the callers must not see their bodies: the
// compiler would use what it learns from them and make other code.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define k_tag_free 0xff                   // s_transfer_descriptor::allocation_tag

// Puts a transfer descriptor into the free list. This does not end its reservation; ohci_descriptor_freed does.
// @retail 0x40ebf0
void __stdcall ohci_free_descriptor(s_transfer_descriptor *descriptor)
{
	descriptor->next = -1;
	descriptor->allocation_tag = k_tag_free;
	descriptor->free = g_host_memory.descriptors;
	g_host_memory.descriptors = descriptor;
}

// Returns the lowest `count` bits of a number in reverse order.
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

// Returns the number of the current frame in 32 bits.
// @retail 0x40f112
dword __fastcall ohci_current_frame(s_host *host)
{
	dword high = host->frame_high;
	dword frame = host->shared->frame;
	return whole_frame(frame, high);
}

// Takes a block for an isochronous endpoint, which is its ring with the endpoint behind it; 0 if there is none left.
// @retail 0x40f866
void *__stdcall ohci_take_isochronous_block()
{
	void *block = g_host_memory.isochronous_endpoints;
	if (block != 0)
		g_host_memory.isochronous_endpoints = *(void **)block;
	return block;
}

// Takes a transfer descriptor out of the free list. There must be one, because with an empty list this writes to address 0;
// that is why requests reserve theirs first. `tag` notes who has it, see s_transfer_descriptor::allocation_tag.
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

// Takes `count` off what is left; returns 0 and takes nothing if that is less.
__forceinline byte reserve(word &left, word count)
{
	long result;
	if (left < count)
		result = 0;
	else
	{
		left -= count;
		result = 1;
	}
	return (byte)result;
}

// Reserves descriptors for a control request; returns 0 and reserves none if there are not enough.
// @retail 0x40fee2
byte __stdcall ohci_reserve_control_descriptors(word count)
{
	return reserve(g_host_memory.control_left, count);
}

// Reserves descriptors for a bulk request; returns 0 and reserves none if there are not enough. Bulk and control requests have
// shares of their own, so that they cannot block each other.
// @retail 0x40ff01
byte __stdcall ohci_reserve_bulk_descriptors(word count)
{
	return reserve(g_host_memory.bulk_left, count);
}
