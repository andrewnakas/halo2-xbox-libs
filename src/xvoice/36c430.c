// Low-rate speech codec: random numbers, the remainder of seed * 16807 divided by 2^31 - 1.
// @flags /O2
#include "nelly_lib.h"

int NuRand(int *seed)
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
