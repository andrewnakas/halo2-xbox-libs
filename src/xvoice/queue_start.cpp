// The time from which all packet queues count their periods. Not in packet_queue.cpp, or the compiler puts the function into
// its caller.
// @flags /O1 /Oi
#include "xhv_lib.h"

// Notes the time and the packet time of the first queue that starts, both in ms; once a time other than 0 is noted it does nothing. Each queue
// then moves its own start to a whole number of these packet times after the first one, see round_to_common_start.
// @retail 0x336236
void __stdcall c_packet_queue::set_common_start(ULONGLONG time, DWORD period)
{
	if (0 == g_first_queue_start)
	{
		g_first_queue_start = time;
		g_first_queue_period = period;
	}
}
