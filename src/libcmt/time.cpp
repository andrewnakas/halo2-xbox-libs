// The time as the C library gives it, in seconds since the start of 1970.
// @flags /O1
#include "crt_lib.h"
#include <time.h>

const __int64 k_start_of_1970 = 116444736000000000;    // in 100 ns since the start of 1601, as the system counts
enum { k_time_units_per_second = 10000000 };           // a unit is 100 ns

// Returns the seconds since the start of 1970, universal time, and stores them in *result too unless `result` is null.
// @retail 0x321aae
extern "C" time_t __cdecl time(time_t *result)
{
	unsigned __int64 now;
	GetSystemTimeAsFileTime(&now);
	time_t seconds = (time_t)((now - k_start_of_1970) / k_time_units_per_second);
	if (result)
		*result = seconds;
	return seconds;
}
