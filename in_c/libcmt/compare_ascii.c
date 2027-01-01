// Comparisons of two strings without regard to case, for the letters A to Z only: what _strnicmp and _stricmp do in the locale "C".
//
// The C version of src/libcmt/compare_ascii.asm.
#include "crt.h"

static unsigned char to_lower(char c)
{
	return (unsigned char)(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
}

// Compares up to `count` unsigned bytes after folding ASCII capitals to lowercase. Stop at a null byte.
// Return -1 if a sorts before b, 1 if it follows b, or 0 for a match.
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

// Compares entire strings ignoring ASCII case. The return values are the same as for crt_ascii_strnicmp.
// Stands for __ascii_stricmp (0x323950).
int crt_ascii_stricmp(const char *a, const char *b)
{
	return crt_ascii_strnicmp(a, b, SIZE_MAX);
}
