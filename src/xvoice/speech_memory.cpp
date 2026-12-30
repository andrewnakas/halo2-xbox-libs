// Memory of the speech codec: begin with speech_allocate and speech_free. All of it carries a tag of the voice library.
// @flags /O1 /Oi
#include "xl.h"
#include "title_memory.h"

#define k_codec_tag 0x24

extern "C"
{
	void *memset(void *, int, unsigned int);
}

// Allocates memory, all zero, with a tag of the voice library. Returns null if there is none.
// @retail 0x33e0eb
void *__stdcall speech_allocate_tagged(unsigned int size, unsigned long tag)
{
	void *result = XMemAlloc(size, tag | k_codec_attributes);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Frees memory of speech_allocate_tagged; null is allowed. k_no_tag would stand for a tag of 0, but the only caller gives k_codec_tag.
// @retail 0x33e123
void __stdcall speech_free_tagged(void *block, unsigned long tag)
{
	if (block != 0)
		XMemFree(block, tag ? tag | k_codec_attributes : k_codec_attributes | k_no_tag);
}

// Allocates memory for the codec, all zero. Returns null if there is none.
// @retail 0x33e14b
extern "C" void *speech_allocate(unsigned int size)
{
	return speech_allocate_tagged(size, k_codec_tag);
}

// Frees memory of speech_allocate; null is allowed.
// @retail 0x33e157
extern "C" void speech_free(void *block)
{
	speech_free_tagged(block, k_codec_tag);
}
