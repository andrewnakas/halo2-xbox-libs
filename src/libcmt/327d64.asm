; C runtime: the functions of the floating point unit with one or two arguments jump through a table to the code for
; the class of their arguments. These are the dispatchers and the code for the special classes. All of it works in the
; frame of the caller. edx: description of the function; cl and ch: signs of the arguments (4: negative).

	.686
	.model flat

	extern _data_462738:tbyte      ; the result of an invalid operation
	extern _data_46274c:qword      ; 1.0
	extern _data_462754:byte      ; offset into the jump table for each set of condition codes

saved_control	textequ <word ptr [ebp - 0a4h]>   ; control word of the caller
control	textequ <word ptr [ebp - 0a2h]>   ; the one for the calculation
status	textequ <word ptr [ebp - 0a0h]>   ; status word
conditions	textequ <byte ptr [ebp - 9fh]>   ; its high half: C0 = 1, C1 = 2, C2 = 4, C3 = 40h
number	textequ <tbyte ptr [ebp - 9eh]>   ; scratch
number_byte_7	textequ <byte ptr [ebp - 97h]>   ; 40h: the number is a quiet NaN
function	textequ <dword ptr [ebp - 94h]>   ; description: name, number at 0eh, jump table at 10h
outcome	textequ <byte ptr [ebp - 90h]>   ; kind of error, 0: none

_TEXT	segment para public 'CODE'
; one argument, in st
; @asm 0x327d64
	public __trandisp1
__trandisp1	proc near
	cmp byte ptr [edx + 0eh], 5
	jne usual_control
	mov bx, saved_control   ; exponential functions keep the precision that is set
	or bh, 2   ; 53 bits at least, no exceptions
	and bh, 0feh
	mov bl, 3fh
	jmp control_known
usual_control:
	mov bx, 133fh   ; 64 bits, no exceptions
control_known:
	mov control, bx
	fldcw control
	mov ebx, offset _data_462754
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
	and ecx, 404h
	mov ebx, edx
	add ebx, eax
	add ebx, 10h
	jmp dword ptr [ebx]
__trandisp1	endp

; two arguments, in st(1) and st
; @asm 0x327dcb
	public __trandisp2
__trandisp2	proc near
	cmp byte ptr [edx + 0eh], 5
	jne usual_control_2
	mov bx, saved_control
	or bh, 2
	and bh, 0feh
	mov bl, 3fh
	jmp control_known_2
usual_control_2:
	mov bx, 133fh
control_known_2:
	mov control, bx
	fldcw control
	mov ebx, offset _data_462754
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
	and ecx, 404h
	mov ebx, edx
	add ebx, eax
	add ebx, 10h
	jmp dword ptr [ebx]
__trandisp2	endp

; the result is st(1), with an error; from the second entry on without one
; @asm 0x327e57
	public _function_327e57
_function_327e57	proc near
	call _function_327f1d
	public _function_327e5c
_function_327e5c::
	fxch
drop_top::
	fstp st(0)
	ret
_function_327e57	endp

; the result is st, with an error; the other one goes
; @asm 0x327e61
	public __rtnospopde
__rtnospopde	proc near
	call _function_327f1d
	jmp drop_top
__rtnospopde	endp

; the result is 0; the second entry takes one argument
; @asm 0x327e68
	public _function_327e68
_function_327e68	proc near
	fstp st(0)
	public _function_327e6a
_function_327e6a::
	fstp st(0)
	fldz
	ret
_function_327e68	endp

; the result is 1; the second entry takes one argument
; @asm 0x327e6f
	public _function_327e6f
_function_327e6f	proc near
	fstp st(0)
	public _function_327e71
_function_327e71::
	fstp st(0)
	fld1
	ret
_function_327e6f	endp

; one argument is no number: a signalling one becomes quiet and counts as an error
; @asm 0x327e76
	public __tosnan1
__tosnan1	proc near
	fstp number
	fld number
	test number_byte_7, 40h
	je signalling
	mov outcome, 7
	ret
signalling:
	mov outcome, 1
	fadd _data_46274c
	ret
__tosnan1	endp

; two arguments, the first is no number
; @asm 0x327ea1
	public _function_327ea1
_function_327ea1	proc near
	fxch
	fstp number
	fld number
	test number_byte_7, 40h
	je first_signals
	mov outcome, 7
	jmp add_them
first_signals:
	mov outcome, 1
add_them:
	faddp st(1), st
	ret
_function_327ea1	endp

; two arguments, both are no numbers
; @asm 0x327ecb
	public __nan2
__nan2	proc near
	fstp number
	fld number
	test number_byte_7, 40h
	je one_signals
	fxch
	fstp number
	fld number
	test number_byte_7, 40h
	je one_signals
	mov outcome, 7
	jmp add_both
one_signals:
	mov outcome, 1
add_both:
	faddp st(1), st
	ret
__nan2	endp

; an invalid operation, with one or two arguments; the third entry only notes the error
; @asm 0x327f0a
	public _function_327f0a
_function_327f0a	proc near
	fstp st(0)
	public _function_327f0c
_function_327f0c::
	fstp st(0)
	fld _data_462738
	cmp outcome, 0
	jg test_sign
	public _function_327f1d
_function_327f1d::
	mov outcome, 1
test_sign:
	or cl, cl
	ret
_function_327f0a	endp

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
