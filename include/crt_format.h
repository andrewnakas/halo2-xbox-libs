// C library: what the interpreters of format strings share: _output, _woutput and _input.
#pragma once
#include "crt_lib.h"
#include "layout_checks.h"

enum                              // flags of a conversion
{
	_format_sign = 1,              // '+'
	_format_space = 2,             // ' '
	_format_left = 4,              // '-'
	_format_zeros = 8,             // '0'
	_format_long = 0x10,
	_format_short = 0x20,
	_format_signed = 0x40,         // the conversion has a sign
	_format_alternate = 0x80,      // '#'
	_format_negative = 0x100,
	_format_octal_zero = 0x200,    // the octal number begins with 0
	_format_wide = 0x800,
	_format_64 = 0x8000
};

enum format_state { _in_text, _after_percent, _in_flags, _in_width, _after_dot, _in_precision, k_in_size, _at_type };

enum
{
	k_format_buffer = 512,          // characters
	k_float_length = 0x15d,         // the longest number besides its decimals
	k_no_precision = -1,
	k_usual_decimals = 6,           // of e, f and g without a precision
	k_pointer_digits = 8            // of %p
};

struct s_counted_string { short length; short capacity; char *text; };      // for %Z; the length is in bytes
CHECK_SIZE(s_counted_string, 0x8);
struct s_double_bits { unsigned long low, high; };
CHECK_SIZE(s_double_bits, 0x8);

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
