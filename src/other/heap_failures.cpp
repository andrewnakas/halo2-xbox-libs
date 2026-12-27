// Heap library: how it reports failures.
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

#define k_heap_failure 1               // the code of the exception

// Prints to the debugger, at most 511 characters.
// @retail 0x32ae20
void heap_print(const char *format, ...)
{
	char text[0x200];
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(text, sizeof(text) - 1, format, arguments);
	text[sizeof(text) - 1] = 0;
	OutputDebugStringA(text);
}

// Reports a failure inside the heap: prints it if `print` is set, and raises the exception k_heap_failure. The callers do not
// expect to go on; in the front end this kills the heap. The argument of the exception is the beginning of the text itself, not
// its address, as in the original.
// @retail 0x32ae60
void report_failure(const char *message, bool print)
{
	if (print)
		heap_print("*** Software Failure: %s ***\n", message);
	RaiseException(k_heap_failure, 0, 1, (const dword *)message);
}
