// Chat codec: memory from the pool of the kernel.
// @flags /O2
#include "chat_codec.h"

void *memset(void *, int, unsigned int);

#define k_memory_tag 0x21890000          // goes with each CHAT_MEMORY_...

// @symbol _XMemAlloc@8 0x12280
void *__stdcall XMemAlloc(dword size, dword tag);
// @symbol _XMemFree@8 0x122c0
void __stdcall XMemFree(void *pointer, dword tag);

// Allocates memory and clears it. `tag` says who has it. Null if there is none.
// @retail 0x33d340
void *chat_codec_allocate(dword size, dword tag)
{
	void *result = XMemAlloc(size, tag | 0x21890000);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Frees memory; null is allowed.
// @retail 0x33d380
void chat_codec_free(void *pointer, dword tag)
{
	if (pointer != 0)
		XMemFree(pointer, tag ? tag | 0x21890000 : 0x21892000);
}
