// The printf family and fscanf: each function makes a stream, or locks one, and calls the interpreter of format strings
// (print_format.cpp, print_format_wide.cpp, scan_format.cpp). A stream with the flag _IOSTRG only has a buffer: that is how a
// text is printed into memory.
// @flags /O1
#include "crt_files.h"
#include "crt_format.h"

enum { k_unlimited = 0x7fffffff };

// ---- into memory

// Prints into a buffer of `count` characters. Returns the length, or a negative number if the text does not fit. There is a 0
// at the end only if it has room. Without a buffer the length is counted only.
// @retail 0x32037f
extern "C" int __cdecl _snprintf(char *buffer, size_t count, const char *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._cnt = count;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

// Prints into a buffer whose size nobody checks. Returns the length without the 0, or a negative number on failure. Without a
// buffer the length is counted only.
// @retail 0x320795
extern "C" int __cdecl sprintf(char *buffer, const char *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._cnt = k_unlimited;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

// The same as _snprintf with a list of arguments.
// @retail 0x321980
extern "C" int __cdecl _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments)
{
	FILE stream;
	stream._cnt = count;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

// The same as sprintf with a list of arguments.
// @retail 0x322b81
extern "C" int __cdecl vsprintf(char *buffer, const char *format, va_list arguments)
{
	FILE stream;
	stream._cnt = k_unlimited;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = buffer;
	int length = _output(&stream, format, arguments);
	if (buffer != 0)
		putc(0, &stream);
	return length;
}

// ---- into memory, wide characters

// The same as _snprintf for wide characters; `count` is in characters. The buffer must exist unless `count` is 0.
// @retail 0x320725
extern "C" int __cdecl _snwprintf(wchar_t *buffer, size_t count, const wchar_t *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = (char *)buffer;
	stream._cnt = count * sizeof(wchar_t);
	int length = _woutput(&stream, format, arguments);
	putc(0, &stream);
	putc(0, &stream);
	return length;
}

// The same as sprintf for wide characters. The buffer must exist.
// @retail 0x3730df
extern "C" int __cdecl swprintf(wchar_t *buffer, const wchar_t *format, ...)
{
	FILE stream;
	va_list arguments;
	va_start(arguments, format);
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = (char *)buffer;
	stream._cnt = k_unlimited;
	int length = _woutput(&stream, format, arguments);
	putc(0, &stream);
	putc(0, &stream);
	return length;
}

// The same as _snwprintf with a list of arguments.
// @retail 0x321ef9
extern "C" int __cdecl _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments)
{
	FILE stream;
	stream._flag = _IOWRT | _IOSTRG;
	stream._ptr = stream._base = (char *)buffer;
	stream._cnt = count * sizeof(wchar_t);
	int length = _woutput(&stream, format, arguments);
	putc(0, &stream);
	putc(0, &stream);
	return length;
}

// ---- streams

// Prints to stdout. Returns the number of characters, or a negative number on failure.
// @retail 0x32137e
extern "C" int __cdecl printf(const char *format, ...)
{
	va_list arguments;
	int buffered;
	int length;
	va_start(arguments, format);
	lock_stream_number(1, stdout);
	__try
	{
		buffered = _stbuf(stdout);
		length = _output(stdout, format, arguments);
		_ftbuf(buffered, stdout);
	}
	__finally
	{
		unlock_stream_number(1, stdout);
	}
	return length;
}

// Reads values from a stream. Returns how many were stored, or EOF if the input ended before the first one.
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
