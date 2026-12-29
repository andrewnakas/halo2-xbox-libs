// Single characters: small and capital letters, and the way between bytes and wide characters. In other versions of the library a
// character can have several bytes, in this one it has one. The classes of characters are in character_classes.cpp, a file of its own
// because tolower and toupper match only if the compiler does not see _isctype.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>

// ---- letters

// Returns the small letter of A..Z, any other character as it is. As in the original this holds only for the locale "C": in any other
// every character comes back as it is, so that _wcsicmp and _wcsnicmp tell capitals from small letters. Nothing in this program sets
// another locale.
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

// Returns the small letter of a capital letter, any other character as it is. `c` is EOF or 0 to 255: it is a place in a table.
// @retail 0x32188d
extern "C" int __cdecl tolower(int c)
{
	return IS_CLASS(c, _UPPER) ? c + ('a' - 'A') : c;
}

// Returns the capital letter of a small letter, any other character as it is. `c` as for tolower.
// @retail 0x3218be
extern "C" int __cdecl toupper(int c)
{
	return IS_CLASS(c, _LOWER) ? c - ('a' - 'A') : c;
}

// ---- bytes and wide characters

// Turns the first character of a text into a wide character, which it stores in *to unless `to` is null. Returns how many bytes the
// character has: 1; or 0 at the end of the text, for a null text and for `count` 0.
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

// Turns a wide character into the bytes of a character, which it stores in *to. Returns how many bytes these are: 1; -1 for a character
// above 255 (errno EILSEQ); or 0 if `to` is null.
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
