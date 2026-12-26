// Low-rate speech codec: random numbers, the remainder of seed * 16807 divided by 2^31 - 1.
// @flags /O2
#include "nelly_lib.h"

int NuRand(int *seed)
{
	dword high = (*seed >> 16) * 16807;
	dword low = (*seed & 0xffff) * 16807;

	low += (high & 0x7fff) << 16;
	high >>= 15;
	high += low >> 31;
	low &= 0x7fffffff;
	high += low;
	*seed = (high + (high >> 31)) & 0x7fffffff;
	return *seed;
}
