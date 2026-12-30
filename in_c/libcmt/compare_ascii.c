// Comparisons of two strings without regard to case, for the letters A to Z only: what _strnicmp and _stricmp do in the locale "C".
//
// The C version of src/libcmt/compare_ascii.asm.
#include "crt.h"

static unsigned char to_lower(char c)
{
	return (unsigned char)(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
}

// Compares at most `count` characters. Returns 0 if they are equal, -1 if `a` has the smaller character where they first differ, and 1 if `b`
// has it; capital letters count as small ones, and characters as numbers without sign.
// Stands for __ascii_strnicmp (0x3238e0).
int crt_ascii_strnicmp(const char *a, const char *b, size_t count)
{
	for (; count > 0; count--, a++, b++)
	{
		unsigned char lower_a = to_lower(*a), lower_b = to_lower(*b);

		if (lower_a != lower_b)
		{
			return lower_a < lower_b ? -1 : 1;
		}
		if (*a == 0)
		{
			break;
		}
	}
	return 0;
}

// Compares two strings. Returns what crt_ascii_strnicmp returns.
// Stands for __ascii_stricmp (0x323950).
int crt_ascii_stricmp(const char *a, const char *b)
{
	return crt_ascii_strnicmp(a, b, SIZE_MAX);
}
