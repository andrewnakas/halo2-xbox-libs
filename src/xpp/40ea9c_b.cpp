// The host controller's driver: small helpers of 40ea9c.cpp and its neighbours.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __stdcall function_40ebf0(s_transfer_descriptor *descriptor)
{
	descriptor->next = -1;
	descriptor->unknown_1f = 0xff;
	descriptor->free = data_55f000.descriptors;
	data_55f000.descriptors = descriptor;
}

dword __fastcall function_40ec9a(dword count, dword value)
{
	dword result = 0;
	for (dword i = 0; i < count; i++)
	{
		result = result * 2 + (value & 1);
		value >>= 1;
	}
	return result;
}

void *__stdcall function_40f866()
{
	void *block = data_55f000.isochronous_endpoints;
	if (block != 0)
		data_55f000.isochronous_endpoints = *(void **)block;
	return block;
}

dword __fastcall function_40f112(s_host *host)
{
	dword high = host->frame_high;
	dword frame = host->shared->frame;
	return whole_frame(frame, high);
}
