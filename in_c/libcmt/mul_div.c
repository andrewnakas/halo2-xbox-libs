// a * b / c, rounded, with a product of 64 bits.
//
// The C version of src/libcmt/mul_div.cpp.
#include "crt.h"

static uint32_t magnitude(int32_t a)
{
	return a < 0 ? 0 - (uint32_t)a : (uint32_t)a;
}

// Returns a * b / c with 64 bits in between, rounded to the nearest number, from the middle away from 0. Returns -1 if the result does not fit or
// c is 0. As in the original it takes a result of -2147483648 as one that does not fit, although it does; and as c this number spoils the
// rounding, because its half comes out as c000 0000h: crt_MulDiv(0, 1, -2147483648) is -1 and not 0.
// Stands for MulDiv (0x373a40), which has a piece of code for each combination of signs.
int32_t crt_MulDiv(int32_t a, int32_t b, int32_t c)
{
	uint32_t divisor = magnitude(c), half = c == INT32_MIN ? 0xc0000000 : divisor / 2;
	uint64_t sum = (uint64_t)magnitude(a) * magnitude(b) + half;
	uint64_t quotient;

	if (sum >> 32 >= divisor)        // the quotient would have more than 32 bits; also for a c of 0
	{
		return -1;
	}
	quotient = sum / divisor;
	if (quotient > INT32_MAX)
	{
		return -1;
	}
	return ((a < 0) != (b < 0)) != (c < 0) ? -(int32_t)quotient : (int32_t)quotient;
}
