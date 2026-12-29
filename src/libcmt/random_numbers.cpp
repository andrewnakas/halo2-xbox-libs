// Random numbers: rand and srand. Each thread has a sequence of its own, and its seed says how far the thread has come in it.
// @flags /O1
#include "crt_lib.h"

enum { k_random_factor = 214013, k_random_step = 2531011 };

// Sets from where the random numbers of this thread go on. The same seed gives the same numbers again.
// @retail 0x321f68
extern "C" void __cdecl srand(unsigned int seed)
{
	_getptd()->random_seed = seed;
}

// Returns the next random number of this thread, from 0 to RAND_MAX, which is 32767: the bits 16 to 30 of the new seed.
// @retail 0x321f75
extern "C" int __cdecl rand()
{
	s_thread_data *thread = _getptd();
	return ((thread->random_seed = thread->random_seed * k_random_factor + k_random_step) >> 16) & RAND_MAX;
}
