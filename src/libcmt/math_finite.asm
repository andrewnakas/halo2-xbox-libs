; C library: sinh, cosh, tanh, exp, log and pow for the floating point unit. Each entry is for one class of arguments and
; stands in the jump table of its function, for the dispatcher in math_dispatch.asm. Behind them stand the frames in which all
; of this runs: begin with __ctrandisp1, which math_entries.asm jumps to, and _math_finish, where errors are reported. cl, ch:
; signs of the arguments, as in math_dispatch.asm. A label that nothing here jumps to is an entry of a jump table; those tables
; lie among the data. No table of this program leads to the code for log, which came along with the rest; pow has its own file,
; math_pow.asm.

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_math.h"
	~

	extern __87except:near
	extern __powhlp:near
	extern __rtchsifneg:near
	extern __trandisp1:near
	extern __trandisp2:near
	extern _g_dispatch_half:qword      ; 0.5
	extern _g_dispatch_infinity:qword      ; infinity
	extern _g_dispatch_infinity_80:tbyte      ; infinity
	extern _g_dispatch_largest:qword      ; the largest number
	extern _g_dispatch_minus_infinity_80:tbyte      ; minus infinity
	extern _g_dispatch_scale_down:qword      ; -1536.0
	extern _g_dispatch_scale_up:qword      ; 1536.0
	extern _g_dispatch_smallest:qword      ; the smallest normal number
	extern _g_dispatch_zero:qword      ; 0.0
	extern _g_largest_exponent:tbyte      ; larger exponents are not tried: 32767.5
	extern _g_no_matherr:dword      ; do not call matherr
	extern _g_skip_math_errors:dword      ; leave without a look at the exceptions
	extern _g_tanh_limit:tbyte      ; beyond it tanh is 1 or -1
	extern _math_drop_under:near
	extern _math_invalid:near
	extern _math_invalid_of_two:near
	extern _math_note_invalid:near
	extern _math_one:near
	extern _math_one_of_two:near
	extern _math_zero:near

	include math_frame.inc

call_flags	textequ <byte ptr [ebp - 2c8h]>
FROM_REGISTERS	equ 1   ; the arguments came on the floating point stack
TWO_ARGUMENTS	equ 2
result_copy	textequ <qword ptr [ebp - 2d0h]>   ; as a double
result_high_word	textequ <word ptr [ebp - 2cah]>
EXPONENT_WORD	equ 7ff0h   ; in it; all set: infinite or no number
FRAME_SIZE	equ 2d0h

; the structure for __87except
error_kind	textequ <dword ptr [ebp - 8eh]>
error_kind_address	textequ <[ebp - 8eh]>
error_name	textequ <dword ptr [ebp - 8ah]>
error_x	textequ <qword ptr [ebp - 86h]>
error_x_address	textequ <[ebp - 86h]>
error_y	textequ <qword ptr [ebp - 7eh]>
error_y_address	textequ <[ebp - 7eh]>
error_result	textequ <qword ptr [ebp - 76h]>

_TEXT	segment para public 'CODE'
; sinh = (e^x - e^-x) / 2
; @asm 0x3732d0
	public __fFSINH
__fFSINH	proc near
	mov outcome, TEST_LARGE
	call _power_of_e
	or bl, bl
	je too_large
	call _inverse
	fsubp st(1), st
	jmp half
; tanh
tanh_finite:
	fld st(0)
	fabs
	fld _g_tanh_limit
	fcompp
	wait
	fnstsw status
	wait
	test conditions, C0 + C3
	jne _tanh_is_one
	call _power_of_e
	or bl, bl
	je _tanh_is_one
	fld st(0)
	call _add_inverse
	fxch
	call _inverse
	fsubp st(1), st
	fdivrp st(1), st
	ret
; cosh
cosh_finite:
	mov outcome, TEST_LARGE
	call _power_of_e
	or bl, bl
	je _cosh_too_large
	call _add_inverse
half:
	fld1
	fchs
	fxch
	fscale
	jmp _math_drop_under
sinh_infinite:
	fstp st(0)
	fld _g_dispatch_infinity_80
	jmp __rtchsifneg
cosh_infinite:
	fstp st(0)
	fld _g_dispatch_infinity_80
	ret
as_it_is:
	ret
too_large:
	call overflow_one
give_sign::
	jmp __rtchsifneg
__fFSINH	endp

; cosh too large
; @asm 0x373365
	public _cosh_too_large
_cosh_too_large	proc near
	jmp overflow_one
_cosh_too_large	endp

; tanh of a large number
; @asm 0x37336a
	public _tanh_is_one
_tanh_is_one	proc near
	mov outcome, ERROR_INEXACT
tanh_infinite:
	call _math_one
	jmp give_sign
_tanh_is_one	endp

; e to the power of st, without 1 where that is more exact (bh = 0)
; @asm 0x373378
	public _power_of_e
_power_of_e	proc near
	fldl2e
	fmulp st(1), st
	xor ebx, ebx
	call __ffexpm1
	not bl
	test conditions, C0
	je no_borrow
	call _inverse
	fxch
	fstp st(0)
no_borrow:
	test dl, C3
	jne drop_exponent
	not bh
	fld1
	faddp st(1), st
	fscale
drop_exponent:
	jmp _math_drop_under
_power_of_e	endp

; e^x + e^-x
; @asm 0x3733a9
	public _add_inverse
_add_inverse	proc near
	call _inverse
	faddp st(1), st
	or bh, bh
	jne plus_done
	fld1
	fadd st(1), st
	faddp st(1), st
plus_done:
	ret
_add_inverse	endp

; e^-x from e^x, both without 1 if bh = 0
; @asm 0x3733bb
	public _inverse
_inverse	proc near
	fld st(0)
	fld1
	or bh, bh
	jne divide
	fadd st, st(1)
	fchs
	fxch
divide:
	fdivrp st(1), st
	ret
_inverse	endp

; a function of two arguments, called with both in registers
; @asm 0x3733cc
	public __cintrindisp2
__cintrindisp2	proc near
	push ebp
	mov ebp, esp
	add esp, -FRAME_SIZE
	push ebx
	wait
	fnstcw saved_control
	wait
	cmp _g_no_matherr, 0
	je keep_arguments_2
arguments_kept_2:
	call __trandisp2
	or call_flags, FROM_REGISTERS + TWO_ARGUMENTS
	call look_for_errors
	pop ebx
	leave
	ret
keep_arguments_2:
	fxch
	fst error_x
	fxch
	fst error_y
	jmp arguments_kept_2
__cintrindisp2	endp

; a function of one argument, called with it in a register
; @asm 0x37340a
	public __cintrindisp1
__cintrindisp1	proc near
	push ebp
	mov ebp, esp
	add esp, -FRAME_SIZE
	push ebx
	wait
	fnstcw saved_control
	cmp _g_no_matherr, 0
	je keep_argument
argument_kept:
	call __trandisp1
	or call_flags, FROM_REGISTERS
	and call_flags, 0ffh - TWO_ARGUMENTS
	call look_for_errors
	pop ebx
	leave
	ret
keep_argument:
	fst error_x
	jmp argument_kept
__cintrindisp1	endp

; a function of two arguments, called with both on the stack
; @asm 0x373447
	public __ctrandisp2
__ctrandisp2	proc near
	push ebp
	mov ebp, esp
	add esp, -FRAME_SIZE
	push ebx
	push dword ptr [ebp + 0ch]
	push dword ptr [ebp + 8]
	call __fload
	add esp, 8
	push dword ptr [ebp + 14h]
	push dword ptr [ebp + 10h]
	call __fload
	add esp, 8
	wait
	fnstcw saved_control
	or call_flags, TWO_ARGUMENTS
	mov byte ptr [ebp - 8fh], 1   ; nobody reads it
	call __trandisp2
	call _math_finish
	pop ebx
	leave
	ret
__ctrandisp2	endp

; the end of a function: its result is in st; the second entry is for calls with registers
; @asm 0x37348f
	public _math_finish
_math_finish	proc near
	and call_flags, 0ffh - FROM_REGISTERS
look_for_errors::
	cmp _g_skip_math_errors, 0
	jne leave_function
	fst result_copy
	mov al, outcome
	or al, al
	je look_at_precision
	cmp al, TEST_LARGE
	je look_at_large
	cmp al, TEST_SIZE
	je look_at_size
	or al, al
	je leave_function
	movsx eax, al
	mov error_kind, eax
	jmp report
look_at_precision:
	mov ax, saved_control
	and ax, PRECISION_LOST
	jne leave_function
	wait
	fnstsw ax
	and ax, PRECISION_LOST
	je leave_function
	mov error_kind, ERROR_INEXACT
	jmp report
leave_function:
	fldcw saved_control
	wait
	ret
look_at_size:
	mov ax, result_high_word
	and ax, EXPONENT_WORD
	or ax, ax
	je underflow
	cmp ax, EXPONENT_WORD
	je overflow
	jmp look_at_precision
look_at_large:
	mov ax, result_high_word
	and ax, EXPONENT_WORD
	cmp ax, EXPONENT_WORD
	je overflow
	jmp look_at_precision
underflow:
	mov error_kind, ERROR_UNDERFLOW
	fld _g_dispatch_scale_up
	fxch
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _g_dispatch_smallest
	wait
	fnstsw ax
	sahf
	jae report
	fmul _g_dispatch_zero
	jmp report
overflow:
	mov error_kind, ERROR_OVERFLOW
	fld _g_dispatch_scale_down
	fxch
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _g_dispatch_largest
	wait
	fnstsw ax
	sahf
	jbe report
	fmul _g_dispatch_infinity
report:
	push esi
	push edi
	mov ebx, function
	inc ebx   ; the name follows its length
	mov error_name, ebx
	test call_flags, FROM_REGISTERS
	jne arguments_ready
	cld
	lea esi, [ebp + 8]
	lea edi, error_x_address
	movsd dword ptr [edi], dword ptr [esi]
	movsd dword ptr [edi], dword ptr [esi]
	cmp byte ptr [ebx + DESCRIPTION_ARGUMENTS - 1], 1
	je arguments_ready
	lea esi, [ebp + 10h]
	lea edi, error_y_address
	movsd dword ptr [edi], dword ptr [esi]
	movsd dword ptr [edi], dword ptr [esi]
arguments_ready:
	fstp error_result
	lea eax, error_kind_address
	lea ebx, saved_control_address
	push ebx
	push eax
	mov ebx, function
	mov al, [ebx + DESCRIPTION_NUMBER]
	movsx eax, al
	push eax
	call __87except
	add esp, 0ch
	pop edi
	pop esi
	fld error_result
	jmp leave_function
_math_finish	endp

; a function of one argument, called with it on the stack
; @asm 0x3735dd
	public __ctrandisp1
__ctrandisp1	proc near
	push ebp
	mov ebp, esp
	add esp, -FRAME_SIZE
	push ebx
	push dword ptr [ebp + 0ch]
	push dword ptr [ebp + 8]
	call __fload
	add esp, 8
	wait
	fnstcw saved_control
	and call_flags, 0ffh - TWO_ARGUMENTS
	call __trandisp1
	call _math_finish
	pop ebx
	leave
	ret
__ctrandisp1	endp

; loads a double; one that is no number keeps all of its bits
; @asm 0x373610
	public __fload
__fload	proc near
	push ebp
	mov ebp, esp
	add esp, -0ch
	push ebx
	mov ax, [ebp + 0eh]
	mov bx, ax
	and ax, EXPONENT_WORD
	cmp ax, EXPONENT_WORD
	jne finite
	or bx, 7fffh
	mov [ebp - 2], bx
	mov eax, [ebp + 0ch]
	mov ebx, [ebp + 8]
	shld eax, ebx, 0bh
	mov [ebp - 6], eax
	mov [ebp - 0ah], ebx
	fld tbyte ptr [ebp - 0ah]
	jmp loaded
finite:
	fld qword ptr [ebp + 8]
loaded:
	pop ebx
	leave
	ret
__fload	endp

; pow: 2 to the power of y * log2(x)
; @asm 0x37364c
	public _pow_finite
_pow_finite	proc near
	mov outcome, TEST_SIZE
	or ch, ch
	jne negative_base
	fxch
power:
	fyl2x
	jmp exponent_ready
exp_finite:
	mov outcome, TEST_SIZE
	xor ch, ch
	fldl2e
	fmulp st(1), st
exponent_ready:
	call __ffexpm1
	fld1
	faddp st(1), st
	test conditions, C0
	je not_inverted
	fld1
	fdivrp st(1), st
not_inverted:
	test dl, C3
	jne scaled
	fscale
scaled:
	or ch, ch
	je drop_exponent_2
	fchs
drop_exponent_2:
	jmp _math_drop_under
negative_base:
	call _math_integer_kind
	or eax, eax
	je invalid
	xor ch, ch
	cmp eax, 2
	je power_of_size
	not ch
power_of_size:
	fxch
	fabs
	jmp power
pow_to_zero:
	jmp _math_one_of_two
invalid::
	jmp _math_invalid_of_two
_pow_finite	endp

; a division by zero, with two arguments
; @asm 0x3736b4
	public _pow_of_zero
_pow_of_zero	proc near
	fstp st(0)
	fstp st(0)
	fld _g_dispatch_infinity_80
	mov outcome, ERROR_DIVISION
	ret
_pow_of_zero	endp

; log
; @asm 0x3736c6
	public __fFLN
__fFLN	proc near
	fldln2
	fxch
	ftst
	wait
	fnstsw status
	wait
	test conditions, C0 + C3
	jne invalid
	fyl2x
	ret
__fFLN	endp

; log of zero
; @asm 0x3736e0
	public _log_of_zero
_log_of_zero	proc near
	mov outcome, ERROR_DIVISION
	fstp st(0)
	fld _g_dispatch_minus_infinity_80
	ret
_log_of_zero	endp

; log of infinity
; @asm 0x3736f0
	public _log_of_infinity
_log_of_infinity	proc near
	or cl, cl
	jne invalid_one
	ret
log10_positive:
	fldlg2
	jmp log_common
log_positive:
	fldln2
log_common:
	fxch
	or cl, cl
	jne invalid
	fyl2x
	ret
	jmp _math_one_of_two
	call _math_integer_kind
	fstp st(0)
	fstp st(0)
	or cl, cl
	jne zero_to_negative
	fldz
	cmp eax, 1
	jne zero_done
	or ch, ch
	je zero_done
	fchs
zero_done:
	ret
zero_to_negative:
	mov outcome, ERROR_DIVISION
	fld _g_dispatch_infinity_80
	cmp eax, 1
	jne zero_done
	or ch, ch
	je zero_done
	fchs
	jmp zero_done
zero_of_two:
	fstp st(0)
zero_result::
	jmp _math_zero
log_negative_infinite:
	fstp st(0)
invalid_one:
	jmp _math_invalid
_log_of_infinity	endp

; 2 to the power of a number that is very large; leaves the function that called for it
; @asm 0x37374c
	public _exponent_too_large
_exponent_too_large	proc near
	pop eax
	ftst
	wait
	fnstsw status
	wait
	test conditions, C0
	jne small
	fstp st(0)
	fld _g_dispatch_infinity_80
	or ch, ch
	je large_done
	fchs
large_done:
	ret
small:
	mov outcome, ERROR_UNDERFLOW
	jmp _math_zero
_exponent_too_large	endp

; too large, with two arguments or one
; @asm 0x37377b
	public _math_overflow_of_two
_math_overflow_of_two	proc near
	fstp st(0)
overflow_one::
	fstp st(0)
	fld _g_dispatch_infinity_80
	mov outcome, ERROR_OVERFLOW
	ret
_math_overflow_of_two	endp

; exp of infinity
; @asm 0x37378d
	public _exp_of_infinity
_exp_of_infinity	proc near
	or cl, cl
	jne zero_result
	fstp st(0)
	fld _g_dispatch_infinity_80
	ret
_exp_of_infinity	endp

; 2^f - 1 for the fraction of st, without its sign; the whole part is in st(1), dl: sign of the whole part
; @asm 0x37379a
	public __ffexpm1
__ffexpm1	proc near
	fld st(0)
	fabs
	fld _g_largest_exponent
	fcompp
	wait
	fnstsw status
	wait
	test conditions, C0 + C3
	jne _exponent_too_large
	fld st(0)
	frndint
	ftst
	wait
	fnstsw status
	wait
	mov dl, conditions
	fxch
	fsub st, st(1)
	ftst
	wait
	fnstsw status
	fabs
	f2xm1
	ret
__ffexpm1	endp

; is st a whole number? 0: no, 1: odd, 2: even
; @asm 0x3737dd
	public _math_integer_kind
_math_integer_kind	proc near
	fld st(0)
	frndint
	fcomp st(1)
	wait
	fnstsw ax
	sahf
	jne no_whole_number
	fld st(0)
	fmul _g_dispatch_half
	fld st(0)
	frndint
	fcompp
	wait
	fnstsw ax
	sahf
	je even_number
	mov eax, 1
type_known:
	ret
no_whole_number:
	mov eax, 0
	jmp type_known
even_number:
	mov eax, 2
	jmp type_known
_math_integer_kind	endp

; pow with an infinite argument
; @asm 0x373811
	public _pow_of_infinity
_pow_of_infinity	proc near
	push esi
	sub esp, 74h
	mov esi, esp
	push esi
	sub esp, 8
	fstp qword ptr [esp]
	sub esp, 8
	fstp qword ptr [esp]
	wait
	fnsave dword ptr [esi + 8]
	call __powhlp
	add esp, 14h
	frstor dword ptr [esi + 8]
	fld qword ptr [esi]
	add esp, 74h
	pop esi
	test eax, eax
	je pow_done
	jmp _math_note_invalid
pow_done:
	ret
_pow_of_infinity	endp
_TEXT	ends
	end
