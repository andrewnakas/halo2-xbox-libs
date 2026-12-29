// Chat codec: memory, through XMemAlloc and XMemFree, which the title may replace. All blocks carry a tag of the voice
// library.
// @flags /O2
#include "chat_codec.h"

void *memset(void *, int, unsigned int);

#define k_memory_tag 0x21890000          // goes with each k_chat_memory_...
#define k_no_tag 0x2000                  // instead of 0

// @symbol _XMemAlloc@8 0x12280
void *__stdcall XMemAlloc(dword size, dword tag);
// @symbol _XMemFree@8 0x122c0
void __stdcall XMemFree(void *pointer, dword tag);

// Allocates `size` bytes and clears them. `tag` says who has them; chat_codec_free wants the same. Null if there is no memory.
// @retail 0x33d340
void *chat_codec_allocate(dword size, dword tag)
{
	void *result = XMemAlloc(size, tag | k_memory_tag);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Frees memory; null is allowed.
// @retail 0x33d380
void chat_codec_free(void *pointer, dword tag)
{
	if (pointer != 0)
		XMemFree(pointer, tag ? tag | k_memory_tag : k_no_tag | k_memory_tag);
}
