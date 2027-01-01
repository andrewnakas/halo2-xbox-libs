// 64-bit arithmetic using 32-bit halves, as in src/libcmt/long_integers.cpp. Start with divide_64.
// A port can usually use C operators. These routines also define shifts by 64 or more and INT64_MIN divided by -1.
// All division and remainder functions require a nonzero divisor.
#include "crt.h"

static uint32_t low_half(uint64_t a)
{
	return (uint32_t)a;
}

static uint32_t high_half(uint64_t a)
{
	return (uint32_t)(a >> 32);
}

// Returns the low 64 bits of a * b, which are the same with and without sign. The product of the two high halves lies above them.
// Stands for _allmul (0x320bd0).
uint64_t multiply_64(uint64_t a, uint64_t b)
{
	uint32_t middle = high_half(a) * low_half(b) + low_half(a) * high_half(b);

	return (uint64_t)low_half(a) * low_half(b) + ((uint64_t)middle << 32);
}

// Returns the unsigned quotient a / b and stores the remainder in *remainder.
// Stands for _aulldiv (0x320d00), _aullrem (0x372c70) and _aulldvrm (0x3281a0), which returns both.
uint64_t divide_64(uint64_t a, uint64_t b, uint64_t *remainder)
{
	uint64_t shifted_a = a, shifted_b = b, low, high;
	uint32_t quotient;

	if (high_half(b) == 0)
	{
		// As with pencil and paper, in two digits: the high half first, then what remains of it with the low half behind it.
		uint32_t divisor = low_half(b), first_digit = high_half(a) / divisor;
		uint64_t rest = (uint64_t)(high_half(a) % divisor) << 32 | low_half(a);

		*remainder = rest % divisor;
		return (uint64_t)first_digit << 32 | low_half(rest / divisor);
	}

	// Shift both operands until the divisor fits in 32 bits. The quotient fits too. Discarding low bits can make it
	// one too high. Check against the full dividend, including any carry past bit 63 in the product.
	while (high_half(shifted_b) != 0)
	{
		shifted_a >>= 1;
		shifted_b >>= 1;
	}
	quotient = low_half(shifted_a / low_half(shifted_b));
	low = (uint64_t)quotient * low_half(b);
	high = (uint64_t)quotient * high_half(b) + high_half(low);
	if (high > UINT32_MAX || (high << 32 | low_half(low)) > a)
	{
		quotient--;
	}
	*remainder = a - multiply_64(quotient, b);
	return quotient;
}

static uint64_t magnitude(int64_t a)
{
	return a < 0 ? 0 - (uint64_t)a : (uint64_t)a;
}

// Returns a / b with sign, rounded toward zero. INT64_MIN / -1, which has no room in 64 bits, gives INT64_MIN.
// Stands for _alldiv (0x320d70).
int64_t divide_signed_64(int64_t a, int64_t b)
{
	uint64_t remainder, quotient = divide_64(magnitude(a), magnitude(b), &remainder);

	return (int64_t)((a < 0) != (b < 0) ? 0 - quotient : quotient);
}

// Returns the signed remainder. A nonzero remainder has the sign of a. INT64_MIN % -1 gives 0 here.
// Stands for _allrem (0x373150).
int64_t remainder_signed_64(int64_t a, int64_t b)
{
	uint64_t remainder;

	divide_64(magnitude(a), magnitude(b), &remainder);
	return (int64_t)(a < 0 ? 0 - remainder : remainder);
}

// Shifts to the left. Other than in C, 64 bits and more are allowed and leave 0.
// Stands for _allshl (0x3732b0).
uint64_t shift_left_64(uint64_t a, unsigned char bits)
{
	return bits < 64 ? a << bits : 0;
}

// Shifts to the right without sign: zeros come in. 64 bits and more leave 0.
// Stands for _aullshr (0x372c50).
uint64_t shift_right_64(uint64_t a, unsigned char bits)
{
	return bits < 64 ? a >> bits : 0;
}

// Shifts to the right with sign: copies of the sign come in. 64 bits and more leave 0 or -1.
// Stands for _allshr (0x372cf0).
int64_t shift_right_signed_64(int64_t a, unsigned char bits)
{
	if (bits > 63)
	{
		bits = 63;
	}
	// For a negative input, invert before and after the unsigned shift to fill with ones.
	return a < 0 ? (int64_t)~(~(uint64_t)a >> bits) : (int64_t)((uint64_t)a >> bits);
}
