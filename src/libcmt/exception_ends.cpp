// C++ exceptions that no handler can take: the end of the program (terminate), damaged tables, and the filter for unhandled
// exceptions. Begin with terminate. At the end are the tests of addresses that frame_handler.cpp makes.
// @flags /O1
#include "crt_eh.h"
#include <excpt.h>
#include "layout_checks.h"

typedef long (__stdcall *exception_filter)(_EXCEPTION_POINTERS *);

extern "C"
{
	__declspec(dllimport) __declspec(noreturn) void __stdcall KeBugCheck(unsigned long);
	exception_filter __stdcall SetUnhandledExceptionFilter(exception_filter);
	int __stdcall IsBadReadPtr(const void *, unsigned int);
	int __stdcall IsBadWritePtr(void *, unsigned int);
	int __stdcall IsBadCodePtr(int (__stdcall *)());
	extern void (__cdecl *g_inconsistency_handler)();       // called when the tables of an exception are damaged
	extern exception_filter g_previous_exception_filter;
}

enum { STATUS_UNHANDLED_EXCEPTION = 0xc0000144 };       // the number with which the console stops

// Ends the program because an exception cannot be handled: calls the thread's terminate handler, if there is one, and stops the
// console. Does not return.
// @retail 0x32744b
void __cdecl terminate()
{
	if (_getptd()->terminate_handler != 0)
	{
		__try
		{
			_getptd()->terminate_handler();
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
		}
	}
	KeBugCheck(STATUS_UNHANDLED_EXCEPTION);
}

// Ends the program because an exception cannot be handled as it is: its tables or frames are damaged, an address in them is not
// valid, or `throw;` finds another `throw;` in place of an exception. Calls g_inconsistency_handler, if there is one, then
// terminate.
// @retail 0x327487
void __cdecl _inconsistency()
{
	void (__cdecl *handler)() = g_inconsistency_handler;
	if (handler != 0)
	{
		__try
		{
			handler();
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
		}
	}
	terminate();
}

// Ends the program after a C++ exception that no handler has taken, if it is of the form that this library knows (IS_CXX). For any other
// exception it calls the filter that was set before this one and returns its answer, or EXCEPTION_CONTINUE_SEARCH if there is none or its
// address cannot be read. The system calls this function for every unhandled exception that a debugger does not take.
// @retail 0x328110
long __stdcall __CxxUnhandledExceptionFilter(_EXCEPTION_POINTERS *pointers)
{
	EHExceptionRecord *record = pointers->record;
	if (IS_CXX(record))
		terminate();
	if (g_previous_exception_filter != 0 && _ValidateExecute((int (__stdcall *)())g_previous_exception_filter))
		return g_previous_exception_filter(pointers);
	return EXCEPTION_CONTINUE_SEARCH;
}

// Sets __CxxUnhandledExceptionFilter at the start of the program and keeps the filter that was set before. Returns 0.
// @retail 0x328156
int __cdecl install_exception_filter()
{
	g_previous_exception_filter = SetUnhandledExceptionFilter(__CxxUnhandledExceptionFilter);
	return 0;
}

// Sets the old filter again at the end of the program.
// @retail 0x328168
void __cdecl remove_exception_filter()
{
	SetUnhandledExceptionFilter(g_previous_exception_filter);
}

// Returns 1 if `size` bytes of memory can be read, else 0.
// @retail 0x3291fc
extern "C" int __cdecl can_read(const void *memory, unsigned int size)
{
	int valid = 1;
	if (IsBadReadPtr(memory, size))
		valid = 0;
	return valid;
}

// Returns 1 if `size` bytes of memory can be written, else 0.
// @retail 0x329217
extern "C" int __cdecl can_write(void *memory, unsigned int size)
{
	int valid = 1;
	if (IsBadWritePtr(memory, size))
		valid = 0;
	return valid;
}

// Returns 1 if the address can be read, else 0. Whether there is code is not tested.
// @retail 0x329232
int __cdecl _ValidateExecute(int (__stdcall *code)())
{
	int valid = 1;
	if (IsBadCodePtr(code))
		valid = 0;
	return valid;
}
