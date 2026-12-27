; C library: asin for the floating point unit. Begin with _asin. Its sister acos is in math_x87.cpp.

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_math.h"
	~

	extern __checkTOS_withFB:near
	extern __convertTOStoQNaN:near
	extern __fast_exit:near
	extern __fload_withFB:near
	extern __load_CW:near
	extern __math_exit:near
	extern _g_asin_name:dword      ; "asin"
	extern _g_half_pi:tbyte      ; half of pi
	extern _g_indefinite:tbyte      ; the result of an invalid operation
	extern _g_skip_math_errors:dword      ; leave without a look at the exceptions
	extern _math_report_error:near

	include math_errors.inc

_TEXT	segment para public 'CODE'
; asin of st
; @asm 0x373014
	public __CIasin
__CIasin	proc near
	sub esp, 0ch
	fst qword ptr [esp]
	call __checkTOS_withFB
	call _asin_loaded
	add esp, 0ch
	ret
__CIasin	endp

; double asin(double x) = atan2(x, sqrt((1 + x) * (1 - x))); beyond -1..1 a domain error
; @asm 0x373028
	public _asin
_asin	proc near
	lea edx, [esp + 4]
	call __fload_withFB
; x in st and on the stack, eax and the flags as from __fload_withFB
	public _asin_loaded
_asin_loaded::
	push edx
	wait
	fnstcw word ptr [esp]
	je special
	cmp word ptr [esp], CONTROL_USUAL
	je control_set
	call __load_CW
control_set:
	cmp eax, HIGH_HALF_OF_1
	jae not_below_1
	fld1
	fadd st, st(1)
	fld1
	fsub st, st(2)
	fmulp st(1), st
	fsqrt
	fpatan
finish:
	cmp _g_skip_math_errors, 0
	jne __fast_exit
	mov edx, OPERATION_ASIN
	lea ecx, _g_asin_name
	jmp __math_exit
not_below_1:
	ja out_of_range   ; the sign is not in eax: this is for -2 and less, 2 and more
	mov eax, [esp + 0ch]
	mov ecx, eax
	and eax, FRACTION_BITS
	or eax, [esp + 8]
	jne out_of_range
	and ecx, 80000000h
	fstp st(0)
	fld _g_half_pi
	je finish
	fchs
	jmp finish
no_number:
	call __convertTOStoQNaN
	jmp report
special:
	test eax, FRACTION_BITS
	jne no_number
	cmp dword ptr [esp + 8], 0
	jne no_number
out_of_range:
	fstp st(0)
	fld _g_indefinite
	mov eax, ERROR_DOMAIN
report:
	cmp _g_skip_math_errors, 0
	jne __fast_exit
	mov edx, OPERATION_ASIN
	lea ecx, _g_asin_name
	call _math_report_error
	pop edx
	ret
_asin	endp
_TEXT	ends
	end
