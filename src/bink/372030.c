// Tests once whether the processor has MMX, and decides whether the movie player uses it.
// @flags /O2
#include "bink_lib.h"

extern s32 data_5637dc;            // use MMX
static s32 data_466d6c = -1;       // the processor has it; -1: not tested yet

void __cdecl function_372030(u32 flags)
{
	s32 found;

	if (data_466d6c < 0)
	{
		found = 0;
		__asm
		{
			push ebx
			pushfd
			pop eax
			mov ebx, eax
			xor eax, 200000h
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
			test edx, 800000h
			je no_cpuid
			mov [found], 1
			pop ebx
		no_cpuid:
		}
		data_466d6c = found;
	}
	if (data_466d6c != 0 && !(flags & 0x40000))
		data_5637dc = 1;
	else
		data_5637dc = 0;
}
