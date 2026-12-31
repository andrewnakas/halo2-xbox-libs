// The tables of these files of the C library that come from the executable of the game: see native/values/values.h. src/libcmt and its headers say what each holds.
#include "values.h"

struct s_function_name { int code; char *name; };      // the same as in math_errors.cpp, which has it for itself

extern "C"
{
	NUMBERS(char, g_format_table, 89, 0x415718)                        // print_format.cpp
	NUMBERS(uint32_t, g_ceil_control, 1, 0x461f90)                     // math.cpp
	NUMBERS(uint32_t, g_floor_control, 1, 0x461f94)
	NUMBERS(double, g_not_a_number, 1, 0x4620c0)
	NUMBERS(int32_t, g_no_matherr, 1, 0x462770)

	// float_80_bits.cpp: 10 to certain powers, each with 12 bytes
	NUMBERS(uint32_t, g_powers_of_ten, 87, 0x462a00)
	NUMBERS(uint32_t, g_negative_powers_of_ten, 87, 0x462b60)

	// math_errors.cpp
	WRITABLE(s_function_name, g_function_names, 29);
	RECORDS(g_function_names, 29, 0x461fd0, "dt")
}
