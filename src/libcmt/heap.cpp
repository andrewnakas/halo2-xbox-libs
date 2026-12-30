// Memory from the process heap: new and delete, malloc, calloc, realloc, free. Begin with malloc. The heap itself is in
// src/xapilib/heap_blocks.cpp.
//
// Nobody sets g_heap_kind, so it is 0: then malloc rounds a size up to a multiple of 16 bytes, 0 to 16, while calloc and realloc ask for
// the size as it is, calloc for 1 byte in place of 0. A realloc of null is a malloc. With _heap_small_blocks a heap for small blocks
// would be asked first. That heap is not linked in. What is left of it: realloc, _msize and free take its lock, do nothing under it and go
// on with the process heap, and calloc and realloc round the size up to a multiple of 16, too.
// @flags /O1
#include "crt_lib.h"

namespace std { void __cdecl _Nomemory(); }             // exception_objects.cpp: throws

extern "C"
{
	void *__cdecl _heap_alloc(size_t);
	void *__cdecl _nh_malloc(size_t, int);
	void *__stdcall RtlReAllocateHeap(void *heap, unsigned long flags, void *memory, size_t size);
	int __stdcall HeapFree(void *heap, unsigned long flags, void *memory);
	size_t __stdcall RtlSizeHeap(void *heap, unsigned long flags, const void *memory);
	extern int (__cdecl *g_new_handler)(size_t);
}

// Allocates memory for an object. As long as there is none it calls the new handler and tries again. Without a handler, or if the
// handler gives up, it throws std::bad_alloc.
void *__cdecl operator new(size_t size)
{
	void *memory;
	while ((memory = malloc(size)) == 0)
		if (_callnewh(size) == 0)
			std::_Nomemory();
	return memory;
}

// Frees the memory of an object; null is allowed.
void __cdecl operator delete(void *memory) throw()
{
	free(memory);
}

// Allocates a block of the process heap. A size of 0 counts as 1, and unless g_heap_kind is _heap_of_system the size is rounded up
// to a multiple of 16. Returns null if there is no memory.
// @retail 0x322dc3
extern "C" void *__cdecl _heap_alloc(size_t size)
{
	if (size == 0)
		size = 1;
	if (g_heap_kind != _heap_of_system)
		size = ROUND_TO_16(size);
	return RtlAllocateHeap(GetProcessHeap(), 0, size);
}

// Allocates a block of at least `size` bytes. If there is no memory and `call_handler` is not 0, it calls the new handler and tries
// again until the handler gives up. Returns null on failure, and at once if `size` is above k_max_block_size.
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

// Allocates a block of at least `size` bytes. Returns null on failure.
// @retail 0x322e16
extern "C" void *__cdecl malloc(size_t size)
{
	return _nh_malloc(size, g_malloc_calls_new_handler);
}

// Calls the new handler because a block of `size` bytes could not be had. Returns 1 if it is worth another try, or 0 if the handler
// gives up or there is none.
// @retail 0x322e28
extern "C" int __cdecl _callnewh(size_t size)
{
	if (g_new_handler == 0 || g_new_handler(size) == 0)
		return 0;
	return 1;
}

// Asks the heap for small blocks to do the work, under its lock. There is no such heap here: `handled` always becomes 0.
#define TRY_SMALL_BLOCKS(handled) \
	_lock(k_lock_small_blocks); \
	__try \
	{ \
		handled = 0; \
	} \
	__finally \
	{ \
		_unlock(k_lock_small_blocks); \
	}

// Changes the size of a block and keeps as much of its contents as fits. Returns its new address, or null on failure; the old block
// stays valid then. For a null block it does what malloc does, whatever the size. For any other block size 0 means to free it, and null
// comes back.
// @retail 0x3241e9
extern "C" void *__cdecl realloc(void *block, size_t size)
{
	void *result;
	int handled;                  // the heap for small blocks has done it; always 0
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
				TRY_SMALL_BLOCKS(handled)
				if (handled == 0)
				{
					if (size == 0)            // never: that was `free` above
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
				if (size == 0)                    // never, as above
					size = 1;
				result = RtlReAllocateHeap(GetProcessHeap(), 0, block, size);
			}
			if (result != 0 || g_malloc_calls_new_handler == 0)
				return result;
		} while (_callnewh(size));
	}
	return 0;
}

// Returns the size of a block in bytes, as the process heap was asked for it. That can be more than the program wanted: see _heap_alloc,
// and RtlSizeHeap for large blocks that were made smaller. Returns (size_t)-1 if the header of the block says that it is free already;
// whether there is a block at all is not checked.
// @retail 0x3243b8
extern "C" size_t __cdecl _msize(void *block)
{
	size_t size;
	int handled;                  // the heap for small blocks has done it; always 0
	if (g_heap_kind == _heap_small_blocks)
	{
		TRY_SMALL_BLOCKS(handled)
		if (handled == 0)
			size = RtlSizeHeap(GetProcessHeap(), 0, block);
	}
	else
		size = RtlSizeHeap(GetProcessHeap(), 0, block);
	return size;
}

// Frees a block; null is allowed.
// @retail 0x324c91
extern "C" void __cdecl free(void *block)
{
	int handled;                  // the heap for small blocks has done it; always 0
	if (block == 0)
		return;
	if (g_heap_kind == _heap_small_blocks)
	{
		TRY_SMALL_BLOCKS(handled)
		if (handled == 0)
			HeapFree(GetProcessHeap(), 0, block);
	}
	else
		HeapFree(GetProcessHeap(), 0, block);
}

// Allocates a block for `count` items of `size` bytes and fills it with zeros. Returns null on failure. As in the original it is
// not noticed if count * size does not fit into 32 bits: the block is too small then.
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
