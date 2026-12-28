// Single characters: small and capital letters, and characters of several bytes, of which this version of the library knows none.
// The classes of characters are in character_classes.cpp: tolower and toupper match only if the compiler does not see _isctype.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>

// ---- letters

// The small letter of a wide character. Only the locale "C" really does it: in any other the character comes back as it is, as
// in the original.
// @retail 0x321846
extern "C" wchar_t __cdecl towlower(wchar_t c)
{
	if (c == WEOF)
		return WEOF;
	if (g_character_locale == 0)
		return ASCII_LOWER(c);
	if (c < 256 && !iswctype(c, _UPPER))
		return c;
	return c;
}

// The small letter of a character, or the character itself.
// @retail 0x32188d
extern "C" int __cdecl tolower(int c)
{
	return IS_CLASS(c, _UPPER) ? c + 0x20 : c;
}

// The capital letter of a character, or the character itself.
// @retail 0x3218be
extern "C" int __cdecl toupper(int c)
{
	return IS_CLASS(c, _LOWER) ? c - 0x20 : c;
}

// ---- bytes and wide characters

// One character of a text as a wide one. This version knows only characters of one byte. Returns the number of bytes, 0 at the
// end of the text and without a text. `to` can be 0.
// @retail 0x326289
extern "C" int __cdecl mbtowc(wchar_t *to, const char *from, size_t count)
{
	if (from == 0 || count == 0)
		return 0;
	if (*from == 0)
	{
		if (to != 0)
			*to = 0;
		return 0;
	}
	if (to != 0)
		*to = (unsigned char)*from;
	return 1;
}

// A wide character as bytes. This version knows only those below 256. Returns the number of bytes, -1 for any other (errno
// EILSEQ), and 0 if `to` is 0.
// @retail 0x3264b9
extern "C" int __cdecl wctomb(char *to, wchar_t c)
{
	if (to == 0)
		return 0;
	if (c > 255)
	{
		*_errno() = EILSEQ;
		return -1;
	}
	*to = (char)c;
	return 1;
}
