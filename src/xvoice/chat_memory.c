// Chat codec: memory from the pool of the kernel.
// @flags /O2
#include "chat_codec.h"

void *memset(void *, int, unsigned int);

#define k_memory_tag 0x21890000          // goes with each CHAT_MEMORY_...

void *__stdcall function_012280(dword size, dword tag);
void __stdcall function_0122c0(void *pointer, dword tag);

// Allocates memory and clears it. `tag` says who has it. Null if there is none.
// @retail 0x33d340
void *chat_codec_allocate(dword size, dword tag)
{
	void *result = function_012280(size, tag | 0x21890000);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Frees memory; null is allowed.
// @retail 0x33d380
void chat_codec_free(void *pointer, dword tag)
{
	if (pointer != 0)
		function_0122c0(pointer, tag ? tag | 0x21890000 : 0x21892000);
}
