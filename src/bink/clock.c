// The clock of the movie player: a fast counter (QueryPerformanceCounter), corrected by a slow one (GetTickCount) when the two
// move apart.
// @flags /O2
#include "bink_lib.h"
#include "win32_functions.h"

int __cdecl abs(int);
#pragma intrinsic(abs)

s32 __stdcall QueryPerformanceFrequency(__int64 *frequency);    // src/xapilib/time.cpp
s32 __stdcall QueryPerformanceCounter(__int64 *counter);        // src/xapilib/time.cpp

#define k_most_difference 200                // milliseconds that the two may move apart from one call to the next
#define k_went_back 0xc0000000               // two times are subtracted without a sign: a result above this is a step back

static s32 g_clock_unread = 1;               // 1 = the clock was not read yet
static s32 g_clock_correction;               // milliseconds that are added to the time of the fast counter
static __int64 g_clock_frequency;            // of the fast counter, per second; 0 = there is none
static __int64 g_clock_start;                // its first reading
static u32 g_clock_last_time;                // the last result
static u32 g_clock_last_ticks;               // GetTickCount at that time

// Returns the time in milliseconds. With the fast counter it is the time since the first call, which returns 0. If the counter
// has moved away from GetTickCount by more than 200 ms since the last result, that difference is made good at once. A step back
// is not passed on: the last result is returned again, and the next call still compares with the readings of that result. Without
// a fast counter, which this console always has, the result is that of GetTickCount. Either way it begins at 0 again after 2^32
// ms, just under 50 days. Unsigned subtraction still works across zero for intervals shorter than that period.
// @retail 0x3e4560
u32 __stdcall movie_get_time(void)
{
	__int64 now;
	u32 ticks, time;
	s32 slow, fast, behind;

	if (g_clock_unread)
	{
		g_clock_unread = 0;
		if (QueryPerformanceFrequency(&g_clock_frequency))
		{
			QueryPerformanceCounter(&g_clock_start);
			g_clock_last_time = 0;
			g_clock_last_ticks = GetTickCount();
			return 0;
		}
		g_clock_frequency = 0;
	}
	else if (g_clock_frequency != 0)
	{
		QueryPerformanceCounter(&now);
		ticks = GetTickCount();
		time = (u32)((unsigned __int64)((now - g_clock_start) * 1000) / (unsigned __int64)g_clock_frequency) + g_clock_correction;
		// how far each of the two has moved since the last result
		slow = ticks - g_clock_last_ticks;
		fast = time - g_clock_last_time;
		if (abs(slow - fast) > k_most_difference)
		{
			behind = slow - fast;
			g_clock_correction += behind;
			time += behind;
		}
		if (time - g_clock_last_time > k_went_back)
			return g_clock_last_time;
		g_clock_last_ticks = ticks;
		g_clock_last_time = time;
		return time;
	}
	return GetTickCount();
}
