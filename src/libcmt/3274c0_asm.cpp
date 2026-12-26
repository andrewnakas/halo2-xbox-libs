// C runtime, hand-written part: calls a block of a function (a handler or a destructor call) in the frame of that
// function, and the 64-bit division that gives quotient and remainder.
// @flags /O1
#include "crt_eh.h"

extern "C" void __stdcall function_320cd1();    // tells a debugger about the jump: address in eax, code in ecx and on the stack

// `code` is for the debugger; returns what the block returns, for a handler the address to go on at
// @asm 0x3274c0
extern "C" __declspec(naked) void *__stdcall _CallSettingFrame(void *, EHRegistrationNode *, unsigned long)
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 4
		push ebx
		push ecx
		mov eax, [ebp + 12]            // node
		add eax, 12
		mov [ebp - 4], eax             // the frame of its function
		mov eax, [ebp + 8]             // block
		push ebp
		push dword ptr [ebp + 16]      // code
		mov ecx, [ebp + 16]
		mov ebp, [ebp - 4]
		call function_320cd1
		push esi
		push edi
		call eax
		pop edi
		pop esi
		mov ebx, ebp
		pop ebp
		mov ecx, [ebp + 16]
		push ebp
		mov ebp, ebx
		cmp ecx, 100h
		jne not_a_handler
		mov ecx, 2
	not_a_handler:
		push ecx
		call function_320cd1
		pop ebp
		pop ecx
		pop ebx
		leave
		ret 12
	}
}

// unsigned a / b in edx:eax, a % b in ebx:ecx
// @asm 0x3281a0
extern "C" __declspec(naked) void __cdecl _aulldvrm()
{
	__asm
	{
		push esi
		mov eax, [esp + 20]            // high half of b
		or eax, eax
		jne big_divisor
		mov ecx, [esp + 16]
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
	shift:
		shr ecx, 1
		rcr ebx, 1
		shr edx, 1
		rcr eax, 1
		or ecx, ecx
		jne shift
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
