// Asks the processor whether it has SSE, for the functions that have two ways.
// @flags /O1 /Oi
#include "wmav_functions.h"

#define k_eflags_id 0x200000            // a bit of the processor's flags that can be changed only if the instruction cpuid exists
#define k_feature_sse 25                // bit of g_cpu_features

static int g_cpu_asked;                 // the processor was asked
// what cpuid answers; only g_cpu_features is ever read
static int g_cpu_highest_function, g_cpu_vendor_1, g_cpu_vendor_2, g_cpu_vendor_3;
static dword g_cpu_signature, g_cpu_features, g_cpu_function_1_ebx;

// Asks the processor what it is and what it can do, at the first call only. On a processor without cpuid the values stay 0.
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
			// flips that bit of the flags and looks whether it stays flipped
			pushfd
			pop eax
			mov ecx, eax
			xor eax, k_eflags_id
			push eax
			popfd
			pushfd
			pop eax
			xor eax, ecx
			je too_old
			// function 0: the highest function that cpuid has, and the name of the maker in twelve letters
			mov eax, 0
			cpuid
			mov g_cpu_highest_function, eax
			mov g_cpu_vendor_1, ebx
			mov g_cpu_vendor_2, edx
			mov g_cpu_vendor_3, ecx
			cmp eax, 1
			jl done
			// function 1: the model, and a bit for each thing that the processor can do
			mov eax, 1
			cpuid
			mov g_cpu_signature, eax
			mov g_cpu_features, edx
			mov g_cpu_function_1_ebx, ebx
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

// Returns whether the processor has SSE.
// @retail 0x345589
int cpu_has_sse(void)
{
	cpu_identify();
	return g_cpu_features >> k_feature_sse & 1;
}
