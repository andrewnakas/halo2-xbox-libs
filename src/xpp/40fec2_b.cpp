// The host controller's driver: the pool of transfer descriptors.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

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
