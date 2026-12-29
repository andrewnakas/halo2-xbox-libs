// Functions for the floating point unit, written by hand: acos, a part of fmod, and the conversion to a whole number. Their relatives are
// in the files math_*.asm; of these math_exits.asm explains how such a function ends. "Compiled code" calls the functions with names in
// _CI: it has the arguments in registers of the unit already.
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

// Does the work of acos for calls from compiled code: takes the argument from st and returns the result there.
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

// Returns the angle whose cosine is x, in radians: atan2(sqrt((1 + x) * (1 - x)), x). An x below -1 or above 1 is a domain error.
// @asm 0x322bec
extern "C" __declspec(naked) double __cdecl acos(double)
{
	__asm
	{
		lea edx, [esp + 4]
		call _fload_withFB
	// acos_loaded: _CIacos comes in here. x is in st, and at [esp + 8] after the push; eax and the flags are as from _fload_withFB:
	// the exponent of x, or "equal" for an infinite number or a NaN
		push edx
		fstcw word ptr [esp]           // the control word of the caller waits on the stack
		je special
		cmp word ptr [esp], k_x87_usual
		je control_word_set
		call _load_CW
	control_word_set:
		cmp eax, k_double_high_1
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
		mov edx, _operation_acos
		lea ecx, g_acos_name
		jmp _math_exit
	not_below_1:                       // eax has only the exponent of x. Equal: 1 <= |x| < 2, above: |x| >= 2
		ja out_of_range
		mov eax, [esp + 12]
		mov ecx, eax
		and eax, k_double_high_fraction
		or eax, [esp + 8]
		jne out_of_range
		and ecx, 80000000h             // the sign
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
		test eax, k_double_high_fraction
		jne no_number
		cmp dword ptr [esp + 8], 0
		jne no_number
	out_of_range:
		fstp st(0)
		fld tbyte ptr g_indefinite
		mov eax, _DOMAIN
	report:
		cmp g_skip_math_errors, 0
		jne _fast_exit
		mov edx, _operation_acos
		lea ecx, g_acos_name
		call math_report_error
		pop edx
		ret
	}
}

// Returns the remainder of st(1) divided by st, two finite numbers, in st. fprem does a part of the division each time, so it is
// repeated until it says that it has finished. The dispatcher (math_dispatch.asm) jumps here for fmod.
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

// Returns the number in st as a whole number of 64 bits in edx:eax, rounded toward zero. fistp rounds as the control word says, usually
// to the nearest number; if that went away from zero, the result is taken back by one. The compiler calls this for (int)x. As in the
// original _ftol2 does not take back a result of -2^63: a number just above that, such as -2^63 + 0.5, gives -2^63 and not -2^63 + 1.
// Only a number of 80 bits can lie there, no double.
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
		fsubp st(1), st                // the number minus the rounded one
		test edx, edx
		jns positive
		fstp dword ptr [esp]
		mov ecx, [esp]
		xor ecx, 80000000h
		add ecx, 7fffffffh             // carry if the difference was above 0: rounded down, away from zero
		adc eax, 0
		mov edx, [esp + 20]
		adc edx, 0
		jmp finish
	positive:
		fstp dword ptr [esp]
		mov ecx, [esp]
		add ecx, 7fffffffh             // carry if the difference is below 0: rounded up, away from zero
		sbb eax, 0
		mov edx, [esp + 20]
		sbb edx, 0
		jmp finish
	low_is_zero:
		mov edx, [esp + 20]
		test edx, 7fffffffh            // 0, or the lowest number that there is: is not taken back
		jne not_zero
		fstp dword ptr [esp + 24]
		fstp dword ptr [esp + 24]
	finish:
		leave
		ret
	}
}
