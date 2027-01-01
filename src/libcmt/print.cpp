// The printf family and fscanf. Each function makes a stream, or locks the one that it gets, and calls the interpreter of format
// strings (print_format.cpp, print_format_wide.cpp, scan_format.cpp). Printing into memory needs a stream too: one with the flag
// _IOSTRG has no file, only a buffer, which is the memory of the caller. Begin with print_into.
// @flags /O1
#include "crt_files.h"
#include "crt_format.h"

enum
{
	k_unlimited = 0x7fffffff,
	k_place_of_stdout = 1           // in the table of streams
};

// ---- into memory

// Prints into a buffer of `size` characters, by way of a stream without a file, and puts a 0 after the text if there is room for it.
// Returns the length without the 0, or a negative number if the text does not fit. Without a buffer the length is only counted.
__forceinline int print_into(char *buffer, int size, const char *format, va_list arguments)
{
	FILE stream;
	stream._cnt = size;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

// Prints into a buffer of `count` characters. Returns the length of the text, or a negative number if it does not fit. A 0 follows the
// text only if there is room for it. Without a buffer the length is only counted.
// @retail 0x32037f
extern "C" int __cdecl _snprintf(char *buffer, size_t count, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return print_into(buffer, count, format, arguments);
}

// Prints into a buffer whose size is not checked, with a 0 after the text. Returns the length without the 0, or a negative number on
// failure. Without a buffer the length is only counted.
// @retail 0x320795
extern "C" int __cdecl sprintf(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return print_into(buffer, k_unlimited, format, arguments);
}

// Formats up to count bytes or just counts with a null buffer. Truncation returns a negative value. An exact fit lacks a terminator.
// @retail 0x321980
extern "C" int __cdecl _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments)
{
	return print_into(buffer, count, format, arguments);
}

// Formats an argument list with k_unlimited as the size. Returns the length or a negative error. A null buffer only counts.
// @retail 0x322b81
extern "C" int __cdecl vsprintf(char *buffer, const char *format, va_list arguments)
{
	return print_into(buffer, k_unlimited, format, arguments);
}

// ---- into memory, wide characters

// Prints wide characters into a buffer of `size` bytes, by way of a stream without a file, and puts a 0 after the text, two bytes, if
// there is room for it. Returns the length in characters without the 0, or a negative number if the text does not fit. The buffer must
// exist unless `size` is 0: without a buffer the length is only counted then.
__forceinline int print_wide_into(wchar_t *buffer, int size, const wchar_t *format, va_list arguments)
{
	FILE stream;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = (char *)buffer;
	stream._cnt = size;
	int length = _woutput(&stream, format, arguments);
	putc(0, &stream);
	putc(0, &stream);
	return length;
}

// Prints into a buffer of `count` wide characters. Returns the length of the text in characters, or a negative number if it does not
// fit. A 0 follows the text only if there is room for it. The buffer must exist unless `count` is 0: without a buffer the length is only
// counted then.
// @retail 0x320725
extern "C" int __cdecl _snwprintf(wchar_t *buffer, size_t count, const wchar_t *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return print_wide_into(buffer, count * sizeof(wchar_t), format, arguments);
}

// Prints wide characters into a buffer whose size is not checked, with a 0 after the text. Returns the length in characters without the
// 0, or a negative number on failure. The buffer must exist.
// @retail 0x3730df
extern "C" int __cdecl swprintf(wchar_t *buffer, const wchar_t *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return print_wide_into(buffer, k_unlimited, format, arguments);
}

// Formats up to count wide characters. An exact fit lacks a terminator. Truncation returns a negative value. Null requires count 0.
// @retail 0x321ef9
extern "C" int __cdecl _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments)
{
	return print_wide_into(buffer, count * sizeof(wchar_t), format, arguments);
}

// ---- streams

// Prints to stdout. Returns the number of characters, or a negative number on failure. In this program stdout has no file (see
// __initstdio), so the text does not appear anywhere.
// @retail 0x32137e
extern "C" int __cdecl printf(const char *format, ...)
{
	va_list arguments;
	int buffered;
	int length;
	va_start(arguments, format);
	lock_stream_number(k_place_of_stdout, stdout);
	__try
	{
		buffered = _stbuf(stdout);
		length = _output(stdout, format, arguments);
		_ftbuf(buffered, stdout);
	}
	__finally
	{
		unlock_stream_number(k_place_of_stdout, stdout);
	}
	return length;
}

// Reads values from a stream. Returns how many were stored, without those of %n, or EOF if the input ended before a conversion found
// anything. See _input.
// @retail 0x321b55
extern "C" int __cdecl fscanf(FILE *stream, const char *format, ...)
{
	int result;
	va_list arguments;
	va_start(arguments, format);
	lock_stream(stream);
	__try
	{
		result = _input(stream, (const unsigned char *)format, arguments);
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}
