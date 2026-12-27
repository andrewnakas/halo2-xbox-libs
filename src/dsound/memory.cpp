// Lists, and the library's memory. Begin with sound_allocate, which takes memory from the shared heap or from the kernel's pool.
// Hardware that needs memory without gaps between its physical pages gets it from sound_contiguous_allocate. Samples may lie
// anywhere: the voices read them through a page table (page_pool.cpp).
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern dword g_pool_bytes, g_contiguous_bytes;

// Start-up code sets these two references, because an object with a constructor stands in front of them: see s_debug_setup.
// @symbol _$E3 0x37daca
// @symbol _$E5 0x37dad5
static s_debug_setup debug_setup;
dword &g_pool_counter = g_pool_bytes;
dword &g_contiguous_counter = g_contiguous_bytes;

// Takes an entry out of its list and links it to itself, so that taking it out again does no harm. Returns the entry.
// @retail 0x379c60
s_list *__stdcall list_unlink(s_list *entry)
{
	if (entry->next != entry)
	{
		entry->next->prev = entry->prev;
		entry->prev->next = entry->next;
		entry->next = entry->prev = entry;
	}
	return entry;
}

// Moves an entry of one list to the end of another.
// @retail 0x37e612
void __stdcall list_move_to_tail(s_list *list, s_list *entry)
{
	entry->next->prev = entry->prev;
	entry->prev->next = entry->next;
	list_insert_tail(list, entry);
}

// Moves the first entry of a list to the end of another one. Returns the entry, or `from` itself if that list is empty.
// @retail 0x37f3ec
s_list *__stdcall list_move_first(s_list *to, s_list *from)
{
	s_list *entry = from->next;
	if (entry != from)
		list_move_to_tail(to, entry);
	return entry;
}

// Allocates memory for the library's objects, filled with 0. Null if there is none.
// @retail 0x379c7f
void *__cdecl operator new(unsigned int size)
{
	return sound_allocate(object_tag, size, 1);
}

// Allocates `size` bytes from the kernel's pool and adds what the block really takes to g_pool_bytes. With `zero` the memory is
// filled with 0. Null if there is no memory.
// @retail 0x37d88c
void *__stdcall sound_pool_allocate(dword tag, dword size, long zero)
{
	void *block = ExAllocatePoolWithTag(size, tag);
	if (block)
	{
		dword allocated = ExQueryPoolBlockSize(block);
		g_pool_counter += allocated;
		if (zero)
			memset(block, 0, allocated);
	}
	return block;
}

// Frees memory of sound_pool_allocate and takes it off g_pool_bytes. The block must not be null.
// @retail 0x37d8d3
void __stdcall sound_pool_free(void *block)
{
	g_pool_counter -= ExQueryPoolBlockSize(block);
	ExFreePool(block);
}

// Allocates `size` bytes without gaps between the physical pages, for hardware that reads memory without a page table, and adds
// what they really take to g_contiguous_bytes. The physical address is a multiple of `alignment`, in bytes, and `protection` is a
// PAGE_ number of the kernel. With `zero` the memory is filled with 0. Null if there is none.
// @retail 0x37d8eb
void *__stdcall sound_contiguous_allocate(dword size, dword alignment, dword protection, long zero)
{
	void *block = MmAllocateContiguousMemoryEx(size, 0, 0xffffffff, alignment, protection);
	if (block)
	{
		dword allocated = MmQueryAllocationSize(block);
		g_contiguous_counter += allocated;
		if (zero)
			memset(block, 0, allocated);
	}
	return block;
}

// Frees memory of sound_contiguous_allocate and takes it off g_contiguous_bytes. The block must not be null.
// @retail 0x37d93a
void __stdcall sound_contiguous_free(void *block)
{
	g_contiguous_counter -= MmQueryAllocationSize(block);
	MmFreeContiguousMemory(block);
}

// Allocates memory for the library itself: from the shared heap if that has room, else from the kernel's pool, with a mark in
// front that tells sound_free where the block came from. With `zero` it is filled with 0. Null if there is no memory.
// @retail 0x37d952
void *__stdcall sound_allocate(dword tag, dword size, long zero)
{
	void *block;
	if (g_shared_heap)
	{
		block = g_shared_heap->allocate(size);
		if (block && zero)
			memset(block, 0, size);
	}
	else
		block = 0;
	if (!block)
	{
		dword *mark = (dword *)sound_pool_allocate(tag, size + sizeof(*mark), zero);
		block = mark;
		if (mark)
		{
			*mark = pool_block;
			block = mark + 1;
		}
	}
	return block;
}

// Frees memory of sound_allocate, which must not be null. The mark in front of the block tells where it came from; with any other
// mark there nothing happens.
// @retail 0x37d9ba
void __stdcall sound_free(void *block)
{
	dword *mark = (dword *)block - 1;
	if (*mark == pool_block)
		sound_pool_free(mark);
	else if (*mark == heap_block)
	{
		if (g_shared_heap)
			g_shared_heap->free(block);
	}
}
