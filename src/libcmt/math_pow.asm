; pow, written by hand for the floating point unit: x to the power of y is 2 to the power of y * log2(x) if x is above 0; an x below 0 and 0
; itself have cases of their own. Begin with __pow_default. The ways out are in math_exits.asm.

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
; Returns x to the power of y, both on the stack.
; @asm 0x372d44
	public _pow
_pow	proc near
	jmp __pow_default
	align 4
_pow	endp

; Does the work of pow for calls from compiled code: x is in st(1) and y in st, and the result comes back in st.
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

; Returns x to the power of y in st. The second entry, _pow_loaded, is for calls that have loaded y already and have its high half in eax;
; of that the exponent bits count, and for an infinite y or a NaN the fraction too: __fload_withFB leaves in eax what is needed. After the
; push the control word of the caller is on the stack; above it are the return address, x at [esp + 8] and y at [esp + 10h].
;
; For x above 0 the formula holds (x_positive). For x below 0 y must be a whole number, else it is a domain error; the result is that of
; -x, negative if y is odd (x_negative). 0 to a power below 0 is a division by zero, to one above 0 it is 0, and to 0 it is 1 (x_small).
; An infinite x or y goes to __powhlp (infinite). If one of them is a NaN the result is a NaN too (y_no_number, x_no_number). As in the
; original pow reports a quiet NaN as a domain error, and a signaling one as ERROR_NOT_A_NUMBER, which raises no exception: all other
; functions here do it the other way round.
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
	je x_small   ; 0 or a denormal number
y_loaded:
	mov cl, [esp + 0fh]
	and cl, 80h
	jne x_negative
x_positive:   ; the formula; cl is 1 if the result has to be negative
	fyl2x
	call __twoToTOS
	cmp cl, 1   ; INTEGER_ODD
	jne result_ready
	fchs
result_ready:   ; the result is in st; the way out tests it
	cmp _g_skip_math_errors, 0
	jne __fast_exit
	lea ecx, _g_pow_name
	mov edx, OPERATION_POW
	jmp _math_exit_test_range
report:   ; the error in eax, with the result in st
	cmp _g_skip_math_errors, 0
	jne __fast_exit
	lea ecx, _g_pow_name
	mov edx, OPERATION_POW
	call __startTwoArgErrorHandling
	pop edx
	ret
y_no_number:
	lea edx, [esp + 8]
	call __fload_withFB
	test byte ptr [esp + 16h], 8   ; is y quiet?
	jne report_domain
	inc ecx   ; not 0 now, whatever __fload_withFB has left in it: y is a signaling NaN, and that is not reported yet
	jmp both_loaded
report_domain:
	faddp st(1), st
	mov eax, ERROR_DOMAIN
	jmp report
x_no_number:
	test byte ptr [esp + 0eh], 8   ; is x quiet?
	jne report_domain
report_not_a_number:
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
	jne report_not_a_number
	sub esp, RESULT_AND_STATE   ; __powhlp must not change the state of the unit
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
	add esp, RESULT_AND_STATE
	test eax, eax
	je __fast_exit
	mov eax, ERROR_DOMAIN
	jmp report
x_small:   ; a denormal number is an ordinary one, the rest is for 0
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
	mov ch, [esp + 0fh]   ; the sign of x: -0 to an odd power is negative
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

; Is st a whole number? Returns INTEGER_NONE, INTEGER_ODD or INTEGER_EVEN in cl, and takes st off.
; @asm 0x372f31
	public _pow_integer_kind
_pow_integer_kind	proc near
	fld st(0)
	frndint
	fcomp st(1)
	mov cl, INTEGER_NONE
	wait
	fnstsw ax
	sahf
	jne no_whole_number
	fmul _g_pow_half
	inc cl   ; INTEGER_ODD
	fld st(0)
	frndint
	fcompp
	wait
	fnstsw ax
	sahf
	jne type_known
	inc cl   ; INTEGER_EVEN
type_known:
	ret
no_whole_number:
	fstp st(0)
	ret
_pow_integer_kind	endp
_TEXT	ends
	end
