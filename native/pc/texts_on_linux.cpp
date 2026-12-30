// Two functions that the network library asks of the C library. That of Windows has them. On Linux they are missing: there the console's own come in, whose names
// begin with crt_ here (native/libcmt/include/crt_names.h).
#include "parts.h"

extern "C"
{
	int crt_strnicmp(const char *a, const char *b, size_t count);
	int crt_wcsnicmp(const wchar_t *a, const wchar_t *b, size_t count);

	int __cdecl _strnicmp(const char *a, const char *b, size_t count) { return crt_strnicmp(a, b, count); }
	int __cdecl _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t count) { return crt_wcsnicmp(a, b, count); }
}
