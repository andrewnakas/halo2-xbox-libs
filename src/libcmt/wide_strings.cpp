// Strings of wide characters, 16 bits each: copying, comparing, searching. The functions do what their relatives for bytes do; the
// lengths are in characters.
// @flags /O1
#include "crt_lib.h"

// Copies at most `count` characters and fills the rest up with zeros. There is no 0 at the end if the text has `count` characters or
// more. Returns `to`.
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

// Appends the string `from` to `to`. Returns `to`.
// @retail 0x32082a
extern "C" wchar_t *__cdecl wcscat(wchar_t *to, const wchar_t *from)
{
	wchar_t *end = to;
	while (*end)
		end++;
	while ((*end++ = *from++) != 0)
		;
	return to;
}

// Copies a wide string including the final zero and returns `to`.
// @retail 0x320854
extern "C" wchar_t *__cdecl wcscpy(wchar_t *to, const wchar_t *from)
{
	wchar_t *end = to;
	while ((*end++ = *from++) != 0)
		;
	return to;
}

// Returns the length of a string without the 0 at its end.
// @retail 0x320870
extern "C" size_t __cdecl wcslen(const wchar_t *text)
{
	const wchar_t *end = text;
	while (*end++)
		;
	return end - text - 1;
}

// Compares two strings. Returns 0 if they are equal, -1 if `a` has the smaller character where they first differ, and 1 if `b` has it.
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

// Goes along two strings until two characters differ as small letters, or until their end. `go_on` is asked after each pair as well. The
// two characters that were compared last are in lower_a and lower_b afterward.
#define COMPARE_SMALL_LETTERS(a, b, go_on) \
	if (g_character_locale == 0) \
	{ \
		do \
		{ \
			lower_a = ASCII_LOWER(*a); \
			lower_b = ASCII_LOWER(*b); \
			a++; \
			b++; \
		} while (go_on && lower_a && lower_a == lower_b); \
	} \
	else \
	{ \
		do \
		{ \
			lower_a = towlower(*a++); \
			lower_b = towlower(*b++); \
		} while (go_on && lower_a && lower_a == lower_b); \
	}

// Compares two strings without regard to case: A to Z count as small letters, but only in the locale "C" (towlower). Returns 0 if they
// are equal, else the difference, a - b, of the first two characters that differ.
// @retail 0x320e4c
extern "C" int __cdecl _wcsicmp(const wchar_t *a, const wchar_t *b)
{
	wchar_t lower_a, lower_b;
	COMPARE_SMALL_LETTERS(a, b, true);
	return lower_a - lower_b;
}

// Returns the address of the first `c` in the text, or null if there is none. With 0 for `c` it finds the end.
// @retail 0x321cc2
extern "C" wchar_t *__cdecl wcschr(const wchar_t *text, wchar_t c)
{
	while (*text && *text != c)
		text++;
	if (*text == c)
		return (wchar_t *)text;
	return 0;
}

// Compares at most `count` characters of two strings. Returns 0 if they are equal, else the difference, a - b, of the first two that
// differ.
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

// Returns the address of the first place where `part` is in `text`, or null if there is none. An empty part is found at the start.
// @retail 0x321d19
extern "C" wchar_t *__cdecl wcsstr(const wchar_t *text, const wchar_t *part)
{
	wchar_t *start = (wchar_t *)text;
	wchar_t *in_text, *in_part;
	if (!*part)
		return (wchar_t *)text;
	while (*start)
	{
		in_text = start;
		in_part = (wchar_t *)part;
		while (*in_text && *in_part && !(*in_text - *in_part))      // `==` gives other code
			in_text++, in_part++;
		if (!*in_part)
			return start;
		start++;
	}
	return 0;
}

// Compares at most `count` characters of two strings without regard to case. Returns what _wcsicmp returns for these characters: 0 if they
// are the same, also for a `count` of 0.
// @retail 0x321d77
extern "C" int __cdecl _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t count)
{
	wchar_t lower_a, lower_b;
	int result = 0;
	if (count)
	{
		COMPARE_SMALL_LETTERS(a, b, --count);
		result = lower_a - lower_b;
	}
	return result;
}

// Appends at most `count` characters of `from` to `to`, and always a 0. Returns `to`.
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
