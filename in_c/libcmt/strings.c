// Copying, comparing and searching strings of bytes.
//
// The C version of the hand-written functions in src/libcmt/strings.cpp.
#include "crt.h"

// Copies at most `count` characters and fills the rest up with zeros. There is no 0 at the end if the text has `count` characters or more.
// Returns `to`.
// Stands for strncpy (0x3203e0).
char *crt_strncpy(char *to, const char *from, size_t count)
{
	size_t i = 0;

	for (; i < count && from[i] != 0; i++)
	{
		to[i] = from[i];
	}
	for (; i < count; i++)
	{
		to[i] = 0;
	}
	return to;
}

// Compares at most `count` characters. Returns 0 if they are equal, -1 if `a` has the smaller character where they first differ, and 1 if `b`
// has it; characters are numbers without sign.
// Stands for strncmp (0x321340).
int crt_strncmp(const char *a, const char *b, size_t count)
{
	for (; count > 0; count--, a++, b++)
	{
		if (*a != *b)
		{
			return (unsigned char)*a < (unsigned char)*b ? -1 : 1;
		}
		if (*a == 0)
		{
			break;
		}
	}
	return 0;
}

// Returns how many characters at the start of `text` belong to `set`, or do not belong to it, up to the end of the text.
static size_t count_while(const char *text, const char *set, int belongs)
{
	unsigned char is_in_set[256] = { 0 };
	size_t i = 0;

	for (; *set != 0; set++)
	{
		is_in_set[(unsigned char)*set] = 1;
	}
	while (text[i] != 0 && is_in_set[(unsigned char)text[i]] == belongs)
	{
		i++;
	}
	return i;
}

// Returns how many characters at the start of `text` belong to `set`, a string.
// Stands for strspn (0x3218f0).
size_t crt_strspn(const char *text, const char *set)
{
	return count_while(text, set, 1);
}

// Returns the address of the first character of `text` that belongs to `set`, or null if there is none.
// Stands for strpbrk (0x321940).
char *crt_strpbrk(const char *text, const char *set)
{
	text += count_while(text, set, 0);
	return *text == 0 ? 0 : (char *)text;
}

// Returns the address of the last `c` in the text, or null if there is none. With 0 for `c` it finds the end.
// Stands for strrchr (0x321fa0).
char *crt_strrchr(const char *text, int c)
{
	const char *found = 0;

	for (;; text++)
	{
		if (*text == (char)c)
		{
			found = text;
		}
		if (*text == 0)
		{
			return (char *)found;
		}
	}
}
