// Heap library: how it reports failures. Begin with report_failure.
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

// Prints to the debugger, in the way of printf. What is longer than 511 characters is cut off.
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

// Reports a failure inside the heap: prints the message if `print` is true, which it is in every call, and raises the exception
// k_heap_failure. The callers do not expect to go on. The front end catches the exception and marks the heap as dead; only from
// its constructor the exception gets out to the program. The argument of the exception is the first four bytes of the text
// itself, not its address, as in the original.
// @retail 0x32ae60
void report_failure(const char *message, bool print)
{
	if (print)
		heap_print("*** Software Failure: %s ***\n", message);
	RaiseException(k_heap_failure, 0, 1, (const dword *)message);
}
