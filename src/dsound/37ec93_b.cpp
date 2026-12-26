// The sound library: two small questions about a voice's notifications and packets (from other source files than their callers).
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
