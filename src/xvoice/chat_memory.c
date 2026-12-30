// Chat codec: memory, through XMemAlloc and XMemFree, which the title may replace. All blocks carry a tag of the voice
// library.
// @flags /O2
#include "chat_codec.h"
#include "title_memory.h"

void *memset(void *, int, unsigned int);

// Allocates `size` bytes and clears them. `tag`, a k_chat_memory_ number, says who has them; chat_codec_free wants the same. Returns
// null if there is no memory.
// @retail 0x33d340
void *chat_codec_allocate(dword size, dword tag)
{
	void *result = XMemAlloc(size, tag | k_codec_attributes);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Frees memory of chat_codec_allocate; null is allowed. `tag` is the one from there; 0 says that it is not known.
// @retail 0x33d380
void chat_codec_free(void *pointer, dword tag)
{
	if (pointer != 0)
		XMemFree(pointer, tag ? tag | k_codec_attributes : k_no_tag | k_codec_attributes);
}
