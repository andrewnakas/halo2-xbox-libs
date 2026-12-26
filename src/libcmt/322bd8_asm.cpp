// C runtime, hand-written part: acos on the floating point unit, and the comparisons of strings without regard to case
// for plain ASCII.
// @flags /O1
extern "C"
{
	void __cdecl _checkTOS_withFB();        // flags of the number at [esp + 4], its high half in eax
	void __cdecl _fload_withFB();           // loads the number at edx, the same results
	void __cdecl _load_CW();                // sets the usual control word, the old one waits on the stack
	void __cdecl _fast_exit();
	void __cdecl _math_exit();              // looks for exceptions: function number in edx, name in ecx
	void __cdecl function_327f47();         // the same as a call, eax: kind of error
	void __cdecl _convertTOStoQNaN();
	void __cdecl acos_322bf5();
	extern int data_480cd4;                 // leave without a look at the exceptions
	extern char data_461fb4[];              // "acos"
	extern unsigned char data_462738[];     // the result for an argument out of range, 80 bits
}

// acos of st0
// @asm 0x322bd8
extern "C" __declspec(naked) void __cdecl function_322bd8()
{
	__asm
	{
		sub esp, 12
		fst qword ptr [esp]
		call _checkTOS_withFB
		call acos_322bf5
		add esp, 12
		ret
	}
}

// double acos(double x) = atan2(sqrt((1 + x) * (1 - x)), x)
// @asm 0x322bec
extern "C" __declspec(naked) double __cdecl acos(double)
{
	__asm
	{
		lea edx, [esp + 4]
		call _fload_withFB
	// acos_322bf5: x in st0 and at [esp + 8] behind the push, its high half in eax, equal: infinite or no number
		push edx
		fstcw word ptr [esp]
		je special
		cmp word ptr [esp], 27fh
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
		cmp data_480cd4, 0
		jne _fast_exit
		mov edx, 13
		lea ecx, data_461fb4
		jmp _math_exit
	not_below_1:
		ja out_of_range                // negative numbers, too, are above in this comparison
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
		fld tbyte ptr data_462738
		mov eax, 1
	report:
		cmp data_480cd4, 0
		jne _fast_exit
		mov edx, 13
		lea ecx, data_461fb4
		call function_327f47
		pop edx
		ret
	}
}

