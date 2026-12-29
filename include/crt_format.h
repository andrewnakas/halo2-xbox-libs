// The C library: what the interpreters of format strings share: _output and _woutput (printf), _input (scanf).
//
// A conversion is a piece of a format string from % to a letter, the type: %-08.3lf. Between the two stand, in this order, flags, the
// width, the precision behind a point, and the size of the argument.
#pragma once
#include "crt_lib.h"
#include "layout_checks.h"

enum                              // flags of a conversion
{
	_format_sign = 1,              // '+'
	_format_space = 2,             // ' '
	_format_left = 4,              // '-'
	_format_zeros = 8,             // '0'
	_format_long = 0x10,           // 'l'
	_format_short = 0x20,          // 'h'
	_format_signed = 0x40,         // the type is a number with a sign
	_format_alternate = 0x80,      // '#'
	_format_negative = 0x100,      // the number is negative
	_format_octal_zero = 0x200,    // the octal number has to begin with 0
	_format_wide = 0x800,          // 'w'
	_format_64 = 0x8000,           // "I64"
	k_text_sizes = _format_short | _format_long | _format_wide    // those that say whether %c and %s mean bytes or wide characters
};

// which part of the format string a character belongs to
enum format_state { _in_text, _after_percent, _in_flags, _in_width, _after_dot, _in_precision, _in_size, _at_type };

enum
{
	k_format_buffer = 512,          // characters of a number that _output has room for
	k_float_length = 349,           // printf: room for a floating point number without its decimals; scanf: its longest text
	k_no_precision = -1,
	k_usual_decimals = 6,           // of e, f and g without a precision
	k_pointer_digits = 8            // of %p
};

struct s_counted_string { short length; short capacity; char *text; };      // the argument of %Z; both numbers are in bytes
CHECK_SIZE(s_counted_string, 0x8);
struct s_double_bits { unsigned long low, high; };                          // a double as two whole numbers
CHECK_SIZE(s_double_bits, 0x8);

extern "C"
{
	extern const char g_format_table[];                 // two tables in one, see FORMAT_CLASS and NEXT_STATE
	// the conversions of floating point numbers; install_float_conversions sets these pointers
	extern void (__cdecl *g_format_float)(s_double_bits *, char *text, int type, int precision, int upper_case);
	extern void (__cdecl *g_drop_zeros)(char *);
	extern void (__cdecl *g_parse_float)(int is_double, void *number, const char *text);
	extern void (__cdecl *g_add_decimal_point)(char *);

	int __cdecl _output(FILE *, const char *, va_list);
	int __cdecl _woutput(FILE *, const wchar_t *, va_list);
	int __cdecl _input(FILE *, const unsigned char *, va_list);
}

// The class of a character, from the low half of a byte: %, point, *, 0, 1..9, the other flags, letter of a size, letter of a type; or
// 0 for all the rest. The table begins with ' '.
#define FORMAT_CLASS(c) ((c) < ' ' || (c) > 'x' ? 0 : g_format_table[(c) - ' '] & 0xf)
// The state of a character of this class that follows one of state `state`, from the high half of a byte.
#define NEXT_STATE(character_class, state) ((format_state)(g_format_table[(character_class) * 8 + (state)] >> 4))
