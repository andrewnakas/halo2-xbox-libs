// Functions for the floating point unit, written by hand: acos, fmod, and the conversion to an integer. Their relatives are in
// the files math_*.asm.
// @flags /O1
#include "crt_math.h"

extern "C"
{
	void __cdecl _checkTOS_withFB();        // these are in math_exits.asm
	void __cdecl _fload_withFB();
	void __cdecl _load_CW();
	void __cdecl _fast_exit();
	void __cdecl _math_exit();
	void __cdecl _convertTOStoQNaN();
	void __cdecl math_report_error();
	void __cdecl acos_loaded();             // an entry inside of acos
	extern int g_skip_math_errors;
	extern char g_acos_name[];
	extern unsigned char g_indefinite[];
}

// acos for calls from compiled code, with the argument on the floating point stack.
// @asm 0x322bd8
extern "C" __declspec(naked) void __cdecl _CIacos()
{
	__asm
	{
		sub esp, 12
		fst qword ptr [esp]
		call _checkTOS_withFB
		call acos_loaded
		add esp, 12
		ret
	}
}

// acos(x) = atan2(sqrt((1 + x) * (1 - x)), x). Out of -1..1: a domain error.
// @asm 0x322bec
extern "C" __declspec(naked) double __cdecl acos(double)
{
	__asm
	{
		lea edx, [esp + 4]
		call _fload_withFB
	// acos_loaded: x in st and at [esp + 8] behind the push; eax and the flags as from _fload_withFB
		push edx
		fstcw word ptr [esp]
		je special
		cmp word ptr [esp], 27fh       // what a program normally has
		je control_word_set
		call _load_CW
	control_word_set:
		cmp eax, 3ff00000h
		jae not_below_1
		fld1
		fadd st, st(1)
		fld1
		fsub st, st(2)
		fmulp st(1), st
		fsqrt
		fxch st(1)
		fpatan
	finish:
		cmp g_skip_math_errors, 0
		jne _fast_exit
		mov edx, 13                    // _operation_acos
		lea ecx, g_acos_name
		jmp _math_exit
	not_below_1:
		ja out_of_range                // the sign is not in eax: -2 and less, 2 and more
		mov eax, [esp + 12]
		mov ecx, eax
		and eax, 0fffffh
		or eax, [esp + 8]
		jne out_of_range
		and ecx, 80000000h
		fstp st(0)
		je is_1
		fldpi
		jmp finish
	is_1:
		fldz
		jmp finish
	no_number:
		call _convertTOStoQNaN
		jmp report
	special:
		test eax, 0fffffh
		jne no_number
		cmp dword ptr [esp + 8], 0
		jne no_number
	out_of_range:
		fstp st(0)
		fld tbyte ptr g_indefinite
		mov eax, 1                     // a domain error
	report:
		cmp g_skip_math_errors, 0
		jne _fast_exit
		mov edx, 13                    // _operation_acos
		lea ecx, g_acos_name
		call math_report_error
		pop edx
		ret
	}
}

// The remainder of two finite numbers: st(1) by st. fprem is repeated until it has finished.
// @asm 0x373b74
extern "C" __declspec(naked) void __cdecl fmod_finite()
{
	__asm
	{
		fxch st(1)
	again:
		fprem
		fstsw ax
		fwait
		sahf
		jp again
		fstp st(1)
		ret
	}
}

// The number on the floating point stack as an integer of 64 bits, rounded towards zero. fistp rounds as the control word says;
// the sign of the difference tells whether to step back by one.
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
