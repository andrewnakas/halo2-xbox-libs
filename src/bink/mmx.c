// Tests once whether the processor has MMX, and decides whether the movie player uses it.
// @flags /O2
#include "bink_lib.h"

static s32 g_processor_has_mmx = -1;       // -1 = not tested yet

// Decides whether the player uses MMX: if the processor has it and `flags` does not forbid it (k_movie_no_mmx). The processor
// is only asked the first time.
// @retail 0x372030
void __cdecl movie_choose_mmx(u32 flags)
{
	s32 found;

	if (g_processor_has_mmx < 0)
	{
		found = 0;
		__asm
		{
			push ebx
			pushfd
			pop eax
			mov ebx, eax
			xor eax, 200000h          ; the flag ID can only be changed on processors with CPUID
			push eax
			popfd
			pushfd
			pop eax
			push ebx
			popfd
			cmp eax, ebx
			je no_cpuid
			mov eax, 1
			cpuid
			test edx, 800000h         ; the feature MMX
			je no_cpuid
			mov [found], 1
			pop ebx
		no_cpuid:                    ; as in the original ebx is still on the stack if there is no MMX
		}
		g_processor_has_mmx = found;
	}
	if (g_processor_has_mmx != 0 && !(flags & k_movie_no_mmx))
		g_movie_uses_mmx = 1;
	else
		g_movie_uses_mmx = 0;
}
