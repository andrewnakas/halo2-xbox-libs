// Whole numbers from text (atol), random numbers (rand, srand), and the time. The functions have nothing to do with each other.
// @flags /O1
#include "crt_lib.h"
#include <time.h>

extern "C" int __cdecl _ismbcspace(unsigned int);

// the value of a digit, -1 for any other character
#define DIGIT(c) ((c) >= '0' && (c) <= '9' ? (c) - '0' : -1)

enum { k_random_factor = 214013, k_random_step = 2531011 };
const __int64 k_start_of_1970 = 116444736000000000;    // in 100 ns since 1601
enum { k_time_units_per_second = 10000000 };

// The number at the start of a text, after spaces and a sign. 0 if there is none; a number that is too large is not noticed.
// @retail 0x3216e3
extern "C" long __cdecl atol(const char *text)
{
	int c, sign;
	long total;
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
	if (sign == '-')
		return -total;
	return total;
}

// The same as int, with the same limits.
// @retail 0x32173b
extern "C" int __cdecl atoi(const char *text)
{
	return atol(text);
}

// The same with 64 bits.
// @retail 0x321740
extern "C" __int64 __cdecl _atoi64(const char *text)
{
	int c, sign;
	__int64 total;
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
	if (sign == '-')
		return -total;
	return total;
}

// Sets the start of this thread's random numbers.
// @retail 0x321f68
extern "C" void __cdecl srand(unsigned int seed)
{
	_getptd()->random_seed = seed;
}

// The next random number of this thread, 0..32767.
// @retail 0x321f75
extern "C" int __cdecl rand()
{
	s_thread_data *thread = _getptd();
	return ((thread->random_seed = thread->random_seed * k_random_factor + k_random_step) >> 16) & 0x7fff;
}

// The seconds since the start of 1970, universal time; also stored in *result unless that is 0.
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
