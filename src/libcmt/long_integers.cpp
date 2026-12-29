// Multiplication, division, remainder and shifts of 64-bit numbers, written by hand. The compiler calls these functions for such
// numbers. Begin with _aulldiv; the other divisions and the remainders work in the same way. a and b are on the stack, and the
// function takes them off; the result is in edx:eax (edx is the high half). The shifts have the number in edx:eax and the count in cl.
//
// How to divide: if b fits into 32 bits the processor can do it in two steps, the high half first. If not, both numbers are shifted to
// the right until b fits. The quotient that comes out is right or one too high: a multiplication with b tells which.
// @flags /O1

// Shifts a (edx:eax) and b (ecx:ebx) to the right together, until b fits into ebx.
#define SHIFT_UNTIL_B_FITS \
	__asm shift: \
	__asm shr ecx, 1 \
	__asm rcr ebx, 1 \
	__asm shr edx, 1 \
	__asm rcr eax, 1 \
	__asm or ecx, ecx \
	__asm jne shift

// ---- multiplication and division

// Returns the low 64 bits of a * b, which are the same with and without sign.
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

// Returns a / b without sign. Division by zero is an exception of the processor.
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
		mov ecx, [esp + 20]            // b fits: the high half of a first, then what remains of it with the low half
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
		SHIFT_UNTIL_B_FITS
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

// Returns a / b with sign, rounded toward zero.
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
		mov ecx, [esp + 24]            // b fits: two divisions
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
	set_sign:                          // negative if just one operand was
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

// Returns a / b without sign in edx:eax, and the remainder in ebx:ecx (ebx is the high half).
// @asm 0x3281a0
extern "C" __declspec(naked) void __cdecl _aulldvrm()
{
	__asm
	{
		push esi
		mov eax, [esp + 20]            // high half of b
		or eax, eax
		jne big_divisor
		mov ecx, [esp + 16]            // b fits: two divisions
		mov eax, [esp + 12]
		xor edx, edx
		div ecx
		mov ebx, eax
		mov eax, [esp + 8]
		div ecx
		mov esi, eax
		mov eax, ebx                   // quotient * b
		mul dword ptr [esp + 16]
		mov ecx, eax
		mov eax, esi
		mul dword ptr [esp + 16]
		add edx, ecx
		jmp remainder
	big_divisor:                       // shift both until b fits into 32 bits
		mov ecx, eax
		mov ebx, [esp + 16]
		mov edx, [esp + 12]
		mov eax, [esp + 8]
		SHIFT_UNTIL_B_FITS
		div ebx
		mov esi, eax                   // the quotient may be one too high: multiply back
		mul dword ptr [esp + 20]
		mov ecx, eax
		mov eax, [esp + 16]
		mul esi
		add edx, ecx
		jc too_high
		cmp edx, [esp + 12]
		ja too_high
		jb right
		cmp eax, [esp + 8]
		jbe right
	too_high:
		dec esi
		sub eax, [esp + 16]
		sbb edx, [esp + 20]
	right:
		xor ebx, ebx
	remainder:                         // a - the product
		sub eax, [esp + 8]
		sbb edx, [esp + 12]
		neg edx
		neg eax
		sbb edx, 0
		mov ecx, edx
		mov edx, ebx
		mov ebx, ecx
		mov ecx, eax
		mov eax, esi
		pop esi
		ret 16
	}
}

// ---- remainders

// Returns a % b without sign.
// @asm 0x372c70
extern "C" __declspec(naked) void __cdecl _aullrem()
{
	__asm
	{
		push ebx
		mov eax, [esp + 20]            // high half of b
		or eax, eax
		jne big_divisor
		mov ecx, [esp + 16]            // b fits: two divisions; only the remainder counts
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
		SHIFT_UNTIL_B_FITS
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

// Returns a % b with sign. The result has the sign of a.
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
		mov ecx, [esp + 20]            // b fits: two divisions; only the remainder counts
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

// ---- shifts

// Shifts edx:eax to the right by cl bits, without sign: zeros come in. 64 bits and more leave 0.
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

// Shifts edx:eax to the right by cl bits, with sign: copies of the sign come in. 64 bits and more leave 0 or -1.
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

// Shifts edx:eax to the left by cl bits. 64 bits and more leave 0.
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
