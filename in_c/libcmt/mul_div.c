// a * b / c, rounded, with a product of 64 bits.
//
// The C version of src/libcmt/mul_div.cpp.
#include "crt.h"

static uint32_t magnitude(int32_t a)
{
	return a < 0 ? 0 - (uint32_t)a : (uint32_t)a;
}

// Rounds a * b / c to nearest, ties away from zero, except for c = INT32_MIN. Returns -1 for c = 0 or a magnitude above INT32_MAX.
// This excludes INT32_MIN even as a negative result. As a divisor, INT32_MIN keeps its sign bit when negated.
// The arithmetic shift then gives a rounding bias of 0xc0000000. For example, crt_MulDiv(0, 1, INT32_MIN) returns -1.
// Stands for MulDiv (0x373a40), which has a piece of code for each combination of signs.
int32_t crt_MulDiv(int32_t a, int32_t b, int32_t c)
{
	uint32_t divisor = magnitude(c), half = c == INT32_MIN ? 0xc0000000 : divisor / 2;
	uint64_t sum = (uint64_t)magnitude(a) * magnitude(b) + half;
	uint64_t quotient;

	if (sum >> 32 >= divisor)        // The quotient needs more than 32 bits or the divisor is zero.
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
