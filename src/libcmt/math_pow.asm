; C library: pow for the floating point unit, 2 to the power of y * log2(x), with its special cases. Begin with __pow_default.

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_math.h"
	~

	extern __fast_exit:near
	extern __fload_withFB:near
	extern __load_CW:near
	extern __powhlp:near
	extern __startTwoArgErrorHandling:near
	extern __twoToTOS:near
	extern _g_dispatch_infinity_80:tbyte      ; infinity
	extern _g_indefinite:tbyte      ; the result of an invalid operation
	extern _g_pow_half:qword      ; 0.5
	extern _g_pow_name:dword      ; "pow"
	extern _g_skip_math_errors:dword      ; leave without a look at the exceptions
	extern _math_exit_test_range:near

	include math_errors.inc

_TEXT	segment para public 'CODE'
; pow, arguments on the stack
; @asm 0x372d44
	public _pow
_pow	proc near
	jmp __pow_default
	align 4
_pow	endp

; pow, x in st(1) and y in st
; @asm 0x372d48
	public __CIpow
__CIpow	proc near
	jmp pow_registers
pow_registers:
	sub esp, 14h
	fxch
	fstp qword ptr [esp]
	fst qword ptr [esp + 8]
	mov eax, [esp + 0ch]
	call _pow_loaded
	add esp, 14h
	ret
__CIpow	endp

; pow; the second entry has loaded y, its high half is in eax. The control word waits on the stack, the arguments above it
; @asm 0x372d63
	public __pow_default
__pow_default	proc near
	lea edx, [esp + 0ch]
	call __fload_withFB
	public _pow_loaded
_pow_loaded::
	mov ecx, eax
	push eax
	wait
	fnstcw word ptr [esp]
	cmp word ptr [esp], CONTROL_USUAL
	je control_set
	call __load_CW
control_set:
	and ecx, EXPONENT_BITS
	lea edx, [esp + 8]
	cmp ecx, EXPONENT_BITS
	je y_special
	call __fload_withFB
	je x_special
	test eax, EXPONENT_BITS
	je x_small
y_loaded:
	mov cl, [esp + 0fh]
	and cl, 80h
	jne x_negative
x_positive:
	fyl2x
	call __twoToTOS
	cmp cl, 1
	jne result_ready
	fchs
result_ready:
	cmp _g_skip_math_errors, 0
	jne __fast_exit
	lea ecx, _g_pow_name
	mov edx, _operation_pow
	jmp _math_exit_test_range
report:
	cmp _g_skip_math_errors, 0
	jne __fast_exit
	lea ecx, _g_pow_name
	mov edx, _operation_pow
	call __startTwoArgErrorHandling
	pop edx
	ret
y_no_number:
	lea edx, [esp + 8]
	call __fload_withFB
	test byte ptr [esp + 16h], 8   ; quiet
	jne signalling
	inc ecx
	jmp both_loaded
signalling:
	faddp st(1), st
	mov eax, ERROR_DOMAIN
	jmp report
x_no_number:
	test byte ptr [esp + 0eh], 8   ; quiet
	jne signalling
quiet:
	faddp st(1), st
	mov eax, ERROR_NOT_A_NUMBER
	jmp report
x_special:
	xor ecx, ecx
	jmp both_loaded
y_special:
	xor ecx, ecx
	and eax, FRACTION_BITS
	or eax, [esp + 10h]
	jne y_no_number
	lea edx, [esp + 8]
	call __fload_withFB
both_loaded:
	mov eax, [esp + 0ch]
	mov edx, eax
	and eax, EXPONENT_BITS
	and edx, FRACTION_BITS
	cmp eax, EXPONENT_BITS
	jne infinite
	or edx, [esp + 8]
	jne x_no_number
infinite:
	test ecx, ecx
	jne quiet
	sub esp, 74h
	mov ecx, esp
	push ecx
	sub esp, 10h
	fstp qword ptr [esp]
	fstp qword ptr [esp + 8]
	wait
	fnsave dword ptr [ecx + 8]
	call __powhlp
	add esp, 10h
	pop ecx
	frstor dword ptr [ecx + 8]
	fld qword ptr [ecx]
	add esp, 74h
	test eax, eax
	je __fast_exit
	mov eax, ERROR_DOMAIN
	jmp report
x_small:
	mov eax, [esp + 0ch]
	and eax, FRACTION_BITS
	or eax, [esp + 8]
	jne y_loaded
	fstp st(0)
	mov eax, [esp + 14h]
	and eax, 7fffffffh
	or eax, [esp + 10h]
	je one
	call _pow_integer_kind
	mov ch, [esp + 0fh]
	shr ch, 7
	test dword ptr [esp + 17h], 80h
	je zero
	fld _g_dispatch_infinity_80
	test cl, ch
	je division_by_zero
	fchs
division_by_zero:
	mov eax, ERROR_DIVISION
	jmp report
zero:
	fldz
	test cl, ch
	je __fast_exit
	fchs
	jmp __fast_exit
one:
	fstp st(0)
	fld1
	jmp __fast_exit
x_negative:
	fld st(1)
	call _pow_integer_kind
	fchs
	test cl, cl
	jne x_positive
	fstp st(0)
	fstp st(0)
	fld _g_indefinite
	mov eax, ERROR_DOMAIN
	jmp report
__pow_default	endp

; is st a whole number? cl = 0: no, 1: odd, 2: even
; @asm 0x372f31
	public _pow_integer_kind
_pow_integer_kind	proc near
	fld st(0)
	frndint
	fcomp st(1)
	mov cl, 0
	wait
	fnstsw ax
	sahf
	jne no_whole_number
	fmul _g_pow_half
	inc cl
	fld st(0)
	frndint
	fcompp
	wait
	fnstsw ax
	sahf
	jne type_known
	inc cl
type_known:
	ret
no_whole_number:
	fstp st(0)
	ret
_pow_integer_kind	endp
_TEXT	ends
	end
