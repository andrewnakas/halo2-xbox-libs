// The clock for programs whose runs have to be the same each time: it only goes on while all threads wait, or by a fixed time at each look at it if a run asks for
// that. native/build.py says with `asked` that the linker puts these functions in the place of those of the PC's own system (native/pc/system.h).
#include "../system.h"

void stop_with(const char *why, dword value);           // native/pc/log.cpp: ends the program, and the log says why
const int64 k_date = 127000000000000000LL;              // when each run begins, as START in native/system/tests/system_kernel.py: in 2003
const int64 k_second = 10000000;                        // in units of 100 ns
static int64 g_now;
int64 g_time_of_a_look;                                 // so far the clock goes on at each look, as on a PC that has much else to do between two of them

extern "C"
{
	int64 __wrap_system_time() { return g_now += g_time_of_a_look; }
	int64 __wrap_system_date() { return k_date + g_now; }
	void __real_system_sleep(int64 time);
	void __wrap_system_sleep(int64 time)
	{
		if (time <= 0)                                  // a negative delay can become a long unsigned wait on Windows
			stop_with("the kernel wants to rest for no time, or for less", 0);
		g_now += time;
		if (time >= k_second)                           // so that a file that is written after a long time has another time on the disk of the PC, too
			__real_system_sleep(k_second / 50);
	}
	void __wrap_system_call_each_millisecond(void (*)()) {}
}
