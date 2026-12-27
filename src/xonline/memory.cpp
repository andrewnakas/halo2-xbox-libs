// Online library: memory: blocks from the title with a tag for each use, and blocks from the own heap of the library. A file of its
// own: the callers do not see these functions.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	void *__stdcall RtlAllocateHeap(void *heap, dword flags, dword size);
	int __stdcall HeapFree(void *heap, dword flags, void *memory);
}

// Memory from the title.
// @retail 0x3c209b
void *c_client::memory_allocate(dword size, dword tag)
{
	return online_allocate(size, tag);
}

// Memory from the title, filled with zeros.
// @retail 0x3c20a0
void *c_client::memory_allocate_cleared(dword size, dword tag)
{
	void *memory = online_allocate(size, tag);
	if (memory != 0)
		memset(memory, 0, size);
	return memory;
}

// @retail 0x3c20d2
void c_client::memory_free(void *memory, dword tag)
{
	online_free(memory, tag);
}

// The same for callers that do not know the tag.
// @retail 0x3c20d7
void c_client::memory_free_untagged(void *memory)
{
	online_free(memory, 0);
}

// Memory from the library's own heap; the tag is not used.
// @retail 0x3c20e5
void *c_client::heap_allocate(dword size, dword tag)
{
	return RtlAllocateHeap(heap, 0, size);
}

// The same, filled with zeros.
// @retail 0x3c20f9
void *c_client::heap_allocate_cleared(dword size, dword tag)
{
	return RtlAllocateHeap(heap, 8, size);
}

// @retail 0x3c210d
void c_client::heap_free(void *memory)
{
	if (memory != 0)
		HeapFree(heap, 0, memory);
}
