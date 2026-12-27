// C library: numbers between text and floating point, with a fraction of 80 bits, 64 of which are the format of the unit.
// In a "fraction" of three longs the highest long stands first, and bit 0 is the highest bit of the first.
#pragma once
#include "crt_format.h"
#include "layout_checks.h"

#pragma pack(push, 2)
struct s_long_double              // 12 bytes
{
	unsigned short extra;         // 0x0: more bits of the fraction, below the 64 of the format
	unsigned long low;            // 0x2
	unsigned long high;           // 0x6: its highest bit is the one before the point
	unsigned short exponent;      // 0xa: plus 0x3fff, and the sign
};
CHECK_SIZE(s_long_double, 0xc);

struct s_long_double_10           // the format of the floating point unit
{
	unsigned long low;            // 0x0
	unsigned long high;           // 0x4
	unsigned short exponent;      // 0x8
};
CHECK_SIZE(s_long_double_10, 0xa);
#pragma pack(pop)

union u_long_double               // the same seen in other ways
{
	s_long_double number;
	unsigned long parts[3];
	unsigned short words[6];
	unsigned char bytes[12];
};
CHECK_SIZE(u_long_double, 0xc);

struct s_float_text               // from _$I10_OUTPUT
{
	short exponent;               // 0x0: the decimal point stands behind so many digits
	char sign;                    // 0x2: '-' or ' '
	char length;                  // 0x3
	char digits[22];              // 0x4
};
CHECK_SIZE(s_float_text, 0x1a);

struct s_float_format             // of float or double
{
	int max_exponent;             // 0x0
	int min_exponent;             // 0x4
	int precision;                // 0x8: bits of the fraction, with the one before the point
	int exponent_bits;            // 0xc
	int bits;                     // 0x10
	int bias;                     // 0x14
};
CHECK_SIZE(s_float_format, 0x18);

struct s_decimal                  // from _fltout2
{
	int sign;                     // '-' or ' '
	int exponent;                 // the decimal point stands behind so many digits
	int is_number;                // 0: infinite or not a number; digits is a text then
	char *digits;
};
CHECK_SIZE(s_decimal, 0x10);

enum
{
	k_long_double_bias = 0x3fff,
	k_long_double_sign = 0x8000,
	k_long_double_special = 0x7fff, // exponent of what is infinite or not a number
	k_double_bias = 0x3ff,
	k_double_special = 0x7ff        // the same for double
};

extern "C"
{
	extern s_float_format g_double_format;
	extern s_float_format g_single_format;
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
