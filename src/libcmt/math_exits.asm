; C library: how hand-written mathematical functions report an error and leave, and helpers for arguments that are not numbers.
; Begin with __math_exit. While such a function runs, the control word of its caller waits on top of the stack, above it the
; return address and the arguments. eax: kind of error, ecx: name of the function, edx: its number, st: the result so far; the
; new one comes back in st.

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_math.h"
	~

	extern __87except:near
	extern _g_exit_infinity:qword      ; infinity
	extern _g_exit_largest:qword      ; the largest number
	extern _g_exit_one:qword      ; 1.0
	extern _g_exit_scale_down:qword      ; -1536.0
	extern _g_exit_scale_up:qword      ; 1536.0
	extern _g_exit_smallest:qword      ; the smallest normal number
	extern _g_exit_zero:qword      ; 0.0

; the structure for __87except
error_kind	textequ <dword ptr [ebp - 20h]>
error_name	textequ <dword ptr [ebp - 1ch]>
error_x_low	textequ <dword ptr [ebp - 18h]>
error_x_high	textequ <dword ptr [ebp - 14h]>
error_y_low	textequ <dword ptr [ebp - 10h]>
error_y_high	textequ <dword ptr [ebp - 0ch]>
error_result	textequ <qword ptr [ebp - 8]>
saved_control	textequ <word ptr [ebp + 8]>   ; control word of the caller

	include math_errors.inc

_TEXT	segment para public 'CODE'
; reports an error of a function with two arguments
; @asm 0x327f30
	public __startTwoArgErrorHandling
__startTwoArgErrorHandling	proc near
	push ebp
	mov ebp, esp
	add esp, -20h
	mov error_kind, eax
	mov eax, [ebp + 18h]
	mov error_y_low, eax
	mov eax, [ebp + 1ch]
	mov error_y_high, eax
	jmp common
; ... with one
	public _math_report_error
_math_report_error::
	push ebp
	mov ebp, esp
	add esp, -20h
	mov error_kind, eax
common:
	fstp error_result
	mov error_name, ecx
	mov eax, [ebp + 10h]
	mov ecx, [ebp + 14h]
	mov error_x_low, eax
	mov error_x_high, ecx
	lea eax, [ebp + 8]
	lea ecx, [ebp - 20h]
	push eax
	push ecx
	push edx
	call __87except
	add esp, 0ch
	fld error_result
	cmp saved_control, CONTROL_USUAL
	je control_is_usual
	fldcw saved_control
control_is_usual:
	leave
	ret
__startTwoArgErrorHandling	endp
_TEXT	ends

_TEXT2	segment para public 'CODE'   ; at an address of its own, as in the original
; 2 to the power of st
; @asm 0x327f84
	public __twoToTOS
__twoToTOS	proc near
	fld st(0)
	frndint
	fsubr st(1), st
	fxch
	fchs
	f2xm1
	fld1
	faddp st(1), st
	fscale
	fstp st(1)
	ret
__twoToTOS	endp

; masks all exceptions, sets rounding to the nearest number and keeps the precision; the control word of the caller is on the stack above the return address
; @asm 0x327f99
	public __load_CW
__load_CW	proc near
	mov edx, [esp + 4]
	and edx, 300h   ; the precision that is set
	or edx, 7fh   ; mask everything
	mov [esp + 6], dx
	fldcw word ptr [esp + 6]
	ret
__load_CW	endp

; st is no number, its high half is in eax; a signalling one becomes quiet. Returns the kind of error: ERROR_NOT_A_NUMBER for a
; quiet one, ERROR_DOMAIN for a signalling one
; @asm 0x327fb0
	public __convertTOStoQNaN
__convertTOStoQNaN	proc near
	test eax, 80000h   ; quiet
	je signalling
	mov eax, ERROR_NOT_A_NUMBER
	ret
signalling:
	fadd _g_exit_one
	mov eax, ERROR_DOMAIN
	ret
__convertTOStoQNaN	endp

; loads the number at edx. Flags "equal": it is infinite or no number, and eax has its high half; else eax has only the bits of
; its exponent, without sign. The load as 80 bits keeps a signalling one as it is
; @asm 0x327fc9
	public __fload_withFB
__fload_withFB	proc near
	mov eax, [edx + 4]
	and eax, EXPONENT_BITS
	cmp eax, EXPONENT_BITS
	je not_finite
	fld qword ptr [edx]
	ret
not_finite:
	mov eax, [edx + 4]
	sub esp, 0ah
	or eax, 7fff0000h
	mov [esp + 6], eax
	mov eax, [edx + 4]
	mov ecx, [edx]
	shld eax, ecx, 0bh
	shl ecx, 0bh
	mov [esp + 4], eax
	mov [esp], ecx
	fld tbyte ptr [esp]
	add esp, 0ah
	test eax, 0   ; sets the flags to equal
	mov eax, [edx + 4]
	ret
__fload_withFB	endp

; the same test for the number at [esp + 4]
; @asm 0x32800c
	public __checkTOS_withFB
__checkTOS_withFB	proc near
	mov eax, [esp + 8]
	and eax, EXPONENT_BITS
	cmp eax, EXPONENT_BITS
	je not_finite_2
	ret
not_finite_2:
	mov eax, [esp + 8]
	ret
__checkTOS_withFB	endp

; back to the caller of the function without a look at the exceptions; its control word is on the stack
; @asm 0x328022
	public __fast_exit
__fast_exit	proc near
	cmp word ptr [esp], CONTROL_USUAL
	je control_is_usual
	fldcw word ptr [esp]
control_is_usual:
	pop edx
	ret
__fast_exit	endp

; the same with a look at the exceptions: a lost precision is reported if the caller has masked it. The other way round would
; make sense, and __check_overflow_exit does it so; as in the original
; @asm 0x32802f
	public __math_exit
__math_exit	proc near
	mov ax, [esp]
	cmp ax, CONTROL_USUAL
	je control_is_usual_2
	and ax, PRECISION_LOST
	je restore_control
	wait
	fnstsw ax
	and ax, PRECISION_LOST
	je restore_control
	mov eax, ERROR_INEXACT
	call _math_report_error
	pop edx
	ret
restore_control:
	fldcw word ptr [esp]
control_is_usual_2:
	pop edx
	ret
__math_exit	endp

; also looks whether the result is too large for a double, and whether an unmasked loss of precision is to be reported; the
; second entry tests for results that are too small, too
; @asm 0x328059
	public __check_overflow_exit
__check_overflow_exit	proc near
	sub esp, 8
	fst qword ptr [esp]
	mov eax, [esp + 4]
	add esp, 8
	and eax, EXPONENT_BITS
	jmp test_high_half
	public _math_exit_test_range
_math_exit_test_range::
	sub esp, 8
	fst qword ptr [esp]
	mov eax, [esp + 4]
	add esp, 8
	and eax, EXPONENT_BITS
	je underflow
test_high_half:
	cmp eax, EXPONENT_BITS
	je overflow
	mov ax, [esp]
	cmp ax, CONTROL_USUAL
	je control_is_usual_3
	and ax, PRECISION_LOST
	jne restore_control_2
	wait
	fnstsw ax
	and ax, PRECISION_LOST
	je restore_control_2
	mov eax, ERROR_INEXACT
report:
	cmp edx, _operation_pow
	je two_arguments
	call _math_report_error
	pop edx
	ret
two_arguments:
	call __startTwoArgErrorHandling
	pop edx
	ret
restore_control_2:
	fldcw word ptr [esp]
control_is_usual_3:
	pop edx
	ret
underflow:
	fld _g_exit_scale_up
	fxch   ; the exponent comes back into the range
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _g_exit_smallest
	wait
	fnstsw ax
	sahf
	mov eax, ERROR_UNDERFLOW
	jae report
	fmul _g_exit_zero
	jmp report
overflow:
	fld _g_exit_scale_down
	fxch
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _g_exit_largest
	wait
	fnstsw ax
	sahf
	mov eax, ERROR_OVERFLOW
	jbe report
	fmul _g_exit_infinity
	jmp report
__check_overflow_exit	endp
_TEXT2	ends
	end
