// C runtime, hand-written part: shifts and remainders of 64-bit numbers. Shifts: number in edx:eax, count in cl.
// @flags /O1

// @asm 0x372c50
extern "C" __declspec(naked) void __cdecl _aullshr()
{
	__asm
	{
		cmp cl, 64
		jae all_gone
		cmp cl, 32
		jae high_only
		shrd eax, edx, cl
		shr edx, cl
		ret
	high_only:
		mov eax, edx
		xor edx, edx
		and cl, 31
		shr eax, cl
		ret
	all_gone:
		xor eax, eax
		xor edx, edx
		ret
	}
}

// unsigned a % b
// @asm 0x372c70
extern "C" __declspec(naked) void __cdecl _aullrem()
{
	__asm
	{
		push ebx
		mov eax, [esp + 20]            // high half of b
		or eax, eax
		jne big_divisor
		mov ecx, [esp + 16]
		mov eax, [esp + 12]
		xor edx, edx
		div ecx
		mov eax, [esp + 8]
		div ecx
		mov eax, edx
		xor edx, edx
		jmp finish
	big_divisor:                       // shift both until b fits into 32 bits
		mov ecx, eax
		mov ebx, [esp + 16]
		mov edx, [esp + 12]
		mov eax, [esp + 8]
	shift:
		shr ecx, 1
		rcr ebx, 1
		shr edx, 1
		rcr eax, 1
		or ecx, ecx
		jne shift
		div ebx
		mov ecx, eax                   // the quotient may be one too high: multiply back
		mul dword ptr [esp + 20]
		xchg ecx, eax
		mul dword ptr [esp + 16]
		add edx, ecx
		jc too_high
		cmp edx, [esp + 12]
		ja too_high
		jb right
		cmp eax, [esp + 8]
		jbe right
	too_high:
		sub eax, [esp + 16]
		sbb edx, [esp + 20]
	right:                             // a - the product
		sub eax, [esp + 8]
		sbb edx, [esp + 12]
		neg edx
		neg eax
		sbb edx, 0
	finish:
		pop ebx
		ret 16
	}
}

// @asm 0x372cf0
extern "C" __declspec(naked) void __cdecl _allshr()
{
	__asm
	{
		cmp cl, 64
		jae sign_only
		cmp cl, 32
		jae high_only
		shrd eax, edx, cl
		sar edx, cl
		ret
	high_only:
		mov eax, edx
		sar edx, 31
		and cl, 31
		sar eax, cl
		ret
	sign_only:
		sar edx, 31
		mov eax, edx
		ret
	}
}

// signed a % b, with the sign of a
// @asm 0x373150
extern "C" __declspec(naked) void __cdecl _allrem()
{
	__asm
	{
		push ebx
		push edi
		xor edi, edi                   // 1: a is negative
		mov eax, [esp + 16]
		or eax, eax
		jge a_positive
		inc edi
		mov edx, [esp + 12]
		neg eax
		neg edx
		sbb eax, 0
		mov [esp + 16], eax
		mov [esp + 12], edx
	a_positive:
		mov eax, [esp + 24]
		or eax, eax
		jge b_positive
		mov edx, [esp + 20]
		neg eax
		neg edx
		sbb eax, 0
		mov [esp + 24], eax
		mov [esp + 20], edx
	b_positive:
		or eax, eax
		jne big_divisor
		mov ecx, [esp + 20]
		mov eax, [esp + 16]
		xor edx, edx
		div ecx
		mov eax, [esp + 12]
		div ecx
		mov eax, edx
		xor edx, edx
		dec edi
		jns negate
		jmp finish
	big_divisor:                       // shift both until b fits into 32 bits
		mov ebx, eax
		mov ecx, [esp + 20]
		mov edx, [esp + 16]
		mov eax, [esp + 12]
	shift:
		shr ebx, 1
		rcr ecx, 1
		shr edx, 1
		rcr eax, 1
		or ebx, ebx
		jne shift
		div ecx
		mov ecx, eax                   // the quotient may be one too high: multiply back
		mul dword ptr [esp + 24]
		xchg ecx, eax
		mul dword ptr [esp + 20]
		add edx, ecx
		jc too_high
		cmp edx, [esp + 16]
		ja too_high
		jb right
		cmp eax, [esp + 12]
		jbe right
	too_high:
		sub eax, [esp + 20]
		sbb edx, [esp + 24]
	right:                             // the product - a: the wrong sign for a positive a
		sub eax, [esp + 12]
		sbb edx, [esp + 16]
		dec edi
		jns finish
	negate:
		neg edx
		neg eax
		sbb edx, 0
	finish:
		pop edi
		pop ebx
		ret 16
	}
}

// @asm 0x3732b0
extern "C" __declspec(naked) void __cdecl _allshl()
{
	__asm
	{
		cmp cl, 64
		jae all_gone
		cmp cl, 32
		jae low_only
		shld edx, eax, cl
		shl eax, cl
		ret
	low_only:
		mov edx, eax
		xor eax, eax
		and cl, 31
		shl edx, cl
		ret
	all_gone:
		xor eax, eax
		xor edx, edx
		ret
	}
}
