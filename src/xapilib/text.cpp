// Texts: copying and measuring them, and turning them from one code page into another. Begin with MultiByteToWideChar and
// WideCharToMultiByte.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	size_t __cdecl wcslen(const WCHAR *);

	// how many bytes follow the first byte of a UTF-8 character, in the old forms of five and six bytes, too
	extern const signed char g_utf8_following_bytes[256];
	extern const DWORD g_utf8_offsets[6];                     // what the marks in the bytes of a sequence add up to
	extern const DWORD g_unicode_replacement;                 // 0xfffd, stands for a character that cannot be shown in UTF-16
	extern const DWORD g_utf16_last_single;                   // 0xffff, the last character that fits into one word
	extern const DWORD g_utf16_last;                          // 0x10ffff, the last character of UTF-16
	extern const int g_utf16_half_shift;                      // 10: bits in each half of a pair
	extern const DWORD g_utf16_pair_base;                     // 0x10000, the first character that needs a pair
	extern const DWORD g_utf16_half_mask;                     // 0x3ff: the bits of one half
	extern const DWORD g_utf16_first_half;                    // 0xd800: the marks of the first half of a pair
	extern const DWORD g_utf16_second_half;                   // 0xdc00: the marks of the second half of a pair
}

// UTF-8 writes a character up to 0x7f as it is, up to 0x7ff in two bytes, and up to 0xffff in three. Of these two or three bytes each has a
// mark in its upper bits.
#define k_utf8_first_of_two 0xc0
#define k_utf8_first_of_three 0xe0
#define k_utf8_following 0x80                  // each byte after the first
#define k_utf8_shift 6                         // this many bits of the character are in such a byte
#define k_utf8_mask 0x3f                       // these bits

// Copies a text, at most size - 1 characters of it, and ends it with 0. With `size` 0 writes nothing. Returns `to`, or 0 if
// memory was not accessible.
// @retail 0x2d1404
char *WINAPI lstrcpynA(char *to, const char *from, int size)
{
	__try
	{
		const char *source = from;
		char *target = to;
		if (size != 0)
		{
			while (size != 0 && *source != 0)
			{
				*target++ = *source++;
				size--;
			}
			if (size != 0)
				*target = 0;
			else
			{
				target--;
				*target = 0;
			}
		}
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return 0;
	}
	return to;
}

// Returns the length of a text in bytes, or 0 for a null pointer or memory that is not accessible.
// @retail 0x2d1469
int WINAPI lstrlenA(const char *text)
{
	if (text != 0)
	{
		__try
		{
			return strlen(text);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
		}
	}
	return 0;
}

// Returns the length of a text in words of UTF-16, or 0 for a null pointer or memory that is not accessible.
// @retail 0x2d6f28
extern "C" int WINAPI lstrlenW(const WCHAR *text)
{
	if (text != 0)
	{
		__try
		{
			return wcslen(text);
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
		}
	}
	return 0;
}

// Counts a word of the result, and writes it if there is room for it.
#define PUT_WORD(value) \
	{ \
		count++; \
		if (count <= result_size) \
			*to++ = (WCHAR)(value); \
	}

// Turns UTF-8 into UTF-16. `size` is in bytes, or -1 for a text that ends with 0; that 0 is converted too. Returns the number of
// words. With `result_size` 0 it only counts them. If they have no room, writes what fits and returns 0 with
// ERROR_INSUFFICIENT_BUFFER. A character that is cut off at the end is left out. As in the original one that lacks only its last
// byte is not left out: it is made with the byte that is after the text.
// @retail 0x331d50
extern "C" int WINAPI UTF8ToUnicode(const char *text, int size, WCHAR *result, int result_size)
{
	int count = 0;
	const BYTE *from = (const BYTE *)text;
	WCHAR *to = result;
	int used;
	DWORD letter;
	WORD more;

	if (size == -1)
		size = strlen(text) + 1;
	if (size > 0)
	{
		used = 0;
		do          // Read one sequence per pass. Stop if the remaining bytes fail the length check.
		{
			letter = 0;
			// `more` is how many bytes follow the first one. The cases go on into each other and put all of them together
			more = g_utf8_following_bytes[*from];
			if (from - (const BYTE *)text + more > size)
				break;
			switch (more)
			{
			case 5:
				letter += *from++;
				used++;
				letter <<= k_utf8_shift;
			case 4:
				letter += *from++;
				used++;
				letter <<= k_utf8_shift;
			case 3:
				letter += *from++;
				used++;
				letter <<= k_utf8_shift;
			case 2:
				letter += *from++;
				used++;
				letter <<= k_utf8_shift;
			case 1:
				letter += *from++;
				used++;
				letter <<= k_utf8_shift;
			case 0:
				letter += *from++;
				used++;
			}
			letter -= g_utf8_offsets[more];  // takes the marks out again that say how the bytes belong together
			if (letter <= g_utf16_last_single)   // Use a pair beyond the single-word range or a replacement above the limit.
			{
				PUT_WORD(letter)
			}
			else if (letter > g_utf16_last)
			{
				PUT_WORD(g_unicode_replacement)
			}
			else
			{
				letter -= g_utf16_pair_base;
				PUT_WORD((letter >> g_utf16_half_shift) + g_utf16_first_half)
				PUT_WORD((letter & g_utf16_half_mask) + g_utf16_second_half)
			}
		} while (used < size);
	}
	// A zero capacity asks only for the count. Otherwise the entire result must fit.
	if (result_size != 0)
	{
		if (result_size < count)
		{
			SetLastError(ERROR_INSUFFICIENT_BUFFER);
			return 0;
		}
		return count;                        // twice only for the compiler
	}
	return count;
}

// Counts a byte of the result, and writes it if there is room for it.
#define PUT_BYTE(value) \
	{ \
		count++; \
		if (count <= result_size && result != 0) \
			*result++ = (char)(value); \
	}

// Turns UTF-16 into UTF-8. `size` is in words, or -1 for a text that ends with 0; that 0 is converted too. Returns the number of
// bytes. With `result_size` 0 it only counts them. If they have no room, writes what fits and returns 0 with
// ERROR_INSUFFICIENT_BUFFER. Each half of a pair becomes three bytes, which is not proper UTF-8.
// @retail 0x331ea6
extern "C" int WINAPI UnicodeToUTF8(const WCHAR *text, int size, char *result, int result_size)
{
	int count = 0;

	if (size == -1)
		size = wcslen(text) + 1;
	while (size > 0)
	{
		if (*text <= 0x7f)
		{
			PUT_BYTE(*text)
		}
		else if (*text <= 0x7ff)
		{
			PUT_BYTE(((*text >> k_utf8_shift) & 0x1f) | k_utf8_first_of_two)
			PUT_BYTE((*text & k_utf8_mask) | k_utf8_following)
		}
		else
		{
			PUT_BYTE(((*text >> 2 * k_utf8_shift) & 0xf) | k_utf8_first_of_three)
			PUT_BYTE(((*text >> k_utf8_shift) & k_utf8_mask) | k_utf8_following)
			PUT_BYTE((*text & k_utf8_mask) | k_utf8_following)
		}
		text++;
		size--;
	}
	if (result_size != 0 && result_size < count)
	{
		SetLastError(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	return count;
}

// Turns a text into UTF-16. UTF-8 goes to UTF8ToUnicode, UTF-7 is refused, and all other code pages count as the kernel's own.
// `size` is in bytes, or -1 for a text that ends with 0, which is converted too. `flags` is ignored. Returns the number of words, or
// 0 on failure. With `result_size` 0 it only counts them. Except for UTF-8, a `size` other than -1 gives one word more, for a 0 at the
// end, even if `size` has counted that already; Windows adds none. And only the lower 16 bits of the number count there.
// @retail 0x331f5e
extern "C" int WINAPI MultiByteToWideChar(UINT code_page, DWORD flags, const char *text, int size, WCHAR *result, int result_size)
{
	OBJECT_STRING from;
	UNICODE_STRING to;
	NTSTATUS status;
	int count;
	int length;

	if (code_page == CP_UTF7)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (code_page == CP_UTF8)
		return UTF8ToUnicode(text, size, result, result_size);
	if (size == -1)
		length = strlen(text) + 1;
	else
		length = size + 1;
	if (result_size == 0)
		return (USHORT)length;
	count = (USHORT)length;
	if (result_size < count)
	{
		SetLastError(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	from.Buffer = (char *)text;
	from.Length = (USHORT)(length - 1);
	from.MaximumLength = (USHORT)length;
	to.Buffer = result;
	to.Length = (USHORT)((length - 1) * 2);
	to.MaximumLength = (USHORT)(result_size * 2);
	status = RtlAnsiStringToUnicodeString(&to, &from, FALSE);
	if (NT_SUCCESS(status))
		return count;
	SetLastError(RtlNtStatusToDosError(status));     // what XapiSetLastNTError does; here it is written out
	return 0;
}

// Turns UTF-16 into another code page. UTF-8 goes to UnicodeToUTF8, UTF-7 is refused, and all other code pages count as the
// kernel's own. `size` is in words, or -1 for a text that ends with 0, which is converted too. `flags` is ignored. Returns the number
// of bytes, or 0 on failure. With `result_size` 0 it only counts them. Except for UTF-8, a `size` other than -1 gives one byte more,
// and only the lower 16 bits of the number count, as in MultiByteToWideChar; `default_letter`, a letter for what cannot be shown, is
// refused; and `used_default`, which may be 0, gets FALSE if neither that nor the code page was refused. For UTF-8 nothing looks at these two.
// @retail 0x332019
extern "C" int WINAPI WideCharToMultiByte(UINT code_page, DWORD flags, const WCHAR *text, int size, char *result, int result_size,
	const char *default_letter, BOOL *used_default)
{
	UNICODE_STRING from;
	OBJECT_STRING to;
	NTSTATUS status;
	int count;

	if (code_page == CP_UTF7)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		goto failed;
	}
	if (code_page == CP_UTF8)
		return UnicodeToUTF8(text, size, result, result_size);
	if (default_letter != 0)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (used_default != 0)
		*used_default = FALSE;
	if (size == -1)
		size = wcslen(text);
	size++;
	if (result_size == 0)
		return (USHORT)size;
	count = (USHORT)size;
	if (result_size < count)
	{
		SetLastError(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	to.Buffer = result;
	from.Buffer = (WCHAR *)text;
	to.MaximumLength = (USHORT)result_size;
	from.Length = (USHORT)(size * 2) - 2;
	to.Length = 0;
	from.MaximumLength = (USHORT)(size * 2);
	status = RtlUnicodeStringToAnsiString(&to, &from, FALSE);
	if (NT_SUCCESS(status))
		return count;
	SetLastError(RtlNtStatusToDosError(status));     // as in MultiByteToWideChar
	return 0;
failed:                                          // a 0 of its own only for the compiler
	return 0;
}
