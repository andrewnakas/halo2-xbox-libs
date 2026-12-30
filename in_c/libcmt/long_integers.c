// Multiplication, division, remainder and shifts of 64-bit numbers on a processor that calculates with 32 bits.
//
// The C version of src/libcmt/long_integers.cpp. The period's compiler calls these functions where a program has such numbers. Another compiler
// has its own, so a port writes a * b, a / b, a % b and the shifts. Only where C does not say what comes out does it need these functions: here
// INT64_MIN / -1 is INT64_MIN and the remainder 0, where a processor may stop the program, and a shift may be by 64 bits or more. Otherwise they are
// here for how it is done. They use only steps that the processor has: the product of two 32-bit numbers with 64 bits, and a 64-bit number divided by
// one of 32 bits if the quotient fits into 32 bits.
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

// Returns a / b without sign, and the remainder. b must not be 0: division by zero is an exception of the processor in the original, and C does not
// say what happens.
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

	// Here the quotient has 32 bits at most. Both numbers are shifted to the right until b fits into 32 bits; what gets lost of b makes the
	// quotient right or one too high. A multiplication with the whole b tells which.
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

// Returns a % b with sign. The result has the sign of a.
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
	return a < 0 ? (int64_t)~(~(uint64_t)a >> bits) : (int64_t)((uint64_t)a >> bits);
}
