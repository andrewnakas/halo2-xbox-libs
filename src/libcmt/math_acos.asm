; acos, written by hand for the floating point unit. Begin with _acos. Its sister asin is in math_asin.asm; the ways out are in
; math_exits.asm.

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
	extern _g_acos_name:dword      ; "acos"
	extern _g_indefinite:tbyte      ; the result of an invalid operation
	extern _g_skip_math_errors:dword      ; leave without a look at the exceptions
	extern _math_report_error:near

	include math_errors.inc

_TEXT	segment para public 'CODE'
; Does the work of acos for calls from compiled code: takes the argument from st and returns the result there.
; @asm 0x322bd8
	public __CIacos
__CIacos	proc near
	sub esp, 0ch
	fst qword ptr [esp]
	call __checkTOS_withFB
	call _acos_loaded
	add esp, 0ch
	ret
__CIacos	endp

; Returns the angle whose cosine is x, in radians: atan2(sqrt((1 + x) * (1 - x)), x). An x below -1 or above 1 is a domain error.
; @asm 0x322bec
	public _acos
_acos	proc near
	lea edx, [esp + 4]
	call __fload_withFB
; __CIacos comes in here. x is in st and on the stack; eax and the flags are as from __fload_withFB: "equal" for infinity or a NaN, with
; the high half of x in eax, else its exponent bits
	public _acos_loaded
_acos_loaded::
	push edx                 ; at [esp], where the control word of the caller waits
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
	fxch st(1)
	fpatan
finish:
	cmp _g_skip_math_errors, 0
	jne __fast_exit
	mov edx, OPERATION_ACOS
	lea ecx, _g_acos_name
	jmp __math_exit
not_below_1:   ; eax has only the exponent of x. Equal: 1 <= |x| < 2, above: |x| >= 2
	ja out_of_range
	mov eax, [esp + 0ch]
	mov ecx, eax
	and eax, FRACTION_BITS
	or eax, [esp + 8]
	jne out_of_range
	and ecx, SIGN_BIT
	fstp st(0)
	je is_1
	fldpi
	jmp finish
is_1:
	fldz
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
	mov edx, OPERATION_ACOS
	lea ecx, _g_acos_name
	call _math_report_error
	pop edx
	ret
_acos	endp
_TEXT	ends
	end
