// What the string functions refer to in the rest of src/libcmt. They are here for the locale "C" alone, with which each program begins: there only A to Z
// have small letters, and nobody asks for the class of a character. That is in tables which only the executable has. So crt_tolower and crt_toupper, which
// always look there, cannot be used: your compiler has its own.
#include "crt_lib.h"

extern "C"
{
	unsigned long g_character_locale;                   // 0 = "C"; nothing sets another one
	int g_longest_character = 1;                        // bytes of a character
	const unsigned short *g_character_classes;

	int crt_iswctype(wint_t, wctype_t) { return 0; }
	int _isctype(int, int) { return 0; }
}
