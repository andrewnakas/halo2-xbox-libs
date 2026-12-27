// The memory of the voice engine. c_microphone_input::clean_up is here because microphone_input.cpp must not see that it is
// empty: the compiler would leave the call out.
// @flags /O1 /Oi
#include "xhv_lib.h"

// Allocates memory and clears it. `tag` says who has it. Null if there is none.
// @retail 0x33463f
void *__stdcall voice_engine_allocate(unsigned int size, DWORD tag)
{
	void *p = function_012280(size, tag | 0x218a0000);
	if (p)
		memset(p, 0, size);
	return p;
}

// Frees memory; null is allowed.
// @retail 0x334677
void __stdcall voice_engine_free(void *p, DWORD tag)
{
	if (p)
		function_0122c0(p, tag ? tag | 0x218a0000 : 0x218a2000);
}

// Does nothing.
// @retail 0x3361a4
void c_microphone_input::clean_up()
{
}
