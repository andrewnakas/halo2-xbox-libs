// Memory of the speech codec: begin with speech_allocate and speech_free. All of it carries a tag of the voice library.
// @flags /O1 /Oi
#include "xl.h"

#define k_voice_library_tag 0x21890000    // upper half of the tags
#define k_voice_library_no_tag 0x21892000 // for blocks that are freed without a tag
#define k_codec_tag 0x24

extern "C"
{
	void *memset(void *, int, unsigned int);
	// @symbol _XMemAlloc@8 0x12280
	void *__stdcall XMemAlloc(unsigned int size, dword tag);
	// @symbol _XMemFree@8 0x122c0
	void __stdcall XMemFree(void *block, dword tag);
}

// Allocates memory, all zero, with a tag of the voice library; null if there is none.
// @retail 0x33e0eb
void *__stdcall speech_allocate_tagged(unsigned int size, unsigned long tag)
{
	void *result = XMemAlloc(size, tag | k_voice_library_tag);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Frees memory of speech_allocate_tagged; null is allowed.
// @retail 0x33e123
void __stdcall speech_free_tagged(void *block, unsigned long tag)
{
	if (block != 0)
		XMemFree(block, tag ? tag | k_voice_library_tag : k_voice_library_no_tag);
}

// Allocates memory for the codec, all zero; null if there is none.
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
