// The host controller's driver: the pool of transfer descriptors.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

s_transfer_descriptor *__stdcall function_40fec2(byte index)
{
	s_transfer_descriptor *descriptor = data_55f000.descriptors;
	if (descriptor != 0)
		data_55f000.descriptors = descriptor->free;
	descriptor->control.isochronous = 0;
	descriptor->unknown_1f = index;
	return descriptor;
}

byte __stdcall function_40fee2(word count)
{
	long result;
	if (data_55f000.field_22 < count)
		result = 0;
	else
	{
		data_55f000.field_22 -= count;
		result = 1;
	}
	return (byte)result;
}

byte __stdcall function_40ff01(word count)
{
	long result;
	if (data_55f000.field_26 < count)
		result = 0;
	else
	{
		data_55f000.field_26 -= count;
		result = 1;
	}
	return (byte)result;
}
