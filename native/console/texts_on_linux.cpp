// Functions that the libraries ask of the C library, and that Linux has under other names or not at all. The C library of Windows has them. They compare texts and
// take a capital letter of ASCII for its small one: the result is less than 0, 0 or more than 0, as for strcmp.
#include "xl.h"

extern "C"
{
	int strcasecmp(const char *, const char *);
	int strncasecmp(const char *, const char *, size_t);
	int64 atoll(const char *);

	int __cdecl _stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
	int __cdecl _strnicmp(const char *a, const char *b, size_t count) { return strncasecmp(a, b, count); }

	static int small_letter(int c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; }
	int __cdecl _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t count)
	{
		for (; count > 0; count--, a++, b++)
		{
			int difference = small_letter(*a) - small_letter(*b);
			if (difference != 0 || *a == 0)
				return difference;
		}
		return 0;
	}

	int64 __cdecl _atoi64(const char *text) { return atoll(text); }
}
