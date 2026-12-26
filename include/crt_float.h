// C runtime: the numbers between text and floating point, 80 bits of which are used.
#pragma once

#pragma pack(push, 2)
struct s_long_double              // 12 bytes
{
	unsigned short extra;         // 0x0: more bits of the fraction, below the 64 of the format
	unsigned long low;            // 0x2
	unsigned long high;           // 0x6: its highest bit is the one before the point
	unsigned short exponent;      // 0xa: plus 0x3fff, and the sign
};

struct s_long_double_10           // the format of the floating point unit
{
	unsigned long low;            // 0x0
	unsigned long high;           // 0x4
	unsigned short exponent;      // 0x8
};
#pragma pack(pop)

union u_long_double               // the same seen in other ways
{
	s_long_double number;
	unsigned long parts[3];
	unsigned short words[6];
	unsigned char bytes[12];
};

struct s_float_text               // from _$I10_OUTPUT
{
	short exponent;               // 0x0: the decimal point stands behind so many digits
	char sign;                    // 0x2: '-' or ' '
	char length;                  // 0x3
	char digits[22];              // 0x4
};

struct s_float_format             // of float or double
{
	int max_exponent;             // 0x0
	int min_exponent;             // 0x4
	int precision;                // 0x8: bits of the fraction, with the one before the point
	int exponent_bits;            // 0xc
	int bits;                     // 0x10
	int bias;                     // 0x14
};
