// C runtime, hand-written part: byte strings, the stack probe, the frame helpers and the handler of __try, and the
// 64-bit multiplication and division. The arguments are read from the stack; each function says where they are.
// @flags /O1
// @symbol __except_handler3 0x320638
// @symbol __NLG_Notify 0x320cda
extern "C"
{
	void __stdcall function_36d1dc(void *frame, void *resume, void *record, void *value);   // RtlUnwind
	void __cdecl _global_unwind2(void *frame);
	void __cdecl _local_unwind2(void *frame, int level);
	void __cdecl _NLG_Notify();
	int __cdecl _except_handler3();
	int __cdecl _unwind_handler();
	extern long data_461f80[];     // what a debugger is told about jumps out of a block: signature, address, code, frame
}

// char *strncpy(char *to, const char *from, unsigned count): four bytes at a time once `from` is aligned
// @asm 0x3203e0
extern "C" __declspec(naked) char *__cdecl strncpy(char *, const char *, unsigned int)
{
	__asm
	{
		mov ecx, [esp + 12]            // count
		push edi
		test ecx, ecx
		je finish
		push esi
		push ebx
		mov ebx, ecx
		mov esi, [esp + 20]            // from
		test esi, 3
		mov edi, [esp + 16]            // to
		jne align_source
		shr ecx, 2
		jne copy_words
		jmp copy_tail
	align_source:
		mov al, [esi]
		add esi, 1
		mov [edi], al
		add edi, 1
		sub ecx, 1
		je full
		test al, al
		je ended_early
		test esi, 3
		jne align_source
		mov ebx, ecx
		shr ecx, 2
		jne copy_words
	last_bytes:
		and ebx, 3
		je full
	copy_tail:
		mov al, [esi]
		add esi, 1
		mov [edi], al
		add edi, 1
		test al, al
		je pad_byte_next
		sub ebx, 1
		jne copy_tail
	full:
		mov eax, [esp + 16]
		pop ebx
		pop esi
		pop edi
		ret

	ended_early:                       // fill up with zeros: bytes to an aligned address first
		test edi, 3
		je pad_words
	pad_to_aligned:
		mov [edi], al
		add edi, 1
		sub ecx, 1
		je padded
		test edi, 3
		jne pad_to_aligned
	pad_words:
		mov ebx, ecx
		shr ecx, 2
		jne pad_word_loop
	pad_byte:
		mov [edi], al
		add edi, 1
	pad_byte_next:
		sub ebx, 1
		jne pad_byte
		pop ebx
		pop esi
	finish:
		mov eax, [esp + 8]
		pop edi
		ret

	store_word:
		mov [edi], edx
		add edi, 4
		sub ecx, 1
		je last_bytes
	copy_words:
		mov edx, 7efefeffh             // is one of the four bytes zero?
		mov eax, [esi]
		add edx, eax
		xor eax, 0ffffffffh
		xor eax, edx
		mov edx, [esi]
		add esi, 4
		test eax, 81010100h
		je store_word
		test dl, dl
		je zero_in_0
		test dh, dh
		je zero_in_1
		test edx, 0ff0000h
		je zero_in_2
		test edx, 0ff000000h
		jne store_word
		mov [edi], edx
		jmp word_with_end
	zero_in_2:
		and edx, 0ffffh
		mov [edi], edx
		jmp word_with_end
	zero_in_1:
		and edx, 0ffh
		mov [edi], edx
		jmp word_with_end
	zero_in_0:
		xor edx, edx
		mov [edi], edx
	word_with_end:
		add edi, 4
		xor eax, eax
		sub ecx, 1
		je words_padded
	pad_word_loop:
		xor eax, eax
	pad_word:
		mov [edi], eax
		add edi, 4
		sub ecx, 1
		jne pad_word
	words_padded:
		and ebx, 3
		jne pad_byte
	padded:
		mov eax, [esp + 16]
		pop ebx
		pop esi
		pop edi
		ret
	}
}

// makes room for eax bytes on the stack, touching every page on the way down
// @asm 0x320560
extern "C" __declspec(naked) void __cdecl _chkstk()
{
	__asm
	{
		test eax, eax
		je nothing
		cmp eax, 1000h
		jae pages
		neg eax
		add eax, esp
		add eax, 4
		test [eax], eax
		xchg esp, eax
		mov eax, [eax]                 // the return address moves along
		push eax
	nothing:
		ret
	pages:
		push ecx
		lea ecx, [esp + 8]
	next_page:
		sub ecx, 1000h
		sub eax, 1000h
		test [ecx], eax
		cmp eax, 1000h
		jae next_page
		sub ecx, eax
		mov eax, esp
		test [ecx], eax
		mov esp, ecx
		mov ecx, [eax]
		mov eax, [eax + 4]
		push eax
		ret
	}
}

// opens the frame of a function with __try: pushed are the scope table and the size of the locals
// @asm 0x3205e4
extern "C" __declspec(naked) void __cdecl _SEH_prolog()
{
	__asm
	{
		push offset _except_handler3
		mov eax, fs:[0]
		push eax
		mov eax, [esp + 16]            // size of the locals; ebp takes its place
		mov [esp + 16], ebp
		lea ebp, [esp + 16]
		sub esp, eax
		push ebx
		push esi
		push edi
		mov eax, [ebp - 8]             // return address
		mov [ebp - 24], esp
		push eax
		mov eax, [ebp - 4]             // scope table
		mov dword ptr [ebp - 4], 0ffffffffh
		mov [ebp - 8], eax
		lea eax, [ebp - 16]
		mov fs:[0], eax
		ret
	}
}

// closes such a frame
// @asm 0x32061f
extern "C" __declspec(naked) void __cdecl _SEH_epilog()
{
	__asm
	{
		mov ecx, [ebp - 16]
		mov fs:[0], ecx
		pop ecx
		pop edi
		pop esi
		pop ebx
		leave
		push ecx
		ret
	}
}

// the letters "VC20XC00" in front of the handler, spelled in instructions; they are never run
// @asm 0x320630
extern "C" __declspec(naked) void __cdecl function_320630()
{
	__asm
	{
		push esi
		inc ebx
		xor dh, [eax]
		pop eax
		inc ebx
		xor [eax], dh
	}
}

// the exception handler of every frame with __try: runs the filters from the inner to the outer block
// (exception record, frame, context)
// @asm 0x320638
extern "C" __declspec(naked) int __cdecl _except_handler3()
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 8
		push ebx
		push esi
		push edi
		push ebp
		cld
		mov ebx, [ebp + 12]            // frame
		mov eax, [ebp + 8]             // exception record
		test dword ptr [eax + 4], 6
		jne unwinding
		mov [ebp - 8], eax             // the pointers GetExceptionInformation() hands out
		mov eax, [ebp + 16]
		mov [ebp - 4], eax
		lea eax, [ebp - 8]
		mov [ebx - 4], eax
		mov esi, [ebx + 12]            // current block
		mov edi, [ebx + 8]             // scope table: outer block, filter, handler
	next_block:
		cmp esi, -1
		je not_handled
		lea ecx, [esi + esi*2]
		mov eax, [edi + ecx*4 + 4]
		or eax, eax
		je outer_block                 // a __finally
		push esi
		push ebp
		lea ebp, [ebx + 16]
		xor ebx, ebx
		xor ecx, ecx
		xor edx, edx
		xor esi, esi
		xor edi, edi
		call eax
		pop ebp
		pop esi
		mov ebx, [ebp + 12]
		or eax, eax
		je outer_block
		js go_on
		mov edi, [ebx + 8]             // the filter took it: unwind, then enter the handler for good
		push ebx
		call _global_unwind2
		add esp, 4
		lea ebp, [ebx + 16]
		push esi
		push ebx
		call _local_unwind2
		add esp, 8
		lea ecx, [esi + esi*2]
		push 1
		mov eax, [edi + ecx*4 + 8]
		call _NLG_Notify
		mov eax, [edi + ecx*4]
		mov [ebx + 12], eax
		mov eax, [edi + ecx*4 + 8]
		xor ebx, ebx
		xor ecx, ecx
		xor edx, edx
		xor esi, esi
		xor edi, edi
		call eax
	outer_block:
		mov edi, [ebx + 8]
		lea ecx, [esi + esi*2]
		mov esi, [edi + ecx*4]
		jmp next_block
	go_on:
		mov eax, 0                     // continue execution
		jmp finish
	not_handled:
		mov eax, 1                     // continue the search
		jmp finish
	unwinding:
		push ebp
		lea ebp, [ebx + 16]
		push -1
		push ebx
		call _local_unwind2
		add esp, 8
		pop ebp
		mov eax, 1
	finish:
		pop ebp
		pop edi
		pop esi
		pop ebx
		mov esp, ebp
		pop ebp
		ret
	}
}

// called by longjmp for a frame with __try
// @asm 0x32070a
extern "C" __declspec(naked) void __stdcall _seh_longjmp_unwind(void *jump_buffer)
{
	__asm
	{
		push ebp
		mov ecx, [esp + 8]
		mov ebp, [ecx]
		mov eax, [ecx + 28]
		push eax
		mov eax, [ecx + 24]
		push eax
		call _local_unwind2
		add esp, 8
		pop ebp
		ret 4
	}
}

// __int64 _allmul(__int64 a, __int64 b)
// @asm 0x320bd0
extern "C" __declspec(naked) void __cdecl _allmul()
{
	__asm
	{
		mov eax, [esp + 8]
		mov ecx, [esp + 16]
		or ecx, eax
		mov ecx, [esp + 12]
		jne full
		mov eax, [esp + 4]             // both high halves are zero
		mul ecx
		ret 16
	full:
		push ebx
		mul ecx                        // high a * low b
		mov ebx, eax
		mov eax, [esp + 8]
		mul dword ptr [esp + 20]       // low a * high b
		add ebx, eax
		mov eax, [esp + 8]
		mul ecx
		add edx, ebx
		pop ebx
		ret 16
	}
}

// unwinds every frame inside the given one
// @asm 0x320c04
extern "C" __declspec(naked) void __cdecl _global_unwind2(void *frame)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push ebx
		push esi
		push edi
		push ebp
		push 0
		push 0
		push offset resume
		push dword ptr [ebp + 8]
		call function_36d1dc
	resume:
		pop ebp
		pop edi
		pop esi
		pop ebx
		mov esp, ebp
		pop ebp
		ret
	}
}

// handler that stands guard while the blocks of a frame are unwound: reports a second unwind as a collision
// (exception record, frame, context, dispatcher context)
// @asm 0x320c24
extern "C" __declspec(naked) int __cdecl _unwind_handler()
{
	__asm
	{
		mov ecx, [esp + 4]
		test dword ptr [ecx + 4], 6
		mov eax, 1
		je finish
		mov eax, [esp + 8]
		mov edx, [esp + 16]
		mov [edx], eax
		mov eax, 3
	finish:
		ret
	}
}

// runs the __finally blocks of a frame down to a level
// @asm 0x320c46
extern "C" __declspec(naked) void __cdecl _local_unwind2(void *frame, int level)
{
	__asm
	{
		push ebx
		push esi
		push edi
		mov eax, [esp + 16]            // frame
		push eax
		push -2
		push offset _unwind_handler
		push dword ptr fs:[0]
		mov fs:[0], esp
	next_block:
		mov eax, [esp + 32]            // frame
		mov ebx, [eax + 8]             // scope table
		mov esi, [eax + 12]            // current block
		cmp esi, -1
		je finish
		cmp esi, [esp + 36]            // level
		je finish
		lea esi, [esi + esi*2]
		mov ecx, [ebx + esi*4]
		mov [esp + 8], ecx
		mov [eax + 12], ecx
		cmp dword ptr [ebx + esi*4 + 4], 0
		jne has_filter
		push 101h
		mov eax, [ebx + esi*4 + 8]
		call _NLG_Notify
		call dword ptr [ebx + esi*4 + 8]
	has_filter:
		jmp next_block
	finish:
		pop dword ptr fs:[0]
		add esp, 12
		pop edi
		pop esi
		pop ebx
		ret
	}
}

// int _abnormal_termination(): is the __finally block run by _local_unwind2? (the compiler reserves the name)
// @asm 0x320cae
extern "C" __declspec(naked) int __cdecl abnormal_termination_320cae()
{
	__asm
	{
		xor eax, eax
		mov ecx, fs:[0]
		cmp dword ptr [ecx + 4], offset _unwind_handler
		jne finish
		mov edx, [ecx + 12]
		mov edx, [edx + 12]
		cmp [ecx + 8], edx
		jne finish
		mov eax, 1
	finish:
		ret
	}
}

// tells a debugger where a jump out of a block goes: address in eax, frame in ebp, code on the stack.
// The first entry has the code in ecx already.
// @asm 0x320cd1
extern "C" __declspec(naked) void __stdcall function_320cd1(long)
{
	__asm
	{
		push ebx
		push ecx
		mov ebx, offset data_461f80
		jmp store
		push ebx                       // _NLG_Notify
		push ecx
		mov ebx, offset data_461f80
		mov ecx, [ebp + 8]
	store:
		mov [ebx + 8], ecx
		mov [ebx + 4], eax
		mov [ebx + 12], ebp
		pop ecx
		pop ebx
		ret 4
	}
}

// unsigned __int64 _aulldiv(unsigned __int64 a, unsigned __int64 b)
// @asm 0x320d00
extern "C" __declspec(naked) void __cdecl _aulldiv()
{
	__asm
	{
		push ebx
		push esi
		mov eax, [esp + 24]            // high half of b
		or eax, eax
		jne big_divisor
		mov ecx, [esp + 20]
		mov eax, [esp + 16]
		xor edx, edx
		div ecx
		mov ebx, eax
		mov eax, [esp + 12]
		div ecx
		mov edx, ebx
		jmp finish
	big_divisor:                       // shift both until b fits into 32 bits
		mov ecx, eax
		mov ebx, [esp + 20]
		mov edx, [esp + 16]
		mov eax, [esp + 12]
	shift:
		shr ecx, 1
		rcr ebx, 1
		shr edx, 1
		rcr eax, 1
		or ecx, ecx
		jne shift
		div ebx
		mov esi, eax                   // the quotient may be one too high: multiply back
		mul dword ptr [esp + 24]
		mov ecx, eax
		mov eax, [esp + 20]
		mul esi
		add edx, ecx
		jc too_high
		cmp edx, [esp + 16]
		ja too_high
		jb right
		cmp eax, [esp + 12]
		jbe right
	too_high:
		dec esi
	right:
		xor edx, edx
		mov eax, esi
	finish:
		pop esi
		pop ebx
		ret 16
	}
}

// __int64 _alldiv(__int64 a, __int64 b)
// @asm 0x320d70
extern "C" __declspec(naked) void __cdecl _alldiv()
{
	__asm
	{
		push edi
		push esi
		push ebx
		xor edi, edi                   // counts the negative operands
		mov eax, [esp + 20]
		or eax, eax
		jge a_positive
		inc edi
		mov edx, [esp + 16]
		neg eax
		neg edx
		sbb eax, 0
		mov [esp + 20], eax
		mov [esp + 16], edx
	a_positive:
		mov eax, [esp + 28]
		or eax, eax
		jge b_positive
		inc edi
		mov edx, [esp + 24]
		neg eax
		neg edx
		sbb eax, 0
		mov [esp + 28], eax
		mov [esp + 24], edx
	b_positive:
		or eax, eax
		jne big_divisor
		mov ecx, [esp + 24]
		mov eax, [esp + 20]
		xor edx, edx
		div ecx
		mov ebx, eax
		mov eax, [esp + 16]
		div ecx
		mov edx, ebx
		jmp set_sign
	big_divisor:                       // shift both until b fits into 32 bits
		mov ebx, eax
		mov ecx, [esp + 24]
		mov edx, [esp + 20]
		mov eax, [esp + 16]
	shift:
		shr ebx, 1
		rcr ecx, 1
		shr edx, 1
		rcr eax, 1
		or ebx, ebx
		jne shift
		div ecx
		mov esi, eax                   // the quotient may be one too high: multiply back
		mul dword ptr [esp + 28]
		mov ecx, eax
		mov eax, [esp + 24]
		mul esi
		add edx, ecx
		jc too_high
		cmp edx, [esp + 20]
		ja too_high
		jb right
		cmp eax, [esp + 16]
		jbe right
	too_high:
		dec esi
	right:
		xor edx, edx
		mov eax, esi
	set_sign:
		dec edi
		jne finish
		neg edx
		neg eax
		sbb edx, 0
	finish:
		pop ebx
		pop esi
		pop edi
		ret 16
	}
}

// int strncmp(const char *a, const char *b, unsigned count)
// @asm 0x321340
extern "C" __declspec(naked) int __cdecl strncmp(const char *, const char *, unsigned int)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push edi
		push esi
		push ebx
		mov ecx, [ebp + 16]
		jecxz finish
		mov ebx, ecx
		mov edi, [ebp + 8]
		mov esi, edi
		xor eax, eax
		repne scasb                    // length of a with its end, at most count
		neg ecx
		add ecx, ebx
		mov edi, esi
		mov esi, [ebp + 12]
		repe cmpsb
		mov al, [esi - 1]
		xor ecx, ecx
		cmp al, [edi - 1]
		ja a_less
		je finish
		sub ecx, 2
	a_less:
		not ecx
	finish:
		mov eax, ecx
		pop ebx
		pop esi
		pop edi
		leave
		ret
	}
}
