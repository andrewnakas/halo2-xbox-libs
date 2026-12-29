; The dispatchers of the hand-written mathematical functions, and the code that several functions share for special arguments. A dispatcher
; finds out the class of each argument (an ordinary number, 0, a NaN, infinite) and jumps through a table of the function to the code for
; that class. Begin with __trandisp1. The frame and the description of a function are explained in include/math_frame.inc.
;
; In all of this one argument is in st with its sign in cl (NEGATIVE or 0). Of two arguments the first is in st(1) with its sign in ch,
; the second in st with its sign in cl. The code takes them off and leaves the result in st.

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
; Jumps to the code of a function for the class of its argument, which is in st. edx is the address of the description. Sets the control
; word for the calculation, and cl to the sign of the argument.
; @asm 0x327d64
	public __trandisp1
__trandisp1	proc near
	cmp byte ptr [edx + DESCRIPTION_NUMBER], OPERATION_SQRT
	jne usual_control
	mov bx, saved_control   ; sqrt keeps the rounding of the caller, with a precision of 53 bits
	or bh, 2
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
	mov cl, conditions   ; what fxam says: C0, C2 and C3 are the class, C1 the sign. This makes a number 0..15 of them
	shl cl, 1
	sar cl, 1
	rol cl, 1
	mov al, cl
	and al, 0fh
	xlatb   ; the offset of the class in the jump table
	movsx eax, al
	and ecx, NEGATIVE * 101h
	mov ebx, edx
	add ebx, eax
	add ebx, DESCRIPTION_TABLE
	jmp dword ptr [ebx]
__trandisp1	endp

; Jumps to the code of a function for the classes of its two arguments, in st(1) and st. edx is the address of the description: in its
; jump table the class of the first argument selects a group of four entries, and that of the second an entry of the group. Sets the
; control word for the calculation, ch to the sign of the first argument and cl to that of the second.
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
	shl ah, 1   ; four times the class of the first argument
	or al, ah
	movsx eax, al
	and ecx, NEGATIVE * 101h
	mov ebx, edx
	add ebx, eax
	add ebx, DESCRIPTION_TABLE
	jmp dword ptr [ebx]
__trandisp2	endp

; Returns st and takes st(1) off, and notes a domain error. The second entry, _math_drop_under, notes none.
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

; Returns st(1) and takes st off, and notes a domain error.
; @asm 0x327e61
	public __rtnospopde
__rtnospopde	proc near
	call _math_note_invalid
	jmp drop_top
__rtnospopde	endp

; Returns 0 for a function of two arguments. The second entry, _math_zero, is for one argument.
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

; Returns 1 for a function of two arguments. The second entry, _math_one, is for one argument.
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

; Returns the argument, which is a NaN. A quiet one is noted as ERROR_NOT_A_NUMBER; a signaling one becomes quiet and is a domain error.
; @asm 0x327e76
	public __tosnan1
__tosnan1	proc near
	fstp number
	fld number
	test number_byte_7, QUIET
	je signaling
	mov outcome, ERROR_NOT_A_NUMBER
	ret
signaling:
	mov outcome, ERROR_DOMAIN
	fadd _g_dispatch_one
	ret
__tosnan1	endp

; Returns a NaN because the first of two arguments is one; the jump tables enter behind the fxch if it is the second. A quiet one is noted
; as ERROR_NOT_A_NUMBER, a signaling one is a domain error. The sum of both arguments is a quiet NaN.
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

; Returns a NaN because both arguments are. If both are quiet that is noted as ERROR_NOT_A_NUMBER, else it is a domain error.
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

; Returns a NaN, the result of an invalid operation, for a function of two arguments, and notes a domain error unless another error is
; noted already. The second entry, _math_invalid, is for one argument. The third, _math_note_invalid, only notes the error, also in place
; of another.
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

; Changes the sign of the result in st if cl says that the argument is negative.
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
