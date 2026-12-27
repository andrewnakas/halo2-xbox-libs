// Memory of the speech codec: begin with speech_allocate and speech_free. All of it carries a tag of the voice library.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memset(void *, int, unsigned int);
	void *__stdcall function_012280(unsigned int size, dword tag);
	void __stdcall function_0122c0(void *block, dword tag);
}

// Allocates memory, all zero, with a tag of the voice library; null if there is none.
// @retail 0x33e0eb
void *__stdcall speech_allocate_tagged(unsigned int size, unsigned long tag)
{
	void *result = function_012280(size, tag | 0x21890000);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

// Frees memory of speech_allocate_tagged; null is allowed.
// @retail 0x33e123
void __stdcall speech_free_tagged(void *block, unsigned long tag)
{
	if (block != 0)
		function_0122c0(block, tag ? tag | 0x21890000 : 0x21892000);
}

// Allocates memory for the codec, all zero; null if there is none.
// @retail 0x33e14b
extern "C" void *speech_allocate(unsigned int size)
{
	return speech_allocate_tagged(size, 0x24);
}

// Frees memory of speech_allocate; null is allowed.
// @retail 0x33e157
extern "C" void speech_free(void *block)
{
	speech_free_tagged(block, 0x24);
}
