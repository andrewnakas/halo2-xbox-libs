// Decides whether the movie player uses MMX, the processor's instructions that work on eight bytes at once.
// @flags /O2
#include "bink_lib.h"

static s32 g_processor_has_mmx = -1;         // 1 = yes, 0 = no, -1 = not tested yet

// Sets g_movie_uses_mmx: to 1 if the processor has MMX and `flags` does not forbid it (k_movie_no_mmx), else to 0. The processor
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
			xor eax, 200000h          ; the flag ID: it can only be changed on processors that have cpuid
			push eax
			popfd
			pushfd
			pop eax
			push ebx
			popfd
			cmp eax, ebx
			je no_mmx
			mov eax, 1                ; what the processor can do: one bit in edx for each
			cpuid
			test edx, 800000h         ; the bit for MMX
			je no_mmx
			mov [found], 1
			pop ebx
		no_mmx:                      ; as in the original ebx is still on the stack if a jump leads here; the end of the function clears it
		}
		g_processor_has_mmx = found;
	}
	if (g_processor_has_mmx != 0 && !(flags & k_movie_no_mmx))
		g_movie_uses_mmx = 1;
	else
		g_movie_uses_mmx = 0;
}
