; The hand-written functions that go through a dispatcher: sinh, cosh, tanh, exp, and the frame of fmod, whose calculation is in
; math_x87.cpp. Begin with __ctrandisp1, which math_entries.asm jumps to: it opens the frame, calls the dispatcher (math_dispatch.asm),
; which jumps to the code for the class of the argument, and calls _math_finish, where errors are reported.
;
; Labels with no local calls or jumps may be targets of the external jump tables declared in math_entries.asm. The
; arguments are where math_dispatch.asm says: in st and st(1), with their signs in cl and ch. Nothing in this program leads to the code for
; log and for a pow of this kind: the program's pow has its own file, math_pow.asm.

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
	extern _g_dispatch_largest:qword      ; the largest double
	extern _g_dispatch_minus_infinity_80:tbyte      ; minus infinity
	extern _g_dispatch_scale_down:qword      ; -1536.0
	extern _g_dispatch_scale_up:qword      ; 1536.0
	extern _g_dispatch_smallest:qword      ; the smallest normal double
	extern _g_dispatch_zero:qword      ; 0.0
	extern _g_largest_exponent:tbyte      ; __ffexpm1 stops when the magnitude of the exponent reaches this limit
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

call_flags	textequ <byte ptr [ebp - 2c8h]>   ; how the function was called
FROM_REGISTERS	equ 1   ; the arguments came on the floating point stack
TWO_ARGUMENTS	equ 2   ; the entries set and clear it, but nothing tests it: the report of an error looks at DESCRIPTION_ARGUMENTS
result_copy	textequ <qword ptr [ebp - 2d0h]>   ; the result as a double
result_high_word	textequ <word ptr [ebp - 2cah]>   ; its highest 16 bits,
EXPONENT_WORD	equ 7ff0h   ; ... and the exponent in these; all set: infinite or a NaN
FRAME_SIZE	equ 2d0h   ; in bytes

; the structure for __87except
error_kind	textequ <dword ptr [ebp - 8eh]>
error_kind_address	textequ <[ebp - 8eh]>
error_name	textequ <dword ptr [ebp - 8ah]>
error_x	textequ <qword ptr [ebp - 86h]>
error_x_address	textequ <[ebp - 86h]>
error_y	textequ <qword ptr [ebp - 7eh]>
error_y_address	textequ <[ebp - 7eh]>
error_result	textequ <qword ptr [ebp - 76h]>

; For a power of zero: changes the sign of st if the exponent is an odd whole number (eax, see INTEGER_ODD) and the zero is negative (ch),
; else goes to `done`.
negative_if_odd macro done
	cmp eax, INTEGER_ODD
	jne done
	or ch, ch
	je done
	fchs
	endm

_TEXT	segment para public 'CODE'
; Returns the hyperbolic sine of st, (e^x - e^-x) / 2. tanh and cosh are after it, and what sinh and cosh do for infinite numbers.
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
; tanh = (e^x - e^-x) / (e^x + e^-x); 1 or -1 for large numbers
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
; cosh = (e^x + e^-x) / 2
cosh_finite:
	mov outcome, TEST_LARGE
	call _power_of_e
	or bl, bl
	je _cosh_too_large
	call _add_inverse
half:   ; 1 less in the exponent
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

; Returns infinity for a cosh that is too large, and notes that error.
; @asm 0x373365
	public _cosh_too_large
_cosh_too_large	proc near
	jmp overflow_one
_cosh_too_large	endp

; Returns 1 with the sign of the argument, for tanh of a large number, and notes that this is inexact. The entry tanh_infinite notes
; nothing.
; @asm 0x37336a
	public _tanh_is_one
_tanh_is_one	proc near
	mov outcome, ERROR_INEXACT
tanh_infinite:
	call _math_one
	jmp give_sign
_tanh_is_one	endp

; Returns e to the power of x, which is in st, or e^x - 1 if x is small: e^x is near to 1 then, and this keeps more digits. bh says which: 0
; for e^x - 1. bl is 0 if the exponent was too large; then st is infinity, or 0 if x is negative, see _exponent_too_large.
; @asm 0x373378
	public _power_of_e
_power_of_e	proc near
	fldl2e
	fmulp st(1), st
	xor ebx, ebx
	call __ffexpm1   ; does not come back here if the exponent is too large
	not bl
	test conditions, C0   ; the fraction was below 0: 1 / (1 + z), less 1, instead of z
	je no_borrow
	call _inverse
	fxch
	fstp st(0)
no_borrow:
	test dl, C3   ; the whole part is 0: leave out the 1
	jne drop_exponent
	not bh
	fld1
	faddp st(1), st
	fscale
drop_exponent:
	jmp _math_drop_under
_power_of_e	endp

; Returns e^x + e^-x for the e^x in st, which is without its 1 if bh is 0.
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

; Returns e^-x in st, and leaves the e^x that was there in st(1). Both are without their 1 if bh is 0.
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

; Runs the function of two arguments that edx describes, for a call with both in registers, st(1) and st. If the program has a matherr it
; keeps the arguments for that.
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

; Runs the function of one argument that edx describes, for a call with the argument in st. If the program has a matherr it keeps the
; argument for that.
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

; Runs the function of two arguments that edx describes, for a call with both on the stack.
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
	mov byte ptr [ebp - 8fh], 1   ; nothing reads it
	call __trandisp2
	call _math_finish
	pop ebx
	leave
	ret
__ctrandisp2	endp

; Ends a function whose result is in st: looks for errors, reports one to __87except, which may change the result, and restores the control
; word. The second entry, look_for_errors, is for calls with the arguments in registers.
;
; With _g_skip_math_errors it only restores the control word. Else `outcome` says what to do. An error (ERROR_..) that the function has
; noted is reported, with the result as it is. TEST_LARGE asks for a test whether the result is too large for a double, TEST_SIZE whether
; it is too large or too small. If there is no such error, an inexact result is reported, unless the caller has masked that. In a report
; of overflow or underflow the exponent changes by -1536 or +1536, as IEEE 754 says. A result still out of range becomes infinite or 0.
; @asm 0x37348f
	public _math_finish
_math_finish	proc near
	and call_flags, 0ffh - FROM_REGISTERS
look_for_errors::                     ; The outcome selects an error already known or a test still to make on the result.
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
	or al, al   ; never 0 here: that went to look_at_precision
	je leave_function
	movsx eax, al
	mov error_kind, eax
	jmp report
look_at_precision:                    ; Check the precision flag only if the caller left that exception unmasked.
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
look_at_size:                         ; The exponent distinguishes underflow and overflow from an ordinary result.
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
underflow:                            ; Scale a tiny result up before testing whether it can be reported as nonzero.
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
	fmul _g_dispatch_zero   ; too small even so: 0
	jmp report
overflow:                             ; Scale a large result down before deciding whether it still needs infinity.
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
	fmul _g_dispatch_infinity   ; too large even so: infinite
; fill in the structure for __87except. As in the original the arguments of the function are missing in the structure if they came in
; registers and the program has no matherr: the handler of an exception, which gets them too, then sees what the stack holds by chance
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

; Runs the function of one argument that edx describes, for a call with the argument on the stack.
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

; Loads a double from the stack into st. An infinite number or a NaN is loaded by way of 80 bits, because that keeps a signaling NaN a
; signaling one. As in the original __fload forgets to shift the low half of the fraction into its place, as __fload_withFB does: the
; lowest bits of a NaN change on the way.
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
	or bx, 7fffh   ; the exponent of a number of 80 bits that is infinite or a NaN
	mov [ebp - 2], bx
	mov eax, [ebp + 0ch]
	mov ebx, [ebp + 8]
	shld eax, ebx, 0bh   ; the fraction begins so many bits lower in a double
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

; Returns x to the power of y, both ordinary numbers. The second entry, exp_finite, returns e to the power of x, and is all that is used of
; this. Both make a power of 2: of y * log2(|x|) for pow, of x * log2(e) for exp. For x below 0, y must be a whole number, and an odd one
; makes the result negative.
;
; From exponent_ready on the two share the calculation. __ffexpm1 splits the power into n, the nearest whole number, and the rest f, and
; gives 2^|f| - 1. The 1 is added, an f below 0 inverts the number, and fscale adds n to its exponent.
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
exponent_ready:   ; ch: not 0 if the result is negative
	call __ffexpm1
	fld1
	faddp st(1), st
	test conditions, C0   ; the fraction was below 0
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
	cmp eax, INTEGER_EVEN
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

; Returns infinity for 0 to a power below 0, and notes a division by zero. Is not used here.
; @asm 0x3736b4
	public _pow_of_zero
_pow_of_zero	proc near
	fstp st(0)
	fstp st(0)
	fld _g_dispatch_infinity_80
	mov outcome, ERROR_DIVISION
	ret
_pow_of_zero	endp

; Returns the natural logarithm of st. A number that is not above 0 is a domain error. Is not used here.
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

; Returns minus infinity for the logarithm of 0, and notes a division by zero. Is not used here.
; @asm 0x3736e0
	public _log_of_zero
_log_of_zero	proc near
	mov outcome, ERROR_DIVISION
	fstp st(0)
	fld _g_dispatch_minus_infinity_80
	ret
_log_of_zero	endp

; Returns infinity for the logarithm of infinity; minus infinity is a domain error. After it are two more logarithms, to base 10 and to
; base e, and what a pow does for 1 to a power and for 0 to a power. Nothing of it is used here, except for zero_result.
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
	jmp _math_one_of_two   ; the entry for 1 to a power
	call _math_integer_kind   ; the entry for 0 to a power
	fstp st(0)
	fstp st(0)
	or cl, cl
	jne zero_to_negative
	fldz
	negative_if_odd zero_done
zero_done:
	ret
zero_to_negative:
	mov outcome, ERROR_DIVISION
	fld _g_dispatch_infinity_80
	negative_if_odd zero_done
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

; Returns 2 to the power of a number that is too far from 0 for the unit: infinity for one above 0, negative if ch is not 0, and 0 for one
; below 0; 0 is noted as an error. __ffexpm1 jumps here; the pop takes its return address off, so this returns to the caller of the function
; that has called __ffexpm1.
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

; Returns infinity for a function of two arguments whose result is too large, and notes that error. The second entry, overflow_one, is for
; one argument.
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

; Returns e to the power of an infinite number: infinity, or 0 if it is negative.
; @asm 0x37378d
	public _exp_of_infinity
_exp_of_infinity	proc near
	or cl, cl
	jne zero_result
	fstp st(0)
	fld _g_dispatch_infinity_80
	ret
_exp_of_infinity	endp

; Splits st into n, the nearest whole number, and the rest f. Returns 2^|f| - 1 in st and n in st(1). dl says how n compares with 0, and
; `conditions` how f does: C0 for below, C3 for equal. If the power is too large it goes to _exponent_too_large.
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

; Is st a whole number? Returns INTEGER_NONE, INTEGER_ODD or INTEGER_EVEN in eax, and leaves st as it is. Only the code for pow in this
; file calls it, which the program does not use.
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
	mov eax, INTEGER_ODD
type_known:
	ret
no_whole_number:
	mov eax, INTEGER_NONE
	jmp type_known
even_number:
	mov eax, INTEGER_EVEN
	jmp type_known
_math_integer_kind	endp

; Returns st(1) to the power of st, one of them infinite, by way of __powhlp, which must not change the state of the unit. Notes a domain
; error if there is no such power. Is not used here.
; @asm 0x373811
	public _pow_of_infinity
_pow_of_infinity	proc near
	push esi
	sub esp, RESULT_AND_STATE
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
	add esp, RESULT_AND_STATE
	pop esi
	test eax, eax
	je pow_done
	jmp _math_note_invalid
pow_done:
	ret
_pow_of_infinity	endp
_TEXT	ends
	end
