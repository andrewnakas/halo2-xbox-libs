// Low-rate speech codec: which processor this is.
// @flags /O2 /QIf
typedef struct                  // 0x2c bytes
{
	int family;                  // 0x0
	int stepping;                // 0x4
	int model;                   // 0x8
	int type;                    // 0xc
	unsigned int features;       // 0x10
	unsigned int cache_a;        // 0x14
	unsigned int cache_d;        // 0x18
	int mmx;                     // 0x1c
	int unknown_20;
	int sse;                     // 0x24
	int sse2;                    // 0x28
} s_processor;

// @asm 0x348810
void function_348810(s_processor *processor)
{
	__asm
	{
		push edx
		push ebx
		push ecx
		push esi
		push edi
		mov eax, 1
		cpuid
		mov esi, processor
		mov ecx, eax
		and eax, 0fh
		mov [esi + 4], eax
		mov eax, ecx
		shr eax, 4
		and eax, 0fh
		mov [esi + 8], eax
		mov eax, ecx
		shr eax, 8
		and eax, 0fh
		mov [esi], eax
		shr eax, 11
		and eax, 3
		mov [esi + 0ch], eax
		mov [esi + 10h], edx
		xor eax, eax
		test edx, 800000h
		setne al
		mov [esi + 1ch], eax
		xor eax, eax
		test edx, 2000000h
		setne al
		mov [esi + 24h], eax
		xor eax, eax
		test edx, 4000000h
		setne al
		mov [esi + 28h], eax
		mov eax, 2
		cpuid
		mov [esi + 14h], eax
		mov [esi + 18h], edx
		pop edi
		pop esi
		pop ecx
		pop ebx
		pop edx
	}
}

int ippNellyInit(void)
{
	s_processor processor;

	function_348810(&processor);
	if (processor.family == 6 && processor.sse)
		return 0;
	return -1;
}
