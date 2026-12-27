// C++ exceptions that nobody can handle: terminate, damaged tables, the filter for unhandled exceptions, and the tests of
// addresses that the frame handler makes.
// @flags /O1
#include "crt_eh.h"
#include "layout_checks.h"

struct _EXCEPTION_POINTERS { EHExceptionRecord *record; void *context; };
CHECK_SIZE(_EXCEPTION_POINTERS, 0x8);
typedef long (__stdcall *exception_filter)(_EXCEPTION_POINTERS *);

extern "C"
{
	__declspec(dllimport) __declspec(noreturn) void __stdcall KeBugCheck(unsigned long);
	exception_filter __stdcall SetUnhandledExceptionFilter(exception_filter);
	int __stdcall IsBadReadPtr(const void *, unsigned int);
	int __stdcall IsBadWritePtr(void *, unsigned int);
	int __stdcall IsBadCodePtr(int (__stdcall *)());
	extern void (__cdecl *g_inconsistency_handler)();
	extern exception_filter g_previous_exception_filter;
}

enum { STATUS_UNHANDLED_EXCEPTION = 0xc0000144 };       // the number with which the console stops

// Ends the program because an exception cannot be handled: calls the thread's terminate handler, then stops the console.
// @retail 0x32744b
void __cdecl terminate()
{
	if (_getptd()->terminate_handler != 0)
	{
		__try
		{
			_getptd()->terminate_handler();
		}
		__except (1)
		{
		}
	}
	KeBugCheck(STATUS_UNHANDLED_EXCEPTION);
}

// The tables or frames of an exception are damaged: calls the handler for that, then terminate.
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
		__except (1)
		{
		}
	}
	terminate();
}

// The filter for exceptions that nobody handled: one from C++ ends the program, others go to the filter that was set before.
// Returns its answer, or 0 (the search goes on) without one.
// @retail 0x328110
long __stdcall __CxxUnhandledExceptionFilter(_EXCEPTION_POINTERS *pointers)
{
	EHExceptionRecord *record = pointers->record;
	if (IS_CXX(record))
		terminate();
	if (g_previous_exception_filter != 0 && _ValidateExecute((int (__stdcall *)())g_previous_exception_filter))
		return g_previous_exception_filter(pointers);
	return 0;
}

// Sets __CxxUnhandledExceptionFilter at the start of the program. Returns 0.
// @retail 0x328156
int __cdecl install_exception_filter()
{
	g_previous_exception_filter = SetUnhandledExceptionFilter(__CxxUnhandledExceptionFilter);
	return 0;
}

// Puts the old one back at the end of the program.
// @retail 0x328168
void __cdecl remove_exception_filter()
{
	SetUnhandledExceptionFilter(g_previous_exception_filter);
}

// 1 if the memory can be read, else 0.
// @retail 0x3291fc
extern "C" int __cdecl can_read(const void *memory, unsigned int size)
{
	int valid = 1;
	if (IsBadReadPtr(memory, size))
		valid = 0;
	return valid;
}

// 1 if the memory can be written, else 0.
// @retail 0x329217
extern "C" int __cdecl can_write(void *memory, unsigned int size)
{
	int valid = 1;
	if (IsBadWritePtr(memory, size))
		valid = 0;
	return valid;
}

// 1 if the address can be read, else 0. Whether it holds code is not tested.
// @retail 0x329232
int __cdecl _ValidateExecute(int (__stdcall *code)())
{
	int valid = 1;
	if (IsBadCodePtr(code))
		valid = 0;
	return valid;
}
