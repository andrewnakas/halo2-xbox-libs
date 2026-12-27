// Memory from the process heap: new and delete, malloc, calloc, realloc, free. Begin with malloc. The heap itself is in
// src/xapilib. With g_heap_kind _heap_small_blocks a heap for small blocks would be asked first; it is not linked in, so what is
// left of it here takes a lock for nothing.
// @flags /O1
#include "crt_lib.h"

namespace std { void __cdecl _Nomemory(); }             // exception_objects.cpp: throws

extern "C"
{
	void *__cdecl _heap_alloc(size_t);
	void *__cdecl _nh_malloc(size_t, int);
	void *__stdcall RtlReAllocateHeap(void *heap, unsigned long flags, void *block, size_t size);
	int __stdcall HeapFree(void *heap, unsigned long flags, void *block);
	size_t __stdcall RtlSizeHeap(void *heap, unsigned long flags, const void *block);
	extern int (__cdecl *g_new_handler)(size_t);
}

enum { HEAP_ZERO_MEMORY = 8 };

// Memory for an object. While there is none it calls the new handler and tries again; without a handler, or if that gives up,
// it throws std::bad_alloc.
void *__cdecl operator new(size_t size)
{
	void *memory;
	while ((memory = malloc(size)) == 0)
		if (_callnewh(size) == 0)
			std::_Nomemory();
	return memory;
}

// Gives the memory of an object back.
void __cdecl operator delete(void *memory)
{
	free(memory);
}

// A block of the process heap, 0 if there is none. No block is empty.
// @retail 0x322dc3
extern "C" void *__cdecl _heap_alloc(size_t size)
{
	if (size == 0)
		size = 1;
	if (g_heap_kind != _heap_of_system)
		size = ROUND_TO_16(size);
	return RtlAllocateHeap(GetProcessHeap(), 0, size);
}

// A block of at least `size` bytes. With `call_handler` the new handler is asked for memory until it gives up; then, or if
// `size` is close to 4 GB, the result is 0.
// @retail 0x322dea
extern "C" void *__cdecl _nh_malloc(size_t size, int call_handler)
{
	void *memory;
	if (size <= k_max_block_size)
	{
		do
		{
			memory = _heap_alloc(size);
			if (memory != 0 || call_handler == 0)
				return memory;
		} while (_callnewh(size));
	}
	return 0;
}

// A block of at least `size` bytes, 0 if there is none.
// @retail 0x322e16
extern "C" void *__cdecl malloc(size_t size)
{
	return _nh_malloc(size, g_malloc_calls_new_handler);
}

// Calls the new handler. 1: it may have found memory, try again; 0: give up.
// @retail 0x322e28
extern "C" int __cdecl _callnewh(size_t size)
{
	if (g_new_handler == 0 || g_new_handler(size) == 0)
		return 0;
	return 1;
}

#pragma auto_inline(off)

// Changes the size of a block and keeps what is in it. Returns its new address, or 0 on failure, when the old block stays as it
// is. Without a block it is malloc, with size 0 free.
// @retail 0x3241e9
extern "C" void *__cdecl realloc(void *block, size_t size)
{
	void *result;
	int handled;                  // by the heap for small blocks
	if (block == 0)
		return malloc(size);
	if (size == 0)
	{
		free(block);
		return 0;
	}
	if (g_heap_kind == _heap_small_blocks)
	{
		do
		{
			result = 0;
			if (size <= k_max_block_size)
			{
				_lock(k_lock_small_blocks);
				__try
				{
					handled = 0;
				}
				__finally
				{
					_unlock(k_lock_small_blocks);
				}
				if (handled == 0)
				{
					if (size == 0)
						size = 1;
					size = ROUND_TO_16(size);
					result = RtlReAllocateHeap(GetProcessHeap(), 0, block, size);
				}
			}
			if (result != 0 || g_malloc_calls_new_handler == 0)
				return result;
		} while (_callnewh(size));
	}
	else
	{
		do
		{
			result = 0;
			if (size <= k_max_block_size)
			{
				if (size == 0)
					size = 1;
				result = RtlReAllocateHeap(GetProcessHeap(), 0, block, size);
			}
			if (result != 0 || g_malloc_calls_new_handler == 0)
				return result;
		} while (_callnewh(size));
	}
	return 0;
}

// The size of a block in bytes, as it was asked for (rounded up if the heap is not _heap_of_system).
// @retail 0x3243b8
extern "C" size_t __cdecl _msize(void *block)
{
	size_t size;
	int handled;                  // by the heap for small blocks
	if (g_heap_kind == _heap_small_blocks)
	{
		_lock(k_lock_small_blocks);
		__try
		{
			handled = 0;
		}
		__finally
		{
			_unlock(k_lock_small_blocks);
		}
		if (handled == 0)
			size = RtlSizeHeap(GetProcessHeap(), 0, block);
	}
	else
		size = RtlSizeHeap(GetProcessHeap(), 0, block);
	return size;
}

// Gives a block back; 0 is allowed.
// @retail 0x324c91
extern "C" void __cdecl free(void *block)
{
	int handled;                  // by the heap for small blocks
	if (block == 0)
		return;
	if (g_heap_kind == _heap_small_blocks)
	{
		_lock(k_lock_small_blocks);
		__try
		{
			handled = 0;
		}
		__finally
		{
			_unlock(k_lock_small_blocks);
		}
		if (handled == 0)
			HeapFree(GetProcessHeap(), 0, block);
	}
	else
		HeapFree(GetProcessHeap(), 0, block);
}

// A block for `count` items of `size` bytes, filled with zeros, 0 if there is none. A product of more than 4 GB is not noticed.
// @retail 0x328283
extern "C" void *__cdecl calloc(size_t count, size_t size)
{
	void *memory;
	size *= count;
	if (size == 0)
		size = 1;
	do
	{
		memory = 0;
		if (size <= k_max_block_size)
		{
			if (g_heap_kind == _heap_small_blocks)
				size = ROUND_TO_16(size);
			memory = RtlAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
		}
		if (memory != 0 || g_malloc_calls_new_handler == 0)
			return memory;
	} while (_callnewh(size));
	return 0;
}
