// C runtime, hand-written part: searches in byte strings, and the conversion of a float to an integer.
// @flags /O1
extern "C" void __cdecl find_byte_3219f6();      // strchr behind its first two instructions

// size_t strspn(const char *text, const char *set): the set becomes a map of 256 bits on the stack
// @asm 0x3218f0
extern "C" __declspec(naked) unsigned int __cdecl strspn(const char *, const char *)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push esi
		xor eax, eax
		push eax
		push eax
		push eax
		push eax
		push eax
		push eax
		push eax
		push eax
		mov edx, [ebp + 12]
		align 4
	next_in_set:
		mov al, [edx]
		or al, al
		je set_done
		add edx, 1
		bts [esp], eax
		jmp next_in_set
	set_done:
		mov esi, [ebp + 8]
		or ecx, -1
		align 4
	next:
		add ecx, 1
		mov al, [esi]
		or al, al
		je finish
		add esi, 1
		bt [esp], eax
		jc next
	finish:
		mov eax, ecx
		add esp, 32
		pop esi
		leave
		ret
	}
}

// char *strpbrk(const char *text, const char *set)
// @asm 0x321940
extern "C" __declspec(naked) char *__cdecl strpbrk(const char *, const char *)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push esi
		xor eax, eax
		push eax
		push eax
		push eax
		push eax
		push eax
		push eax
		push eax
		push eax
		mov edx, [ebp + 12]
		align 4
	next_in_set:
		mov al, [edx]
		or al, al
		je set_done
		add edx, 1
		bts [esp], eax
		jmp next_in_set
	set_done:
		mov esi, [ebp + 8]
		align 4
	next:
		mov al, [esi]
		or al, al
		je finish                      // al is 0: not found
		add esi, 1
		bt [esp], eax
		jnc next
		lea eax, [esi - 1]
	finish:
		add esp, 32
		pop esi
		leave
		ret
	}
}

// char *strrchr(const char *text, int c)
// @asm 0x321fa0
extern "C" __declspec(naked) char *__cdecl strrchr(const char *, int)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push edi
		mov edi, [ebp + 8]
		xor eax, eax
		or ecx, -1
		repne scasb
		add ecx, 1
		neg ecx
		sub edi, 1
		mov al, [ebp + 12]
		std
		repne scasb
		add edi, 1
		cmp [edi], al
		je found
		xor eax, eax
		jmp finish
	found:
		mov eax, edi
	finish:
		cld
		pop edi
		leave
		ret
	}
}

// __int64 _ftol2(st0): towards zero. fistp rounds as the control word says; the sign of the difference tells
// whether to step back by one.
// @asm 0x322b0c
extern "C" __declspec(naked) void __cdecl _ftol2()
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 32
		and esp, 0fffffff0h
		fld st(0)
		fst dword ptr [esp + 24]
		fistp qword ptr [esp + 16]
		fild qword ptr [esp + 16]
		mov edx, [esp + 24]            // its sign
		mov eax, [esp + 16]
		test eax, eax
		je low_is_zero
	not_zero:
		fsubp st(1), st
		test edx, edx
		jns positive
		fstp dword ptr [esp]
		mov ecx, [esp]
		xor ecx, 80000000h
		add ecx, 7fffffffh             // carry if the difference was not zero
		adc eax, 0
		mov edx, [esp + 20]
		adc edx, 0
		jmp finish
	positive:
		fstp dword ptr [esp]
		mov ecx, [esp]
		add ecx, 7fffffffh
		sbb eax, 0
		mov edx, [esp + 20]
		sbb edx, 0
		jmp finish
	low_is_zero:
		mov edx, [esp + 20]
		test edx, 7fffffffh
		jne not_zero
		fstp dword ptr [esp + 24]
		fstp dword ptr [esp + 24]
	finish:
		leave
		ret
	}
}
