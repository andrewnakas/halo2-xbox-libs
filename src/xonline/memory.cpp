// Online library: memory. There are two sources: memory_allocate gets blocks from the title, with a tag that says what for (k_..._tag);
// heap_allocate gets them from the library's own heap, which client_start makes. Each block goes back to where it came from. When
// there is no memory, all of them return 0.
// A file of its own: the callers do not see these functions.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	void *__stdcall RtlAllocateHeap(void *heap, dword flags, dword size);
	int __stdcall HeapFree(void *heap, dword flags, void *memory);
}

// Allocates memory from the title; its contents are not set.
// @retail 0x3c209b
void *c_client::memory_allocate(dword size, dword tag)
{
	return online_allocate(size, tag);
}

// Allocates memory from the title, filled with zeros.
// @retail 0x3c20a0
void *c_client::memory_allocate_cleared(dword size, dword tag)
{
	void *memory = online_allocate(size, tag);
	if (memory != 0)
		memset(memory, 0, size);
	return memory;
}

// Returns a tagged allocation to the title's memory allocator.
// @retail 0x3c20d2
void c_client::memory_free(void *memory, dword tag)
{
	online_free(memory, tag);
}

// Gives memory back to the title, for callers that do not know its tag.
// @retail 0x3c20d7
void c_client::memory_free_untagged(void *memory)
{
	online_free(memory, 0);
}

// Allocates memory from the library's own heap; its contents are not set. The tag is not used.
// @retail 0x3c20e5
void *c_client::heap_allocate(dword size, dword)
{
	return RtlAllocateHeap(heap, 0, size);
}

// Allocates zeroed memory from the library's heap, ignoring the tag and returning 0 on failure.
// @retail 0x3c20f9
void *c_client::heap_allocate_cleared(dword size, dword)
{
	return RtlAllocateHeap(heap, HEAP_ZERO_MEMORY, size);
}

// Gives memory back to the library's own heap; 0 is allowed.
// @retail 0x3c210d
void c_client::heap_free(void *memory)
{
	if (memory != 0)
		HeapFree(heap, 0, memory);
}
