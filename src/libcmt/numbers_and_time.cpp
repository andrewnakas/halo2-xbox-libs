// Three small subjects that have nothing to do with each other: whole numbers from text (atol), random numbers (rand), and the
// time (time).
// @flags /O1
#include "crt_lib.h"
#include <time.h>

extern "C" int __cdecl _ismbcspace(unsigned int);

// the value of a digit, -1 for any other character
#define DIGIT(c) ((c) >= '0' && (c) <= '9' ? (c) - '0' : -1)

enum { k_random_factor = 214013, k_random_step = 2531011 };
const __int64 k_start_of_1970 = 116444736000000000;    // in 100 ns since 1601
enum { k_time_units_per_second = 10000000 };

// What atol and _atoi64 share: reads the decimal number at the start of a text into `total`, without its sign. Spaces and one sign may
// stand in front of it. Returns true if the sign is a minus. `total` is 0 if there is no number.
template <class number> __forceinline bool read_number(const char *text, number &total)
{
	int c, sign;
	while (_ismbcspace((unsigned char)*text))
		text++;
	c = (unsigned char)*text++;
	sign = c;
	if (c == '-' || c == '+')
		c = (unsigned char)*text++;
	total = 0;
	while ((c = DIGIT(c)) != -1)
	{
		total = 10 * total + c;
		c = (unsigned char)*text++;
	}
	return sign == '-';
}

// Returns the decimal number at the start of a text; spaces and one sign may stand in front of it. Returns 0 if there is none. A number
// that is too large is not noticed: only its lowest 32 bits come back.
// @retail 0x3216e3
extern "C" long __cdecl atol(const char *text)
{
	long total;
	if (read_number(text, total))
		return -total;
	return total;
}

// The same as atol: an int is as large as a long here.
// @retail 0x32173b
extern "C" int __cdecl atoi(const char *text)
{
	return atol(text);
}

// The same as atol for a number of 64 bits.
// @retail 0x321740
extern "C" __int64 __cdecl _atoi64(const char *text)
{
	__int64 total;
	if (read_number(text, total))
		return -total;
	return total;
}

// Sets from where the random numbers of this thread go on. The same seed gives the same numbers again.
// @retail 0x321f68
extern "C" void __cdecl srand(unsigned int seed)
{
	_getptd()->random_seed = seed;
}

// Returns the next random number of this thread, 0..32767.
// @retail 0x321f75
extern "C" int __cdecl rand()
{
	s_thread_data *thread = _getptd();
	return ((thread->random_seed = thread->random_seed * k_random_factor + k_random_step) >> 16) & 0x7fff;
}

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
