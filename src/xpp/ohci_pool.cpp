// Host controller: the free lists of descriptors and isochronous blocks, and small helpers. Begin with
// ohci_reserve_control_descriptors and ohci_take_descriptor: a transfer first reserves as many descriptors as it needs and then
// takes them one by one. The functions are in a file of their own because the compiler must not see their bodies when it
// compiles the callers: it would use what it learns from them and make other code.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define k_tag_free 0xff                   // s_transfer_descriptor::allocation_tag
#define k_no_link 0xffffffff              // s_transfer_descriptor::next of a free descriptor. The free list goes on in `free`; nothing reads this

// Puts a transfer descriptor into the free list. The number of reserved descriptors stays as it is: for a packet the caller
// calls ohci_descriptor_freed, too, and for the 8 bytes of a setup packet it adds one to control_left. The unused descriptor at
// the end of an endpoint's list is not reserved by any request.
// @retail 0x40ebf0
void __stdcall ohci_free_descriptor(s_transfer_descriptor *descriptor)
{
	descriptor->next = k_no_link;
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

// Returns the number of the current frame in 32 bits, see whole_frame.
// @retail 0x40f112
dword __fastcall ohci_current_frame(s_host *host)
{
	dword high = host->frame_high;
	dword frame = host->shared->frame;
	return whole_frame(frame, high);
}

// Takes a free block for an isochronous endpoint, which is its ring with the endpoint after it. Returns 0 if there is none.
// @retail 0x40f866
void *__stdcall ohci_take_isochronous_block()
{
	void *block = g_host_memory.isochronous_endpoints;
	if (block != 0)
		g_host_memory.isochronous_endpoints = *(void **)block;
	return block;
}

// Takes a transfer descriptor out of the free list. There must be one: with an empty list this would write through a null
// pointer. That is why requests reserve theirs first. `tag` notes who has it, see s_transfer_descriptor::allocation_tag.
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

// Takes `count` from `left` and returns 1, or returns 0 and changes nothing if there is less.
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

// Reserves `count` descriptors for a control request. Returns 1, or 0 if there are not enough; then none is reserved.
// @retail 0x40fee2
byte __stdcall ohci_reserve_control_descriptors(word count)
{
	return reserve(g_host_memory.control_left, count);
}

// Reserves `count` descriptors for a bulk request. Returns 1, or 0 if there are not enough; then none is reserved. Bulk and
// control requests have shares of their own, so that they cannot block each other.
// @retail 0x40ff01
byte __stdcall ohci_reserve_bulk_descriptors(word count)
{
	return reserve(g_host_memory.bulk_left, count);
}
