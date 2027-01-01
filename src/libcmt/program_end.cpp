// The end of the program: the exit list (atexit), the way out, and the texts of fatal errors. Begin with exit_program. After a fatal
// error the way there is _amsg_exit.
// @flags /O1 /Ob1
#include "crt_lib.h"
#include "layout_checks.h"

struct s_fatal_message { unsigned int number; const char *text; };
CHECK_SIZE(s_fatal_message, 0x8);

enum
{
	k_fatal_messages = 19,
	k_exit_list_size = 32,          // functions, at the start
	k_exit_list_growth = 0x800,     // bytes, at most
	k_exit_list_small_growth = 0x10,
	k_fatal_exit_code = 255         // of a program that ends with a fatal message
};

// Calls the functions of a table, up to but not including `end`; empty places are left out.
__forceinline void run_functions(exit_function *next, exit_function *end)
{
	while (next < end)
	{
		if (*next != 0)
			(**next)();
		next++;
	}
}

extern "C"
{
	__declspec(dllimport) void __stdcall KeBugCheck(unsigned long);
	void __cdecl _NMSG_WRITE(unsigned int);
	void __cdecl _FF_MSGBANNER();
	void __cdecl exit_program(int quick, int go_on);
	extern int g_program_ends;          // nothing here reads it
	extern exit_function g_c_terminators[], g_c_terminators_end[];          // __endstdio
	extern exit_function g_last_terminators[], g_last_terminators_end[];    // remove_exception_filter
	extern void (__cdecl *g_purecall_handler)();        // this one and the next are functions of the program; it sets none here
	extern void (__cdecl *g_message_hook)();
	extern void (__cdecl *g_fatal_exit)(int code);
	extern s_fatal_message g_fatal_messages[k_fatal_messages];
}

// ---- the exit list

// Appends a function to the exit list. A full list grows to twice its size, but by 2048 bytes at most; if there is no memory for
// that, by 16 bytes. Returns the function, or null if there is no memory for that either.
// @retail 0x320ed4
static _onexit_t add_exit_function(_onexit_t function)
{
	exit_function *grown;
	size_t size = _msize(g_exit_functions);
	if (size < (char *)g_exit_functions_end - (char *)g_exit_functions + sizeof(exit_function))
	{
		grown = (exit_function *)realloc(g_exit_functions, size + (size < k_exit_list_growth ? size : k_exit_list_growth));
		if (grown == 0)
		{
			grown = (exit_function *)realloc(g_exit_functions, size + k_exit_list_small_growth);
			if (grown == 0)
				return 0;
		}
		g_exit_functions_end = grown + (g_exit_functions_end - g_exit_functions);
		g_exit_functions = grown;
	}
	*g_exit_functions_end++ = (exit_function)function;
	return function;
}

// Makes the exit list, with room for 32 functions. Returns 0, or the number of a fatal message if there is no memory.
// @retail 0x320f54
extern "C" int __cdecl __onexitinit()
{
	g_exit_functions = (exit_function *)malloc(k_exit_list_size * sizeof(exit_function));
	if (g_exit_functions == 0)
		return k_message_no_exit_list;
	*g_exit_functions = 0;
	g_exit_functions_end = g_exit_functions;
	return 0;
}

// Adds a function to the exit list: exit_program calls it, unless the program has to end quickly. Returns the function, or null on
// failure.
// @retail 0x320f7c
extern "C" _onexit_t __cdecl _onexit(_onexit_t function)
{
	_onexit_t result;
	lock_exit_list();
	__try
	{
		result = add_exit_function(function);
	}
	__finally
	{
		unlock_exit_list();
	}
	return result;
}

// Adds a function to the exit list. Returns 0, or -1 on failure.
// @retail 0x320fb4
extern "C" int __cdecl atexit(exit_function function)
{
	return _onexit((_onexit_t)function) == 0 ? -1 : 0;
}

// Acquires k_lock_exit_list to protect the list of exit handlers.
// @retail 0x3242d6
void lock_exit_list()
{
	_lock(k_lock_exit_list);
}

// Releases the lock of the exit list.
// @retail 0x3242df
void unlock_exit_list()
{
	_unlock(k_lock_exit_list);
}

// ---- the way out

// Ends the program: calls the functions of the exit list, the last one added first, then those in g_c_terminators and in
// g_last_terminators, and stops the console. With `quick` it calls only those in g_last_terminators. With `go_on` it returns
// instead of stopping the console.
// @retail 0x3242e8
extern "C" void __cdecl exit_program(int quick, int go_on)
{
	_lock(k_lock_exit_list);
	__try
	{
		g_program_ends = 1;
		g_exit_returns = (char)go_on;
		if (!quick)
		{
			if (g_exit_functions != 0)
			{
				while (--g_exit_functions_end >= g_exit_functions)
					if (*g_exit_functions_end != 0)
						(**g_exit_functions_end)();
			}
			run_functions(g_c_terminators, g_c_terminators_end);
		}
		run_functions(g_last_terminators, g_last_terminators_end);
	}
	__finally
	{
		if (go_on)
			_unlock(k_lock_exit_list);
	}
	if (!go_on)
		KeBugCheck(0);
}

// Ends the program at once, without the exit list. Does not return. g_fatal_exit points here; the exit code that _amsg_exit passes
// is ignored.
// @retail 0x3243ac
extern "C" void __cdecl exit_program_at_once()
{
	exit_program(1, 0);
}

// ---- fatal errors

#pragma warning(disable: 4716)      // no return value: _purecall does not come back

// Ends the program because a virtual function without a body was called: this function takes the place of such functions in the
// function tables of abstract classes. Before that it calls the program's handler, if there is one.
// @retail 0x32131e
extern "C" int __cdecl _purecall()
{
	if (g_purecall_handler != 0)
		g_purecall_handler();
	_amsg_exit(k_message_pure_call);
}

// Prints the text of a fatal message (k_message_..) for the debugger and ends the program.
// @retail 0x324c75
extern "C" void __cdecl _amsg_exit(int message)
{
	_FF_MSGBANNER();
	_NMSG_WRITE(message);
	g_fatal_exit(k_fatal_exit_code);     // exit_program_at_once, which ignores the code
}

// Prints the text of a fatal message for the debugger, or nothing if the number is not in the table. As in the original a number that
// is not in the table is also compared with the word in memory after it; if the two were equal, the next word there would be taken for the
// address of a text.
// @retail 0x328235
extern "C" void __cdecl _NMSG_WRITE(unsigned int number)
{
	unsigned int i;
	for (i = 0; i < k_fatal_messages; i++)
		if (number == g_fatal_messages[i].number)
			break;
	if (number == g_fatal_messages[i].number)
		OutputDebugStringA(g_fatal_messages[i].text);
}

// Prints what is in front of the text of a fatal error: a line end and a line that announces a runtime error. Between the two it
// calls g_message_hook, if the program has set one.
// @retail 0x328261
extern "C" void __cdecl _FF_MSGBANNER()
{
	_NMSG_WRITE(k_message_line_end);
	if (g_message_hook != 0)
		g_message_hook();
	_NMSG_WRITE(k_message_runtime_error);
}

// Ends the program because printf or scanf has met a floating point number and the conversions are not there. g_float_functions.format and
// the five pointers after it lead here until install_float_conversions sets them.
// @retail 0x3293e7
void __cdecl float_not_loaded()
{
	_amsg_exit(k_message_no_float);
}
