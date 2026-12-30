// Two functions that the network library asks of the C library. That of Windows has them; on Linux they are missing.
#include "parts.h"

extern "C"
{
	int __cdecl _strnicmp(const char *a, const char *b, unsigned int count) { return strncasecmp(a, b, count); }

	int __cdecl _wcsnicmp(const wchar_t *a, const wchar_t *b, unsigned int count)
	{
		for (; count > 0; count--, a++, b++)
		{
			const int left = *a < 0x80 ? tolower(*a) : *a, right = *b < 0x80 ? tolower(*b) : *b;
			if (left != right || left == 0)
				return left - right;
		}
		return 0;
	}
}
