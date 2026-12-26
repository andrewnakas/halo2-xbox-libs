// C runtime: realloc, the way out of the program (exit functions and terminators), and the size of a block.
// @flags /O1
#include "crt_lib.h"

typedef void (__cdecl *exit_function)();

__forceinline void run_functions(exit_function *next, exit_function *end)
{
	while (next < end)
	{
		if (*next != 0)
			(**next)();
		next++;
	}
}

#pragma auto_inline(off)

extern "C"
{
	void *__cdecl function_2d1529();                    // the process heap
	void *__stdcall RtlReAllocateHeap(void *heap, unsigned long flags, void *block, size_t size);
	size_t __stdcall RtlSizeHeap(void *heap, unsigned long flags, const void *block);
	__declspec(dllimport) void __stdcall KeBugCheck(unsigned long);
	extern int data_563a40;                             // kind of heap; 1: the system's, 3: with small blocks (not linked in)
	extern int data_480ed8;                             // malloc calls the new handler as well
	extern char data_480d04;                            // the caller of exit wants to go on
	extern int data_480d08;                             // the program ends
	extern exit_function *data_563b6c;                  // behind the last function given to atexit
	extern exit_function *data_563b70;                  // the first one
	extern exit_function data_461830[], data_461838[];  // terminators before those
	extern exit_function data_46183c[], data_461844[];  // terminators of the runtime itself
}

extern "C" void *__cdecl realloc(void *block, size_t size)
{
	void *result;
	int handled;
	if (block == 0)
		return malloc(size);
	if (size == 0)
	{
		free(block);
		return 0;
	}
	if (data_563a40 == 3)
	{
		do
		{
			result = 0;
			if (size <= 0xffffffe0)
			{
				_lock(4);
				__try
				{
					handled = 0;
				}
				__finally
				{
					_unlock(4);
				}
				if (handled == 0)
				{
					if (size == 0)
						size = 1;
					size = (size + 15) & ~15;
					result = RtlReAllocateHeap(function_2d1529(), 0, block, size);
				}
			}
			if (result != 0 || data_480ed8 == 0)
				return result;
		} while (_callnewh(size));
	}
	else
	{
		do
		{
			result = 0;
			if (size <= 0xffffffe0)
			{
				if (size == 0)
					size = 1;
				result = RtlReAllocateHeap(function_2d1529(), 0, block, size);
			}
			if (result != 0 || data_480ed8 == 0)
				return result;
		} while (_callnewh(size));
	}
	return 0;
}

// ---- the end of the program

void function_3242d6()
{
	_lock(8);
}

void function_3242df()
{
	_unlock(8);
}

extern "C" void __cdecl function_3242e8(int quick, int go_on)
{
	_lock(8);
	__try
	{
		data_480d08 = 1;
		data_480d04 = (char)go_on;
		if (!quick)
		{
			if (data_563b70 != 0)
			{
				while (--data_563b6c >= data_563b70)
					if (*data_563b6c != 0)
						(**data_563b6c)();
			}
			run_functions(data_461830, data_461838);
		}
		run_functions(data_46183c, data_461844);
	}
	__finally
	{
		if (go_on)
			_unlock(8);
	}
	if (!go_on)
		KeBugCheck(0);
}

extern "C" void __cdecl __buffer_overrun()
{
	function_3242e8(1, 0);
}

// ---- memory

extern "C" size_t __cdecl _msize(void *block)
{
	size_t size;
	int handled;
	if (data_563a40 == 3)
	{
		_lock(4);
		__try
		{
			handled = 0;
		}
		__finally
		{
			_unlock(4);
		}
		if (handled == 0)
			size = RtlSizeHeap(function_2d1529(), 0, block);
	}
	else
		size = RtlSizeHeap(function_2d1529(), 0, block);
	return size;
}
