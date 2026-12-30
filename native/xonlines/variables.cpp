// What src/xonlines refers to and nobody here has, for whoever uses it outside of the console: its variables as they are before the first signature file is
// begun, and a function of the C library. One more it only looks at: g_network_stack, which the network library sets. A program without that library has such a
// variable itself, and it stays 0.
#include <stdarg.h>
#include <stdio.h>
#include "xapi_lib.h"
#include "network_functions.h"

struct s_table { void **entries; dword count, capacity; };      // the same as in signature_file.cpp, which has it for itself

// ---- what begins empty

s_content_header g_signature_file_head;
s_content_options g_signature_file_options;            // has to stand here: signature_file_write_section clears it with the head
s_table g_signature_file_files, g_signature_file_signatures, g_signature_file_unnumbered;
dword g_signature_file_given_count, g_signature_file_given_end;
char g_signature_file_folder[k_path_size];
dword g_signature_file_unused_1, g_signature_file_unused_2;

// ---- what signature_file_reset gives them, too

HANDLE g_signature_file_handle = INVALID_HANDLE_VALUE;
dword g_signature_file_first_hash = 0xffffffff;

// ---- the capitals of Latin-1: a to z and, 0x20 behind their capitals as well, the letters with accents. All other characters stay as they are; so does
// the last one, whose capital is not in Latin-1, and the sign for divisions among the letters

#define FOUR(n) (n), (n) + 1, (n) + 2, (n) + 3
#define SIXTEEN(n) FOUR(n), FOUR((n) + 4), FOUR((n) + 8), FOUR((n) + 12)
extern const byte g_signature_file_upper_case[256] =
{
	SIXTEEN(0x00), SIXTEEN(0x10), SIXTEEN(0x20), SIXTEEN(0x30), SIXTEEN(0x40), SIXTEEN(0x50),
	'`', 'A', 'B', 'C', FOUR('D'), FOUR('H'), FOUR('L'),
	FOUR('P'), FOUR('T'), 'X', 'Y', 'Z', '{', FOUR('|'),
	SIXTEEN(0x80), SIXTEEN(0x90), SIXTEEN(0xa0), SIXTEEN(0xb0), SIXTEEN(0xc0), SIXTEEN(0xd0),
	SIXTEEN(0xc0),
	FOUR(0xd0), 0xd4, 0xd5, 0xd6, 0xf7, FOUR(0xd8), 0xdc, 0xdd, 0xde, 0xff,
};

// ---- the path of a file is put together by the C library of your compiler; that of the console needs tables of the executable for it

#undef vsprintf                                         // native/libcmt/include/crt_names.h gives the name to the function of the console
extern "C" int crt_sprintf(char *text, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int length = vsprintf(text, format, arguments);
	va_end(arguments);
	return length;
}
