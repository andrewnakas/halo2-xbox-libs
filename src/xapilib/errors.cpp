// The last error of each thread (GetLastError, SetLastError), exceptions that nobody handles (UnhandledExceptionFilter), and
// texts for the debugger.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	extern exception_filter g_unhandled_exception_filter;     // the title's filter for exceptions that nobody handles, or 0
}

// The variables of each thread. They stand in startup.cpp as well: the linker joins them.
__declspec(thread) DWORD thread_unknown_0;     // not used in this library; it only keeps thread_last_error at its place
__declspec(thread) DWORD thread_last_error;

// Returns the error code that this thread has set last.
// @retail 0x2d1d3e
DWORD WINAPI GetLastError(void)
{
	if (current_irql() < DISPATCH_LEVEL)
		current_thread();                    // its result is not used, as in the original
	return thread_last_error;
}

// Sets the last error of this thread.
// @retail 0x2d1d66
void WINAPI SetLastError(DWORD error)
{
	if (current_irql() < DISPATCH_LEVEL)
		current_thread();                    // without effect, as in GetLastError
	thread_last_error = error;
}

// Turns a status of the kernel into an error code, makes it the last error and returns it.
// @retail 0x2d1d94
DWORD WINAPI XapiSetLastNTError(NTSTATUS status)
{
	DWORD error = RtlNtStatusToDosError(status);
	SetLastError(error);
	return error;
}

// Raises an exception with `count` parameters, which stand in `arguments`; more than 15 are left out. Without `arguments` there
// are none, whatever `count` says. Of `flags` only EXCEPTION_NONCONTINUABLE counts.
// @retail 0x2d202e
void WINAPI RaiseException(DWORD code, DWORD flags, DWORD count, const ULONG_PTR *arguments)
{
	EXCEPTION_RECORD record;
	record.ExceptionCode = code;
	record.ExceptionFlags = flags & EXCEPTION_NONCONTINUABLE;
	record.ExceptionRecord = 0;
	record.ExceptionAddress = (PVOID)RaiseException;
	if (arguments != 0)
	{
		DWORD n = count;
		if (n > EXCEPTION_MAXIMUM_PARAMETERS)
			n = EXCEPTION_MAXIMUM_PARAMETERS;
		record.NumberParameters = n;
		ULONG_PTR *information = record.ExceptionInformation;
		while (n--)
			*information++ = *arguments++;
	}
	else
		record.NumberParameters = 0;
	RtlRaiseException(&record);
}

// Sets the title's filter for exceptions that nobody handles and returns the one before.
// @retail 0x2d2097
exception_filter WINAPI SetUnhandledExceptionFilter(exception_filter filter)
{
	exception_filter previous = g_unhandled_exception_filter;
	g_unhandled_exception_filter = filter;
	return previous;
}

// Decides what happens to an exception that nobody handles. `pointers` lead to its record and to the registers of the processor.
// A debug monitor is asked first and, unless it has dealt with the exception, the title's filter. Returns
// EXCEPTION_CONTINUE_EXECUTION (-1) if the filter wants to go on where the exception happened, else EXCEPTION_CONTINUE_SEARCH
// (0). The search for a handler goes on then, also if the monitor has dealt with the exception.
// @retail 0x2d20f2
LONG WINAPI UnhandledExceptionFilter(void *pointers)
{
	s_debug_monitor *monitor = current_processor()->monitor;
	BOOL handled = monitor != 0 ? monitor->notify(k_monitor_exception, 0) : FALSE;
	if (!handled && g_unhandled_exception_filter != 0)
	{
		if (g_unhandled_exception_filter(pointers) == EXCEPTION_CONTINUE_EXECUTION)
			return EXCEPTION_CONTINUE_EXECUTION;
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

// Sends a text to the debugger, by an interrupt that the kernel understands.
// @retail 0x331cf9
extern "C" void WINAPI OutputDebugStringA(const char *text)
{
	OBJECT_STRING string;
	string.Buffer = (char *)text;
	string.Length = (USHORT)strlen(text);
	string.MaximumLength = string.Length + 1;
	__asm
	{
		lea ecx, string
		mov eax, 1                           // print the text at ecx
		int 0x2d
		int 3                                // the kernel skips this byte
	}
}
