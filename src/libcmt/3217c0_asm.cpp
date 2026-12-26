// C runtime, hand-written part: searches in byte strings, and the conversion of a float to an integer.
// @flags /O1
extern "C" void __cdecl find_byte_3219f6();      // strchr behind its first two instructions

// char *strstr(const char *text, const char *part)
// @asm 0x3217c0
extern "C" __declspec(naked) char *__cdecl strstr(const char *, const char *)
{
	__asm
	{
		mov ecx, [esp + 8]             // part
		push edi
		push ebx
		push esi
		mov dl, [ecx]                  // dl, dh: its first two characters
		mov edi, [esp + 16]            // text
		test dl, dl
		je part_empty
		mov dh, [ecx + 1]
		test dh, dh
		je part_is_byte
	next_start:
		mov esi, edi
		mov ecx, [esp + 20]
		mov al, [edi]
		add esi, 1
		cmp al, dl
		je first_equal
		test al, al
		je not_found
	find_first:
		mov al, [esi]
		add esi, 1
	compare_first:
		cmp al, dl
		je first_equal
		test al, al
		jne find_first
	not_found:
		pop esi
		pop ebx
		pop edi
		xor eax, eax
		ret
	first_equal:
		mov al, [esi]
		add esi, 1
		cmp al, dh
		jne compare_first
		lea edi, [esi - 1]
	compare_pair:                      // two characters a round
		mov ah, [ecx + 2]
		test ah, ah
		je found
		mov al, [esi]
		add esi, 2
		cmp al, ah
		jne next_start
		mov al, [ecx + 3]
		test al, al
		je found
		mov ah, [esi - 1]
		add ecx, 2
		cmp al, ah
		je compare_pair
		jmp next_start
	part_is_byte:
		xor eax, eax
		pop esi
		pop ebx
		pop edi
		mov al, dl
		jmp find_byte_3219f6
	found:
		lea eax, [edi - 1]
		pop esi
		pop ebx
		pop edi
		ret
	part_empty:
		mov eax, edi
		pop esi
		pop ebx
		pop edi
		ret
	}
}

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

// char *strchr(const char *text, int c): the function starts at the second label, 0x3219f0
// @symbol _strchr 0x3219f0
// @asm 0x3219e0
extern "C" __declspec(naked) void __cdecl function_3219e0()
{
	__asm
	{
	found_byte:
		lea eax, [edx - 1]
		pop ebx
		ret
		align 16
	// strchr:
		xor eax, eax
		mov al, [esp + 8]              // c
	// find_byte_3219f6:
		push ebx
		mov ebx, eax
		shl eax, 8
		mov edx, [esp + 8]             // text
		test edx, 3
		je aligned
	next_byte:
		mov cl, [edx]
		add edx, 1
		cmp cl, bl
		je found_byte
		test cl, cl
		je not_found
		test edx, 3
		jne next_byte
	aligned:
		or ebx, eax                    // c in all four bytes
		push edi
		mov eax, ebx
		shl ebx, 16
		push esi
		or ebx, eax
	next_word:
		mov ecx, [edx]
		mov edi, 7efefeffh
		mov eax, ecx
		mov esi, edi
		xor ecx, ebx                   // a byte equal to c becomes zero
		add esi, eax
		add edi, ecx
		xor ecx, -1
		xor eax, -1
		xor ecx, edi
		xor eax, esi
		add edx, 4
		and ecx, 81010100h
		jne maybe_found
		and eax, 81010100h
		je next_word
		and eax, 1010100h
		jne not_found_pop
		and esi, 80000000h
		jne next_word
	not_found_pop:
		pop esi
		pop edi
	not_found:
		pop ebx
		xor eax, eax
		ret
	maybe_found:
		mov eax, [edx - 4]
		cmp al, bl
		je found_0
		test al, al
		je not_found_pop
		cmp ah, bl
		je found_1
		test ah, ah
		je not_found_pop
		shr eax, 16
		cmp al, bl
		je found_2
		test al, al
		je not_found_pop
		cmp ah, bl
		je found_3
		test ah, ah
		je not_found_pop
		jmp next_word
	found_3:
		pop esi
		pop edi
		lea eax, [edx - 1]
		pop ebx
		ret
	found_2:
		lea eax, [edx - 2]
		pop esi
		pop edi
		pop ebx
		ret
	found_1:
		lea eax, [edx - 3]
		pop esi
		pop edi
		pop ebx
		ret
	found_0:
		lea eax, [edx - 4]
		pop esi
		pop edi
		pop ebx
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
