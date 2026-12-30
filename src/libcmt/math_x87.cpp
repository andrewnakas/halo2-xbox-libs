// Functions for the floating point unit, written by hand: a part of fmod, and the conversion to a whole number. Their relatives are in the
// files math_*.asm.
// @flags /O1
#include "crt_math.h"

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
