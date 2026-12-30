// Chat codec: random numbers for the phases of what is not voiced.
// @flags /O2
#include "chat_codec.h"

// Returns the next random number, seed * 16807 modulo 2^31 - 1, which is also the new seed. The seed is 1 to 2^31 - 2; the decoder begins
// with 1.
// @retail 0x36c430
int random_next(int *seed)
{
	dword high, low;

	low = *seed;
	high = ((int)low >> 16) * 16807;
	low = (low & 0xffff) * 16807;
	low += (high & 0x7fff) << 16;
	high >>= 15;
	low = (low & 0x7fffffff) + (low >> 31);
	high += low;
	high = (high >> 31) + high;
	high &= 0x7fffffff;
	*seed = high;
	return high;
}
