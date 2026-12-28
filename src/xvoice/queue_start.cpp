// The start time that all packet queues share. Not in packet_queue.cpp, or the compiler puts the function into its caller.
// @flags /O1 /Oi
#include "xhv_lib.h"

// Notes when the first of all queues has started, and its period, both in ms; the later ones follow it.
// @retail 0x336236
void __stdcall c_packet_queue::set_common_start(ULONGLONG time, DWORD period)
{
	if (0 == g_first_queue_start)
	{
		g_first_queue_start = time;
		g_first_queue_period = period;
	}
}
