// What the programs of a console say about themselves: note writes a line of text, as printf does, and hands it to `tell`,
// and with it what has changed in the memory of the libraries.
#include "console.h"
#include <stdarg.h>

// Writes a number to `out`, without a 0 at its end. Returns the place after it.
static char *write_number(char *out, dword number, dword base)
{
	char digits[12];
	dword count = 0;
	do
		digits[count++] = "0123456789abcdef"[number % base];
	while ((number /= base) != 0);
	while (count > 0)
		*out++ = digits[--count];
	return out;
}

void note(const char *format, ...)
{
	char text[512], *out = text;
	va_list more;
	va_start(more, format);
	for (; *format != 0; format++)
	{
		if (*format != '%')
		{
			*out++ = *format;
			continue;
		}
		if (*++format == 's')
			for (const char *part = va_arg(more, const char *); *part != 0;)
				*out++ = *part++;
		else
		{
			dword number = va_arg(more, dword);
			if (*format == 'd' && (long)number < 0)
			{
				*out++ = '-';
				number = -number;
			}
			if (*format == 'a')
				for (long i = 0; i < 4; i++)
				{
					out = write_number(out, number >> (8 * i) & 0xff, 10);
					if (i < 3)
						*out++ = '.';
				}
			else
				out = write_number(out, number, *format == 'x' ? 16 : 10);
		}
	}
	va_end(more);
	tell('N', text, out - text);
	tell_kept_memory();
}

// Notes bytes as hexadecimal digits, at most 200.
void note_bytes(const char *what, const void *data, dword size)
{
	char text[2 * 200 + 1], *out = text;
	if (size > 200)
		stop_with("too many bytes for a note", size);
	for (const byte *in = (const byte *)data; size > 0; size--, in++)
	{
		*out++ = "0123456789abcdef"[*in >> 4];
		*out++ = "0123456789abcdef"[*in & 15];
	}
	*out = 0;
	note("%s: %s", what, text);
}
