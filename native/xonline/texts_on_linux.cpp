// Printing, and texts of 16 bits for each character, for Linux: its C library has other words for numbers of 64 bits, and wide characters of 32. On Windows the
// functions of the system fit as they are.
#include "xonline_lib.h"
#include <stdarg.h>

// ---- printing

extern "C" int vsnprintf(char *, size_t, const char *, va_list);

// Writes a format with %ll in place of %I64: Linux would take the 64 for the width of the number.
static void change_format(const char *format, char *out, dword room)
{
	for (; *format != 0 && room > 4; room--)
	{
		if (format[0] == 'I' && format[1] == '6' && format[2] == '4')
		{
			*out++ = 'l';
			*out++ = 'l';
			format += 3;
		}
		else
			*out++ = *format++;
	}
	*out = 0;
}

extern "C" int _vsnprintf(char *out, size_t size, const char *format, va_list values)
{
	char changed[0x600];
	change_format(format, changed, sizeof(changed));
	int length = vsnprintf(out, size, changed, values);
	return length < (int)size ? length : -1;
}

// Only with numbers, as src/xonline/storage_names.cpp needs it.
extern "C" int __cdecl swprintf(wchar *out, const wchar *format, ...)
{
	char bytes[0x200], changed[0x200], text[0x200];
	dword i;
	va_list values;
	for (i = 0; format[i] != 0 && i < sizeof(bytes) - 1; i++)
		bytes[i] = (char)format[i];
	bytes[i] = 0;
	change_format(bytes, changed, sizeof(changed));
	va_start(values, format);
	int length = vsnprintf(text, sizeof(text), changed, values);
	va_end(values);
	for (i = 0; (long)i <= length; i++)
		out[i] = (byte)text[i];
	return length;
}

// ---- wide texts

extern "C"
{
	size_t __cdecl wcslen(const wchar *text)
	{
		size_t length = 0;
		while (text[length] != 0)
			length++;
		return length;
	}

	wchar *__cdecl wcscpy(wchar *to, const wchar *from)
	{
		for (dword i = 0; (to[i] = from[i]) != 0; i++)
			;
		return to;
	}

	wchar *__cdecl wcsncpy(wchar *to, const wchar *from, size_t count)
	{
		size_t i = 0;
		for (; i < count && from[i] != 0; i++)
			to[i] = from[i];
		for (; i < count; i++)
			to[i] = 0;
		return to;
	}

	wchar *__cdecl wcscat(wchar *to, const wchar *from) { wcscpy(to + wcslen(to), from); return to; }

	wchar *__cdecl wcschr(const wchar *text, wchar letter)
	{
		for (; *text != letter; text++)
			if (*text == 0)
				return 0;
		return (wchar *)text;
	}

	// Only for the letters of ASCII, as the C library of the console without a country set.
	unsigned short __cdecl towlower(unsigned short letter) { return letter >= 'A' && letter <= 'Z' ? letter + 'a' - 'A' : letter; }
}
