// The C library: floating point numbers from and to text (float_to_text.cpp, text_to_float.cpp, float_80_bits.cpp).
//
// Words:
//   the fraction       the digits of a floating point number in binary, 1.xxx... for a normal number, without its exponent
//   the long form      how a number is kept between text and double (s_long_double): 12 bytes, 80 bits of them the fraction. The
//                      floating point unit works with numbers of 10 bytes (s_long_double_10), whose fraction has 64 bits; with the 16
//                      more less is lost by rounding
//   a denormal number  one so small that its exponent cannot be stored: the fraction begins with zeros, so that it has fewer digits
//
// Where the fraction is separate, in an array of three longs (text_to_float.cpp), the highest long is the first, and bits are counted
// from 0, the highest bit of that long. In u_long_double::parts the lowest long is the first.
#pragma once
#include "crt_format.h"
#include "crt_math.h"
#include "layout_checks.h"

#pragma pack(push, 2)
struct s_long_double              // 12 bytes: the long form of a number
{
	unsigned short extra;         // 0x0: 16 more bits of the fraction, below the 64 of the unit
	unsigned long low;            // 0x2
	unsigned long high;           // 0x6: its highest bit is the one before the point
	unsigned short exponent;      // 0xa: plus k_long_double_bias; the highest bit is the sign
};
CHECK_SIZE(s_long_double, 0xc);

struct s_long_double_10           // a number as the floating point unit has it
{
	unsigned long low;            // 0x0
	unsigned long high;           // 0x4: top bit is the digit before the binary point
	unsigned short exponent;      // 0x8: biased by k_long_double_bias, with the sign in bit 15
};
CHECK_SIZE(s_long_double_10, 0xa);
#pragma pack(pop)

union u_long_double               // the long form seen in other ways
{
	s_long_double number;
	unsigned long parts[3];
	unsigned short words[6];
	unsigned char bytes[12];
};
CHECK_SIZE(u_long_double, 0xc);

#define k_max_printed_digits 21

struct s_float_text               // a number in decimal digits, from $I10_OUTPUT
{
	short exponent;               // 0x0: the decimal point is after this many digits; 0 or less: in front, with so many zeros in between
	char sign;                    // 0x2: '-' or ' '
	char length;                  // 0x3: of the digits, without the 0 after them
	char digits[k_max_printed_digits + 1];    // 0x4: with a 0 after them
};
CHECK_SIZE(s_float_text, 0x1a);

struct s_float_format             // what a float or a double can hold
{
	int max_exponent;             // 0x0: from this one on a number is infinite
	int min_exponent;             // 0x4: from this one down a number is denormal, and 0 if it is more than `precision` below
	int precision;                // 0x8: bits of the fraction, with the one before the point
	int exponent_bits;            // 0xc
	int bits;                     // 0x10: in all, 32 or 64
	int bias;                     // 0x14: is added to the exponent when it is stored
};
CHECK_SIZE(s_float_format, 0x18);

struct s_decimal                  // a double in decimal digits, from _fltout2
{
	int sign;                     // '-' or ' '
	int exponent;                 // the decimal point is after this many digits; -2: "123" is 0.00123
	int is_number;                // 0: infinite or a NaN; `digits` is a text such as "1#INF" then
	char *digits;                  // points into the caller's buffer
};
CHECK_SIZE(s_decimal, 0x10);

enum
{
	k_long_double_bias = 0x3fff,
	k_long_double_sign = 0x8000,
	k_long_double_special = 0x7fff  // the exponent of what is infinite or a NaN ("not a number", see crt_math.h)
};
// Bits of the highest 32 bits of a fraction. They have an enum of their own, because the first makes it unsigned for a compiler of today.
enum
{
	k_fraction_top_bit = 0x80000000,                     // the bit before the point
	k_fraction_quiet_bit = 0x40000000                    // the next one: it makes a NaN quiet
};

extern "C"
{
	extern s_float_format g_double_format;
	extern s_float_format g_single_format;
	// 10 to these powers: seven for each octal digit of an exponent, from 1 to 7, and one of the next digit
	extern u_long_double g_powers_of_ten[];
	extern u_long_double g_negative_powers_of_ten[];

	int __cdecl __addl(unsigned long, unsigned long, unsigned long *);
	void __cdecl __add_12(u_long_double *, u_long_double *);
	void __cdecl __shl_12(u_long_double *);
	void __cdecl __shr_12(u_long_double *);
	void __cdecl __ld12mul(u_long_double *, u_long_double *);
	void __cdecl __mtold12(const char *digits, unsigned int count, u_long_double *);
	void __cdecl __multtenpow12(u_long_double *, int power, unsigned int keep_extra);

	int __cdecl text_to_double(s_double_bits *, const char *);
	int __cdecl text_to_float(unsigned long *, const char *);
}

// Multiplies a number in the long form by ten: (4 * x + x) * 2. `copy` is scratch.
__forceinline void times_ten(u_long_double *number, u_long_double *copy)
{
	*copy = *number;
	__shl_12(number);
	__shl_12(number);
	__add_12(number, copy);
	__shl_12(number);
}
