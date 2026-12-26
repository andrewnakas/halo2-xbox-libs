// Heap library: reports of failures.
// @flags /O2 /GX
#include "other_lib.h"
#include <stdarg.h>

extern "C"
{
	int __cdecl _vsnprintf(char *, unsigned int, const char *, va_list);
	void __stdcall OutputDebugStringA(const char *);
	void __stdcall RaiseException(dword code, dword flags, dword count, const dword *arguments);
}
// @symbol __vsnprintf 0x321980

void print_32ae20(const char *format, ...)
{
	char text[0x200];
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(text, sizeof(text) - 1, format, arguments);
	text[sizeof(text) - 1] = 0;
	OutputDebugStringA(text);
}

void report_failure_32ae60(const char *message, bool print)
{
	if (print)
		print_32ae20("*** Software Failure: %s ***\n", message);
	RaiseException(1, 0, 1, (const dword *)message);
}
