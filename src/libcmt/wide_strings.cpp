// Strings of wide characters, 16 bits each. The functions do what their relatives for bytes do.
// @flags /O1
#include "crt_lib.h"

// Copies at most `count` characters and fills the rest up with zeros; there is no 0 at the end if the text is as long as that.
// Returns `to`.
// @retail 0x3207ed
extern "C" wchar_t *__cdecl wcsncpy(wchar_t *to, const wchar_t *from, size_t count)
{
	wchar_t *start = to;
	while (count && (*to++ = *from++))
		count--;
	if (count)
		while (--count)
			*to++ = 0;
	return start;
}

// Appends a string. Returns `to`.
// @retail 0x32082a
extern "C" wchar_t *__cdecl wcscat(wchar_t *to, const wchar_t *from)
{
	wchar_t *end = to;
	while (*end)
		end++;
	while (*end++ = *from++)
		;
	return to;
}

// Copies a string. Returns `to`.
// @retail 0x320854
extern "C" wchar_t *__cdecl wcscpy(wchar_t *to, const wchar_t *from)
{
	wchar_t *end = to;
	while (*end++ = *from++)
		;
	return to;
}

// The length in characters, without the 0.
// @retail 0x320870
extern "C" size_t __cdecl wcslen(const wchar_t *text)
{
	const wchar_t *end = text;
	while (*end++)
		;
	return end - text - 1;
}

// Compares two strings: -1, 0 or 1.
// @retail 0x320e1a
extern "C" int __cdecl wcscmp(const wchar_t *a, const wchar_t *b)
{
	int order = 0;
	while (!(order = (int)(*a - *b)) && *b)
		a++, b++;
	if (order < 0)
		order = -1;
	else if (order > 0)
		order = 1;
	return order;
}

// Compares two strings without regard to case. Returns the difference of the first two characters that differ, as small letters;
// 0 if there are none.
// @retail 0x320e4c
extern "C" int __cdecl _wcsicmp(const wchar_t *a, const wchar_t *b)
{
	wchar_t x, y;
	if (g_character_locale == 0)
	{
		do
		{
			x = ASCII_LOWER(*a);
			y = ASCII_LOWER(*b);
			a++;
			b++;
		} while (x && x == y);
	}
	else
	{
		do
		{
			x = towlower(*a++);
			y = towlower(*b++);
		} while (x && x == y);
	}
	return x - y;
}

// The first `c` in the text, 0 if there is none. The 0 at the end can be looked for too.
// @retail 0x321cc2
extern "C" wchar_t *__cdecl wcschr(const wchar_t *text, wchar_t c)
{
	while (*text && *text != c)
		text++;
	if (*text == c)
		return (wchar_t *)text;
	return 0;
}

// Compares at most `count` characters. Returns the difference of the first two that differ, 0 if there are none.
// @retail 0x321ce4
extern "C" int __cdecl wcsncmp(const wchar_t *a, const wchar_t *b, size_t count)
{
	if (!count)
		return 0;
	while (--count && *a && *a == *b)
	{
		a++;
		b++;
	}
	return *a - *b;
}

// The first place where `part` stands in `text`, 0 if there is none. An empty part is found at once.
// @retail 0x321d19
extern "C" wchar_t *__cdecl wcsstr(const wchar_t *text, const wchar_t *part)
{
	wchar_t *start = (wchar_t *)text;
	wchar_t *a, *b;
	if (!*part)
		return (wchar_t *)text;
	while (*start)
	{
		a = start;
		b = (wchar_t *)part;
		while (*a && *b && !(*a - *b))
			a++, b++;
		if (!*b)
			return start;
		start++;
	}
	return 0;
}

// Compares at most `count` characters without regard to case, with the same results as _wcsicmp.
// @retail 0x321d77
extern "C" int __cdecl _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t count)
{
	wchar_t x, y;
	int result = 0;
	if (count)
	{
		if (g_character_locale == 0)
		{
			do
			{
				x = ASCII_LOWER(*a);
				y = ASCII_LOWER(*b);
				a++;
				b++;
			} while (--count && x && x == y);
		}
		else
		{
			do
			{
				x = towlower(*a++);
				y = towlower(*b++);
			} while (--count && x && x == y);
		}
		result = x - y;
	}
	return result;
}

// Appends at most `count` characters and always a 0. Returns `to`.
// @retail 0x321fcd
extern "C" wchar_t *__cdecl wcsncat(wchar_t *to, const wchar_t *from, size_t count)
{
	wchar_t *start = to;
	while (*to++)
		;
	to--;
	while (count--)
		if (!(*to++ = *from++))
			return start;
	*to = 0;
	return start;
}
