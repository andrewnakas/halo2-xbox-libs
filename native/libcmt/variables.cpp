// The variables that these files of src/libcmt only declare: those that begin empty or with what a header of C has a name for, and the classes of the
// characters. The other tables come from the executable, see from_executable.cpp. A program that only uses the functions for texts and sorting needs none of them.
#include <float.h>
#include "crt_lib.h"
#include "crt_files.h"
#include "crt_float.h"
#include "crt_format.h"
#include "crt_math.h"
#include "values.h"
#undef INFINITY
#define INFINITY __builtin_inf()

void float_not_loaded();
extern "C"
{
	// ---- what begins empty

	int g_skip_math_errors;
	unsigned long g_character_locale;                   // 0 = "C"; nothing sets another one
	char *g_console_buffers[2];

	// ---- the locale "C"

	int g_longest_character = 1;                        // bytes of a character
	char g_decimal_point = '.';

	// ---- what the sources and the format of floating point numbers (IEEE 754) say

	s_file_handle g_no_file_handle = { -1, _file_text, k_nothing_peeked };
	s_float_format g_double_format = { DBL_MAX_EXP, DBL_MIN_EXP - 2, DBL_MANT_DIG, 64 - DBL_MANT_DIG, 64, DBL_MAX_EXP - 1 };
	s_float_format g_single_format = { FLT_MAX_EXP, FLT_MIN_EXP - 2, FLT_MANT_DIG, 32 - FLT_MANT_DIG, 32, FLT_MAX_EXP - 1 };
	double g_infinity = INFINITY, g_largest_double = DBL_MAX, g_minus_zero = -0.0;

	// Floating point numbers can be printed and read once install_float_conversions has run; before that each of these ends the program.
	s_float_functions g_float_functions =
	{
		(void (__cdecl *)(s_double_bits *, char *, int, int, int))float_not_loaded, (void (__cdecl *)(char *))float_not_loaded,
		(void (__cdecl *)(int, void *, const char *))float_not_loaded, (void (__cdecl *)(char *))float_not_loaded, float_not_loaded, float_not_loaded
	};

	// What the start of a program calls for them, if it calls anything: src/xapilib/startup.cpp
	void __cdecl _fpmath(int set_precision);
	void (__cdecl *g_floating_point_initializer)() = (void (__cdecl *)())_fpmath;

	// ---- the classes of the characters: the entry in front of the first character is for EOF, which has none

	static unsigned short g_character_class_table[1 + 256], g_wide_character_class_table[1 + 256];
	const unsigned short *g_character_classes = g_character_class_table + 1;
	const unsigned short *g_wide_character_classes = g_wide_character_class_table + 1;

	// ---- where the original has what stands above, for the test

	CALCULATED(uint16_t, g_character_class_table, g_character_class_table, 257, 0x415996)
	CALCULATED(uint16_t, g_wide_character_class_table, g_wide_character_class_table, 257, 0x415b98)
	CALCULATED(int, g_double_format, (&g_double_format.max_exponent), 6, 0x4629cc)
	CALCULATED(int, g_single_format, (&g_single_format.max_exponent), 6, 0x4629e4)
	CALCULATED(double, g_infinity, (&g_infinity), 1, 0x4620b8)
	CALCULATED(double, g_largest_double, (&g_largest_double), 1, 0x4620c8)
	CALCULATED(double, g_minus_zero, (&g_minus_zero), 1, 0x4620d8)
}

// Returns the classes of an ASCII character.
static unsigned short ascii_classes(int c)
{
	if (c < ' ' || c == 0x7f)
		return c >= '\t' && c <= '\r' ? _CONTROL | _SPACE : _CONTROL;
	if (c == ' ')
		return _SPACE | _BLANK;
	if (c >= '0' && c <= '9')
		return _DIGIT | _HEX;
	if (c >= 'A' && c <= 'Z')
		return c <= 'F' ? _UPPER | _HEX : _UPPER;
	if (c >= 'a' && c <= 'z')
		return c <= 'f' ? _LOWER | _HEX : _LOWER;
	return _PUNCT;
}

// Returns the classes of a character from the upper half of Latin-1, the first 256 wide characters.
static unsigned short latin_1_classes(int c)
{
	if (c < 0xa0)
		return _CONTROL;
	if (c == 0xa0)                                      // the space at which no line ends
		return _SPACE | _BLANK;
	if (c == 0xb2 || c == 0xb3 || c == 0xb9)            // the small raised digits
		return _PUNCT | _DIGIT;
	if (c < 0xc0 || c == 0xd7 || c == 0xf7)             // the last two are the signs of multiplication and division among the letters
		return _PUNCT;
	return c < 0xdf ? _UPPER : _LOWER;
}

// Both tables follow from ASCII and Latin-1. Only wide characters have a class from 0x80 on, and only there is the tab a blank.
AT_THE_START(calculate_classes)
{
	for (int c = 0; c < 256; c++)
	{
		g_wide_character_class_table[1 + c] = c < 0x80 ? ascii_classes(c) : latin_1_classes(c);
		g_character_class_table[1 + c] = c < 0x80 ? ascii_classes(c) : 0;
	}
	g_wide_character_class_table[1 + '\t'] |= _BLANK;
}
