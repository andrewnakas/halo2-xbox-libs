// Online library: memory. Blocks from the title's allocator with a tag for each use, and blocks from the library's own heap.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memset(void *, int, unsigned int);
	void *__stdcall RtlAllocateHeap(void *heap, dword flags, dword size);
	int __stdcall HeapFree(void *heap, dword flags, void *memory);
}

struct c_client
{
	byte unknown_00[0x98];
	void *heap;                   // 0x98

	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *memory, dword tag);
	void function_3c20d7(void *memory);
	void *function_3c20e5(dword size, dword tag);
	void *function_3c20f9(dword size, dword tag);
	void function_3c210d(void *memory);
};

void *__stdcall function_3c205d(dword size, dword tag);
void __stdcall function_3c2073(void *memory, dword tag);

void *c_client::function_3c209b(dword size, dword tag)
{
	return function_3c205d(size, tag);
}

void *c_client::function_3c20a0(dword size, dword tag)
{
	void *memory = function_3c205d(size, tag);
	if (memory != 0)
		memset(memory, 0, size);
	return memory;
}

void c_client::function_3c20d2(void *memory, dword tag)
{
	function_3c2073(memory, tag);
}

void c_client::function_3c20d7(void *memory)
{
	function_3c2073(memory, 0);
}

void *c_client::function_3c20e5(dword size, dword tag)
{
	return RtlAllocateHeap(heap, 0, size);
}

void *c_client::function_3c20f9(dword size, dword tag)
{
	return RtlAllocateHeap(heap, 8, size);
}

void c_client::function_3c210d(void *memory)
{
	if (memory != 0)
		HeapFree(heap, 0, memory);
}
