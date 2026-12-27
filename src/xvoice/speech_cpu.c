// Asks the processor whether it has SSE, for the functions that have two ways.
// @flags /O1 /Oi
#include "wmav_lib.h"

static int g_cpu_asked;                 // the processor was asked
static int g_cpu_highest_function, g_cpu_vendor_1, g_cpu_vendor_2, g_cpu_vendor_3;
static dword g_cpu_signature, g_cpu_features, g_cpu_brand;

// Asks the processor what it can do.
// @retail 0x34551b
void cpu_identify(void)
{
	if (g_cpu_asked == 0)
	{
		__asm
		{
			push eax
			push ebx
			push ecx
			push edx
			pushfd
			pop eax
			mov ecx, eax
			xor eax, 0x200000
			push eax
			popfd
			pushfd
			pop eax
			xor eax, ecx
			je too_old
			mov eax, 0
			cpuid
			mov g_cpu_highest_function, eax
			mov g_cpu_vendor_1, ebx
			mov g_cpu_vendor_2, edx
			mov g_cpu_vendor_3, ecx
			cmp eax, 1
			jl done
			mov eax, 1
			cpuid
			mov g_cpu_signature, eax
			mov g_cpu_features, edx
			mov g_cpu_brand, ebx
			jmp done
		too_old:
			jmp done
		done:
			pop edx
			pop ecx
			pop ebx
			pop eax
		}
		g_cpu_asked = 1;
	}
}

// Whether the processor has SSE.
// @retail 0x345589
int cpu_has_sse(void)
{
	cpu_identify();
	return g_cpu_features >> 25 & 1;
}
