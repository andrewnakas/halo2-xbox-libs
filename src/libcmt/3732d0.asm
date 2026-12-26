; C runtime: sinh, cosh, tanh, exp, log and pow on the floating point unit, for the dispatcher in 327d64.asm: each entry is for one
; class of arguments and stands in the jump table of its function. cl, ch: signs of the arguments. Behind them, the frames of the calls.

	.686
	.model flat

	extern __87except:near
	extern __powhlp:near
	extern __rtchsifneg:near
	extern __trandisp1:near
	extern __trandisp2:near
	extern _data_43e574:qword      ; the largest number
	extern _data_43e57c:qword      ; the smallest normal number
	extern _data_43e584:qword      ; -1536.0
	extern _data_43e58c:qword      ; 1536.0
	extern _data_43e594:qword      ; infinity
	extern _data_43e59c:qword      ; 0.0
	extern _data_462770:dword      ; do not call matherr
	extern _data_466e20:tbyte      ; from here on tanh is 1 or -1
	extern _data_466e8c:tbyte      ; infinity
	extern _data_466e96:tbyte      ; minus infinity
	extern _data_466eaa:tbyte      ; the largest exponent, 16383 and more
	extern _data_466ebe:qword      ; 0.5
	extern _data_480cd4:dword      ; leave without a look at the exceptions
	extern _function_327e5c:near
	extern _function_327e6a:near
	extern _function_327e6f:near
	extern _function_327e71:near
	extern _function_327f0a:near
	extern _function_327f0c:near
	extern _function_327f1d:near

saved_control	textequ <word ptr [ebp - 0a4h]>   ; control word of the caller
status	textequ <word ptr [ebp - 0a0h]>   ; status word
conditions	textequ <byte ptr [ebp - 9fh]>   ; its high half: C0 = 1, C1 = 2, C2 = 4, C3 = 40h
number	textequ <tbyte ptr [ebp - 9eh]>   ; scratch
function	textequ <dword ptr [ebp - 94h]>   ; description: name, number at 0eh, jump table at 10h
outcome	textequ <byte ptr [ebp - 90h]>   ; kind of error, 0: none, 0feh: test the size of the result, 0ffh: only for too large ones
call_flags	textequ <byte ptr [ebp - 2c8h]>   ; 1: the arguments came in registers, 2: there are two
result_copy	textequ <qword ptr [ebp - 2d0h]>   ; as a double
result_high_word	textequ <word ptr [ebp - 2cah]>
error_kind	textequ <dword ptr [ebp - 8eh]>   ; the structure for _87except begins here
error_kind_address	textequ <[ebp - 8eh]>
error_name	textequ <dword ptr [ebp - 8ah]>
error_x	textequ <qword ptr [ebp - 86h]>
error_x_address	textequ <[ebp - 86h]>
error_y	textequ <qword ptr [ebp - 7eh]>
error_y_address	textequ <[ebp - 7eh]>
error_result	textequ <qword ptr [ebp - 76h]>
saved_control_address	textequ <[ebp - 0a4h]>

_TEXT	segment para public 'CODE'
; sinh: with t = e^x - 1, or without the 1, from the next function but two
; @asm 0x3732d0
	public __fFSINH
__fFSINH	proc near
	mov outcome, 0ffh
	call _function_373378
	or bl, bl
	je too_large
	call _function_3733bb
	fsubp st(1), st
	jmp half
; tanh
tanh_finite:
	fld st(0)
	fabs
	fld _data_466e20
	fcompp
	wait
	fnstsw status
	wait
	test conditions, 41h
	jne _function_37336a
	call _function_373378
	or bl, bl
	je _function_37336a
	fld st(0)
	call _function_3733a9
	fxch
	call _function_3733bb
	fsubp st(1), st
	fdivrp st(1), st
	ret
; cosh
cosh_finite:
	mov outcome, 0ffh
	call _function_373378
	or bl, bl
	je _function_373365
	call _function_3733a9
half:
	fld1
	fchs
	fxch
	fscale
	jmp _function_327e5c
sinh_infinite:
	fstp st(0)
	fld _data_466e8c
	jmp __rtchsifneg
cosh_infinite:
	fstp st(0)
	fld _data_466e8c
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
	public _function_373365
_function_373365	proc near
	jmp overflow_one
_function_373365	endp

; tanh of a large number
; @asm 0x37336a
	public _function_37336a
_function_37336a	proc near
	mov outcome, 8
tanh_infinite:
	call _function_327e71
	jmp give_sign
_function_37336a	endp

; e to the power of st, without 1 where that is more exact (bh = 0)
; @asm 0x373378
	public _function_373378
_function_373378	proc near
	fldl2e
	fmulp st(1), st
	xor ebx, ebx
	call __ffexpm1
	not bl
	test conditions, 1
	je no_borrow
	call _function_3733bb
	fxch
	fstp st(0)
no_borrow:
	test dl, 40h
	jne drop_exponent
	not bh
	fld1
	faddp st(1), st
	fscale
drop_exponent:
	jmp _function_327e5c
_function_373378	endp

; e^x + e^-x
; @asm 0x3733a9
	public _function_3733a9
_function_3733a9	proc near
	call _function_3733bb
	faddp st(1), st
	or bh, bh
	jne plus_done
	fld1
	fadd st(1), st
	faddp st(1), st
plus_done:
	ret
_function_3733a9	endp

; e^-x from e^x, both without 1 if bh = 0
; @asm 0x3733bb
	public _function_3733bb
_function_3733bb	proc near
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
_function_3733bb	endp

; a function of two arguments, called with both in registers
; @asm 0x3733cc
	public __cintrindisp2
__cintrindisp2	proc near
	push ebp
	mov ebp, esp
	add esp, 0fffffd30h
	push ebx
	wait
	fnstcw saved_control
	wait
	cmp _data_462770, 0
	je keep_arguments_2
arguments_kept_2:
	call __trandisp2
	or call_flags, 3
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
	add esp, 0fffffd30h
	push ebx
	wait
	fnstcw saved_control
	cmp _data_462770, 0
	je keep_argument
argument_kept:
	call __trandisp1
	or call_flags, 1
	and call_flags, 0fdh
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
	add esp, 0fffffd30h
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
	or call_flags, 2
	mov byte ptr [ebp - 8fh], 1
	call __trandisp2
	call _function_37348f
	pop ebx
	leave
	ret
__ctrandisp2	endp

; the end of a function: its result is in st; the second entry is for calls with registers
; @asm 0x37348f
	public _function_37348f
_function_37348f	proc near
	and call_flags, 0feh
look_for_errors::
	cmp _data_480cd4, 0
	jne leave_function
	fst result_copy
	mov al, outcome
	or al, al
	je test_precision
	cmp al, 0ffh
	je test_large
	cmp al, 0feh
	je test_size
	or al, al
	je leave_function
	movsx eax, al
	mov error_kind, eax
	jmp report
test_precision:
	mov ax, saved_control
	and ax, 20h
	jne leave_function
	wait
	fnstsw ax
	and ax, 20h
	je leave_function
	mov error_kind, 8
	jmp report
leave_function:
	fldcw saved_control
	wait
	ret
test_size:
	mov ax, result_high_word
	and ax, 7ff0h
	or ax, ax
	je underflow
	cmp ax, 7ff0h
	je overflow
	jmp test_precision
test_large:
	mov ax, result_high_word
	and ax, 7ff0h
	cmp ax, 7ff0h
	je overflow
	jmp test_precision
underflow:
	mov error_kind, 4
	fld _data_43e58c
	fxch
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _data_43e57c
	wait
	fnstsw ax
	sahf
	jae report
	fmul _data_43e59c
	jmp report
overflow:
	mov error_kind, 3
	fld _data_43e584
	fxch
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _data_43e574
	wait
	fnstsw ax
	sahf
	jbe report
	fmul _data_43e594
report:
	push esi
	push edi
	mov ebx, function
	inc ebx
	mov error_name, ebx
	test call_flags, 1
	jne arguments_ready
	cld
	lea esi, [ebp + 8]
	lea edi, error_x_address
	movsd dword ptr [edi], dword ptr [esi]
	movsd dword ptr [edi], dword ptr [esi]
	cmp byte ptr [ebx + 0ch], 1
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
	mov al, [ebx + 0eh]
	movsx eax, al
	push eax
	call __87except
	add esp, 0ch
	pop edi
	pop esi
	fld error_result
	jmp leave_function
_function_37348f	endp

; a function of one argument, called with it on the stack
; @asm 0x3735dd
	public __ctrandisp1
__ctrandisp1	proc near
	push ebp
	mov ebp, esp
	add esp, 0fffffd30h
	push ebx
	push dword ptr [ebp + 0ch]
	push dword ptr [ebp + 8]
	call __fload
	add esp, 8
	wait
	fnstcw saved_control
	and call_flags, 0fdh
	call __trandisp1
	call _function_37348f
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
	and ax, 7ff0h
	cmp ax, 7ff0h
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
	public _function_37364c
_function_37364c	proc near
	mov outcome, 0feh
	or ch, ch
	jne negative_base
	fxch
power:
	fyl2x
	jmp exponent_ready
exp_finite:
	mov outcome, 0feh
	xor ch, ch
	fldl2e
	fmulp st(1), st
exponent_ready:
	call __ffexpm1
	fld1
	faddp st(1), st
	test conditions, 1
	je not_inverted
	fld1
	fdivrp st(1), st
not_inverted:
	test dl, 40h
	jne scaled
	fscale
scaled:
	or ch, ch
	je drop_exponent_2
	fchs
drop_exponent_2:
	jmp _function_327e5c
negative_base:
	call _function_3737dd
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
	jmp _function_327e6f
invalid::
	jmp _function_327f0a
_function_37364c	endp

; a division by zero, with two arguments
; @asm 0x3736b4
	public _function_3736b4
_function_3736b4	proc near
	fstp st(0)
	fstp st(0)
	fld _data_466e8c
	mov outcome, 2
	ret
_function_3736b4	endp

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
	test conditions, 41h
	jne invalid
	fyl2x
	ret
__fFLN	endp

; log of zero
; @asm 0x3736e0
	public _function_3736e0
_function_3736e0	proc near
	mov outcome, 2
	fstp st(0)
	fld _data_466e96
	ret
_function_3736e0	endp

; log of infinity
; @asm 0x3736f0
	public _function_3736f0
_function_3736f0	proc near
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
	jmp _function_327e6f
	call _function_3737dd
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
	mov outcome, 2
	fld _data_466e8c
	cmp eax, 1
	jne zero_done
	or ch, ch
	je zero_done
	fchs
	jmp zero_done
zero_of_two:
	fstp st(0)
zero_result::
	jmp _function_327e6a
log_negative_infinite:
	fstp st(0)
invalid_one:
	jmp _function_327f0c
_function_3736f0	endp

; 2 to the power of a number that is very large; leaves the function that called for it
; @asm 0x37374c
	public _function_37374c
_function_37374c	proc near
	pop eax
	ftst
	wait
	fnstsw status
	wait
	test conditions, 1
	jne small
	fstp st(0)
	fld _data_466e8c
	or ch, ch
	je large_done
	fchs
large_done:
	ret
small:
	mov outcome, 4
	jmp _function_327e6a
_function_37374c	endp

; too large, with two arguments or one
; @asm 0x37377b
	public _function_37377b
_function_37377b	proc near
	fstp st(0)
overflow_one::
	fstp st(0)
	fld _data_466e8c
	mov outcome, 3
	ret
_function_37377b	endp

; exp of infinity
; @asm 0x37378d
	public _function_37378d
_function_37378d	proc near
	or cl, cl
	jne zero_result
	fstp st(0)
	fld _data_466e8c
	ret
_function_37378d	endp

; 2^f - 1 for the fraction of st, without its sign; the whole part is in st(1), dl: sign of the whole part
; @asm 0x37379a
	public __ffexpm1
__ffexpm1	proc near
	fld st(0)
	fabs
	fld _data_466eaa
	fcompp
	wait
	fnstsw status
	wait
	test conditions, 41h
	jne _function_37374c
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
	public _function_3737dd
_function_3737dd	proc near
	fld st(0)
	frndint
	fcomp st(1)
	wait
	fnstsw ax
	sahf
	jne no_whole_number
	fld st(0)
	fmul _data_466ebe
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
_function_3737dd	endp

; pow with an infinite argument
; @asm 0x373811
	public _function_373811
_function_373811	proc near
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
	jmp _function_327f1d
pow_done:
	ret
_function_373811	endp
_TEXT	ends
	end
