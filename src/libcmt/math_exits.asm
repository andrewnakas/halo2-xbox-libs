; What the hand-written functions without a dispatcher share (acos, asin, pow): loading arguments that may be special, the control word,
; 2 to a power, and the ways out, with and without a look for errors. Begin with __math_exit.
;
; While such a function runs, the control word of its caller waits on top of the stack; above it are the return address and the arguments.
; The ways out expect it there. The number of the function is in edx and the address of its name in ecx, the result in st. An error is in
; eax (ERROR_..); a function that reports one leaves the new result in st.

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
SIZE_80_BITS	equ 0ah   ; bytes
EXPONENT_80_BITS	equ 7fffh   ; of a number of 80 bits that is infinite or a NaN
FRACTION_SHIFT	equ 0bh   ; the fraction of a double begins so many bits lower

; Gets the exponent that the result in st has as a double, in eax: EXPONENT_BITS if it is too large, 0 if it is too small or 0.
exponent_as_double macro
	sub esp, 8
	fst qword ptr [esp]
	mov eax, [esp + 4]
	add esp, 8
	and eax, EXPONENT_BITS
	endm

_TEXT	segment para public 'CODE'
; Reports an error of a function with two arguments to __87except, and leaves the result of that in st. The second entry,
; _math_report_error, is for a function with one argument. Restores the control word of the caller, if that is not CONTROL_USUAL: then it
; stays as __87except has left it.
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
; Returns 2 to the power of st. The instruction f2xm1 gives 2^f - 1, and only for an f between -1 and 1. So it gets f = st - n, where n is
; the nearest whole number; f can be below 0. Then the 1 is added, and fscale adds n to the exponent.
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

; Sets the control word for the calculation: all exceptions masked, rounding to the nearest number, the precision as it was. The control
; word of the caller is on the stack above the return address.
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

; Makes the NaN in st a quiet one. Its high half is in eax. Returns the error in eax: ERROR_NOT_A_NUMBER if it was quiet already,
; ERROR_DOMAIN if it was a signaling one.
; @asm 0x327fb0
	public __convertTOStoQNaN
__convertTOStoQNaN	proc near
	test eax, 80000h   ; quiet
	je signaling
	mov eax, ERROR_NOT_A_NUMBER
	ret
signaling:
	fadd _g_exit_one
	mov eax, ERROR_DOMAIN
	ret
__convertTOStoQNaN	endp

; Loads the double at edx into st. The flags say "equal" if it is infinite or a NaN: then eax is its high half; else eax is only its
; exponent, without the sign. Such a number is loaded by way of 80 bits, because that keeps a signaling NaN as it is.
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
	sub esp, SIZE_80_BITS
	or eax, EXPONENT_80_BITS * 10000h
	mov [esp + 6], eax
	mov eax, [edx + 4]
	mov ecx, [edx]
	shld eax, ecx, FRACTION_SHIFT
	shl ecx, FRACTION_SHIFT
	mov [esp + 4], eax
	mov [esp], ecx
	fld tbyte ptr [esp]
	add esp, SIZE_80_BITS
	test eax, 0   ; sets the flags to equal
	mov eax, [edx + 4]
	ret
__fload_withFB	endp

; Tests the stack double. Infinity or NaN sets the zero flag and puts the high 32 bits in eax. Otherwise eax holds the exponent bits.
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

; Leaves a function without a look for errors: restores the control word and returns to the caller of the function.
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

; Leaves a function that can have no other error than an inexact result. As in the original __math_exit reports an inexact result if
; the caller has masked that exception, and not if it is unmasked; __check_overflow_exit does it the right way round. With
; CONTROL_USUAL there is no test.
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

; Leaves a function after a test of the result: reports one that is too large for a double, and an inexact one if the caller has not masked
; that. The second entry, _math_exit_test_range, also reports one that is too small; pow leaves by it. In a report of a result that is
; too large its exponent is 1536 less, and of one that is too small 1536 more, as IEEE 754 says, so that it fits into a double. If it still
; does not, it becomes infinite or 0.
; @asm 0x328059
	public __check_overflow_exit
__check_overflow_exit	proc near
	exponent_as_double
	jmp test_high_half
	public _math_exit_test_range
_math_exit_test_range::
	exponent_as_double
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
	cmp edx, OPERATION_POW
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
	fxch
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
	fmul _g_exit_zero   ; too small even so: 0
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
	fmul _g_exit_infinity   ; too large even so: infinite
	jmp report
__check_overflow_exit	endp
_TEXT2	ends
	end
