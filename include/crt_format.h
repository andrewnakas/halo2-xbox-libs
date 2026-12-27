// C library: what the interpreters of format strings share: _output, _woutput and _input.
#pragma once
#include "crt_lib.h"

enum                              // flags of a conversion
{
	FORMAT_SIGN = 1,              // '+'
	FORMAT_SPACE = 2,             // ' '
	FORMAT_LEFT = 4,              // '-'
	FORMAT_ZEROS = 8,             // '0'
	FORMAT_LONG = 0x10,
	FORMAT_SHORT = 0x20,
	FORMAT_SIGNED = 0x40,         // the conversion has a sign
	FORMAT_ALTERNATE = 0x80,      // '#'
	FORMAT_NEGATIVE = 0x100,
	FORMAT_OCTAL_ZERO = 0x200,    // the octal number begins with 0
	FORMAT_WIDE = 0x800,
	FORMAT_64 = 0x8000
};

enum format_state { IN_TEXT, AFTER_PERCENT, IN_FLAGS, IN_WIDTH, AFTER_DOT, IN_PRECISION, IN_SIZE, AT_TYPE };

enum
{
	FORMAT_BUFFER = 512,          // characters
	FLOAT_LENGTH = 0x15d,         // the longest number besides its decimals
	NO_PRECISION = -1
};

struct s_counted_string { short length; short capacity; char *text; };      // for %Z; the length is in bytes
struct s_double_bits { unsigned long low, high; };

extern "C"
{
	extern const char g_format_table[];                 // class of each character from ' ' on (low half), and the state
	                                                    // that follows from class and state (high half)
	// the conversions of floating point numbers, linked in through pointers
	extern void (__cdecl *g_format_float)(s_double_bits *, char *text, int type, int precision, int upper_case);
	extern void (__cdecl *g_drop_zeros)(char *);
	extern void (__cdecl *g_parse_float)(int is_double, void *number, const char *text);
	extern void (__cdecl *g_add_decimal_point)(char *);

	int __cdecl _output(FILE *, const char *, va_list);
	int __cdecl _woutput(FILE *, const wchar_t *, va_list);
	int __cdecl _input(FILE *, const unsigned char *, va_list);
}

#define FORMAT_CLASS(c) ((c) < ' ' || (c) > 'x' ? 0 : g_format_table[(c) - ' '] & 0xf)
#define NEXT_STATE(kind, state) ((format_state)(g_format_table[(kind) * 8 + (state)] >> 4))
