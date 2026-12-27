; C library: functions of the floating point unit with one or two arguments jump through a table to the code for the class of
; their arguments (ordinary, 0, infinite, no number). These are the dispatchers, and the code for the special classes. Begin
; with __trandisp1. edx: description of the function; cl and ch: signs of the arguments (NEGATIVE or 0). With two arguments,
; the first is in st(1) with its sign in ch, the second in st with its sign in cl.

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_math.h"
	~

	extern _g_class_offsets:byte      ; offset into the jump table for each set of condition codes
	extern _g_dispatch_one:qword      ; 1.0

	extern _g_indefinite:tbyte      ; the result of an invalid operation

	include math_frame.inc

_TEXT	segment para public 'CODE'
; one argument, in st
; @asm 0x327d64
	public __trandisp1
__trandisp1	proc near
	cmp byte ptr [edx + DESCRIPTION_NUMBER], OPERATION_SQRT
	jne usual_control
	mov bx, saved_control   ; sqrt keeps the precision that is set
	or bh, 2   ; 53 bits at least, no exceptions
	and bh, 0feh
	mov bl, MASKS_LOW_BYTE
	jmp control_known
usual_control:
	mov bx, CONTROL_64_BITS
control_known:
	mov control, bx
	fldcw control
	mov ebx, offset _g_class_offsets
	fxam
	mov function, edx
	wait
	fnstsw status
	mov outcome, 0
	wait
	mov cl, conditions
	shl cl, 1
	sar cl, 1
	rol cl, 1
	mov al, cl
	and al, 0fh
	xlatb
	movsx eax, al
	and ecx, NEGATIVE * 101h
	mov ebx, edx
	add ebx, eax
	add ebx, DESCRIPTION_TABLE
	jmp dword ptr [ebx]
__trandisp1	endp

; two arguments, in st(1) and st
; @asm 0x327dcb
	public __trandisp2
__trandisp2	proc near
	cmp byte ptr [edx + DESCRIPTION_NUMBER], OPERATION_SQRT
	jne usual_control_2
	mov bx, saved_control
	or bh, 2
	and bh, 0feh
	mov bl, MASKS_LOW_BYTE
	jmp control_known_2
usual_control_2:
	mov bx, CONTROL_64_BITS
control_known_2:
	mov control, bx
	fldcw control
	mov ebx, offset _g_class_offsets
	fxam
	mov function, edx
	wait
	fnstsw status
	mov outcome, 0
	fxch
	mov cl, conditions
	fxam
	wait
	fnstsw status
	fxch
	mov ch, conditions
	shl ch, 1
	sar ch, 1
	rol ch, 1
	mov al, ch
	and al, 0fh
	xlatb
	mov ah, al
	shl cl, 1
	sar cl, 1
	rol cl, 1
	mov al, cl
	and al, 0fh
	xlatb
	shl ah, 1
	shl ah, 1
	or al, ah
	movsx eax, al
	and ecx, NEGATIVE * 101h
	mov ebx, edx
	add ebx, eax
	add ebx, DESCRIPTION_TABLE
	jmp dword ptr [ebx]
__trandisp2	endp

; the result is st, st(1) goes; the first entry notes an error, the second one does not
; @asm 0x327e57
	public _math_drop_under_invalid
_math_drop_under_invalid	proc near
	call _math_note_invalid
	public _math_drop_under
_math_drop_under::
	fxch
drop_top::
	fstp st(0)
	ret
_math_drop_under_invalid	endp

; the result is st(1), st goes; notes an error
; @asm 0x327e61
	public __rtnospopde
__rtnospopde	proc near
	call _math_note_invalid
	jmp drop_top
__rtnospopde	endp

; the result is 0; the second entry takes one argument
; @asm 0x327e68
	public _math_zero_of_two
_math_zero_of_two	proc near
	fstp st(0)
	public _math_zero
_math_zero::
	fstp st(0)
	fldz
	ret
_math_zero_of_two	endp

; the result is 1; the second entry takes one argument
; @asm 0x327e6f
	public _math_one_of_two
_math_one_of_two	proc near
	fstp st(0)
	public _math_one
_math_one::
	fstp st(0)
	fld1
	ret
_math_one_of_two	endp

; one argument is no number: a signalling one becomes quiet and counts as an error
; @asm 0x327e76
	public __tosnan1
__tosnan1	proc near
	fstp number
	fld number
	test number_byte_7, QUIET
	je signalling
	mov outcome, ERROR_NOT_A_NUMBER
	ret
signalling:
	mov outcome, ERROR_DOMAIN
	fadd _g_dispatch_one
	ret
__tosnan1	endp

; two arguments, the first is no number
; @asm 0x327ea1
	public _math_first_not_a_number
_math_first_not_a_number	proc near
	fxch
	fstp number
	fld number
	test number_byte_7, QUIET
	je first_signals
	mov outcome, ERROR_NOT_A_NUMBER
	jmp add_them
first_signals:
	mov outcome, ERROR_DOMAIN
add_them:
	faddp st(1), st
	ret
_math_first_not_a_number	endp

; two arguments, both are no numbers
; @asm 0x327ecb
	public __nan2
__nan2	proc near
	fstp number
	fld number
	test number_byte_7, QUIET
	je one_signals
	fxch
	fstp number
	fld number
	test number_byte_7, QUIET
	je one_signals
	mov outcome, ERROR_NOT_A_NUMBER
	jmp add_both
one_signals:
	mov outcome, ERROR_DOMAIN
add_both:
	faddp st(1), st
	ret
__nan2	endp

; an invalid operation, with one or two arguments; the third entry only notes the error
; @asm 0x327f0a
	public _math_invalid_of_two
_math_invalid_of_two	proc near
	fstp st(0)
	public _math_invalid
_math_invalid::
	fstp st(0)
	fld _g_indefinite
	cmp outcome, 0
	jg test_sign
	public _math_note_invalid
_math_note_invalid::
	mov outcome, ERROR_DOMAIN
test_sign:
	or cl, cl
	ret
_math_invalid_of_two	endp

; the sign of the argument goes to the result
; @asm 0x327f27
	public __rtchsifneg
__rtchsifneg	proc near
	or cl, cl
	je positive
	fchs
positive:
	ret
__rtchsifneg	endp
_TEXT	ends
	end
