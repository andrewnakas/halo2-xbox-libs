// The memory of the voice engine. c_microphone_input::clean_up is here because microphone_input.cpp must not see that it is
// empty: the compiler would leave the call out.
// @flags /O1 /Oi
#include "xhv_lib.h"

#define k_voice_heap_attributes 0x218a0000 // for XMemAlloc and XMemFree; the tag is in the lower half

// Allocates `size` bytes and clears them. `tag` says who has the memory; voice_engine_free wants the same. Returns null if there
// is none.
// @retail 0x33463f
void *__stdcall voice_engine_allocate(unsigned int size, DWORD tag)
{
	void *p = XMemAlloc(size, tag | k_voice_heap_attributes);
	if (p)
		memset(p, 0, size);
	return p;
}

// Frees memory of voice_engine_allocate; null is allowed. k_no_tag would stand for a tag of 0, but every caller gives its tag.
// @retail 0x334677
void __stdcall voice_engine_free(void *p, DWORD tag)
{
	if (p)
		XMemFree(p, tag ? tag | k_voice_heap_attributes : k_no_tag | k_voice_heap_attributes);
}

// Leaves encoder cleanup to the caller of the destructor.
// @retail 0x3361a4
void c_microphone_input::clean_up()
{
}

// Leaves headset and buffer cleanup to shut_down.
c_local_talker::~c_local_talker()
{
}
