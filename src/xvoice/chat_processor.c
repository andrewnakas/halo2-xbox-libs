// Chat codec: asks the processor what it can (processor_check), because the transforms use SSE.
// @flags /O2 /QIf
#include "chat_codec.h"

typedef struct s_processor_features    // 0x2c bytes
{
	int family;                        // 0x0
	int stepping;                      // 0x4
	int model;                         // 0x8
	int type;                          // 0xc
	dword features;                    // 0x10  bits of edx after cpuid 1
	dword cache_a;                     // 0x14  eax and edx after cpuid 2: codes of the caches
	dword cache_d;                     // 0x18
	int mmx;                           // 0x1c  this, `sse` and `sse2`: 0 or 1
	int unknown_20;                    // nothing sets or reads it
	int sse;                           // 0x24
	int sse2;                          // 0x28
} s_processor_features;
CHECK_SIZE(s_processor_features, 0x2c);

// Fills in what cpuid says about the processor. Needs a processor that has cpuid. As in the original `type` is always 0, because
// its bits were cut off already for `family`; nothing reads it.
// @asm 0x348810
// @retail 0x348810
void processor_identify(s_processor_features *processor)
{
	__asm
	{
		push edx
		push ebx
		push ecx
		push esi
		push edi
		mov eax, 1              // cpuid 1: eax gets the version of the processor, edx a bit for each feature
		cpuid
		mov esi, processor
		mov ecx, eax
		and eax, 0fh
		mov [esi + 4], eax      // stepping: bits 0 to 3
		mov eax, ecx
		shr eax, 4
		and eax, 0fh
		mov [esi + 8], eax      // model: bits 4 to 7
		mov eax, ecx
		shr eax, 8
		and eax, 0fh
		mov [esi], eax          // family: bits 8 to 11
		shr eax, 11
		and eax, 3
		mov [esi + 0ch], eax    // type: bits 12 and 13, which are gone by now
		mov [esi + 10h], edx    // features
		xor eax, eax
		test edx, 800000h       // bit 23: MMX
		setne al
		mov [esi + 1ch], eax    // mmx
		xor eax, eax
		test edx, 2000000h      // bit 25: SSE
		setne al
		mov [esi + 24h], eax    // sse
		xor eax, eax
		test edx, 4000000h      // bit 26: SSE2
		setne al
		mov [esi + 28h], eax    // sse2
		mov eax, 2              // cpuid 2: codes of the caches
		cpuid
		mov [esi + 14h], eax    // cache_a
		mov [esi + 18h], edx    // cache_d
		pop edi
		pop esi
		pop ecx
		pop ebx
		pop edx
	}
}

// Returns 0 if the processor is of family 6 and has SSE, which the codec needs, else -1.
// @retail 0x348890
int processor_check(void)
{
	s_processor_features processor;

	processor_identify(&processor);
	if (processor.family == 6 && processor.sse)
		return 0;
	return -1;
}
