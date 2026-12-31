// Functions that the C library of Linux has under other names. That of Windows has them as the online library calls them.
#include "xl.h"

extern "C"
{
	int strcasecmp(const char *, const char *);
	int64 atoll(const char *);
	int _stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
	int64 _atoi64(const char *text) { return atoll(text); }
}
