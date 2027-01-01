// The classes of characters: letter, digit, white space, ... (_ALPHA, _DIGIT, _SPACE, ... of ctype.h). Begin with _isctype, and iswctype
// for wide characters. Each function returns a number other than 0 for yes, and 0 for no. White space is what is between words: a
// space, a tab, a line feed, a vertical tab, a form feed or a carriage return, and among wide characters the space without a line break, 0xa0,
// too.
// @flags /O1
#include "crt_lib.h"
#undef isspace                    // a macro of ctype.h would take the place of the function below

extern "C" const unsigned short *g_wide_character_classes;

// Tells whether a character is white space. A character of two bytes, whose number is above 255, never is.
// @retail 0x324efc
extern "C" int __cdecl _ismbcspace(unsigned int c)
{
	if (c > 255)
		return 0;
	return IS_CLASS(c, _SPACE);
}

// Tells whether a wide character has one of the classes in `type`. Characters above 255 have none.
// @retail 0x324f2c
extern "C" int __cdecl iswctype(wint_t c, wctype_t type)
{
	unsigned short bits;
	if (c != WEOF && c < 256)
		bits = g_wide_character_classes[c];
	else
		bits = 0;
	return bits & type;
}

// Tells whether a character has one of the classes in `bits`. EOF (-1) and characters above 255 have none.
// @retail 0x324f5c
extern "C" int __cdecl _isctype(int c, int bits)
{
	if ((unsigned int)(c + 1) <= 256)
		return g_character_classes[c] & bits;
	return 0;
}

// Tells whether a character is white space. It has to be EOF or 0 to 255: it is a place in the table of classes, and nothing here
// checks it.
// @retail 0x3286b0
extern "C" int __cdecl isspace(int c)
{
	return IS_CLASS(c, _SPACE);
}

// Tests a wide character for whitespace. Values above 255 always return zero.
// @retail 0x321e15
extern "C" int __cdecl iswspace(wchar_t c)
{
	return iswctype(c, _SPACE);
}

// Tests a wide character for a letter or digit. Values above 255 always return zero.
// @retail 0x321e23
extern "C" int __cdecl iswalnum(wchar_t c)
{
	return iswctype(c, _ALPHA | _DIGIT);
}
