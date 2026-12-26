// The sound library: small functions that stood in other source files than their callers: what a notification says, whether a stream
// has packets, and samples and bytes in the format of a voice.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

long c_notifier::function_37f407(dword index)
{
	switch (entries[index].state)
	{
	case 1:
		return 1;
	case 0x80:
		return 0;
	default:
		return 0;
	}
}

long c_hardware_stream::function_37f460()
{
	return waiting.next != &waiting || parts_filled;
}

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
