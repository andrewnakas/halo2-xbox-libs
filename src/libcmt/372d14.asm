; C runtime: the entries of sinh, cosh and tanh, with the argument on the stack or in a register, and pow.

	.686
	.model flat

	extern __cintrindisp1:near
	extern __ctrandisp1:near
	extern __fast_exit:near
	extern __fload_withFB:near
	extern __load_CW:near
	extern __powhlp:near
	extern __startTwoArgErrorHandling:near
	extern __twoToTOS:near
	extern _data_462738:tbyte      ; the result of an invalid operation
	extern _data_466e00:qword      ; 0.5
	extern _data_466e08:dword      ; "pow"
	extern _data_466e2a:byte      ; sinh
	extern _data_466e4a:byte      ; cosh
	extern _data_466e6a:byte      ; tanh
	extern _data_466e8c:tbyte      ; infinity
	extern _data_480cd4:dword      ; leave without a look at the exceptions
	extern _function_32806d:near

_TEXT	segment para public 'CODE'
; sinh, argument on the stack
; @asm 0x372d14
	public _function_372d14
_function_372d14	proc near
	mov edx, offset _data_466e2a
from_stack::
	jmp __ctrandisp1
_function_372d14	endp

; cosh
; @asm 0x372d1e
	public _function_372d1e
_function_372d1e	proc near
	mov edx, offset _data_466e4a
	jmp from_stack
_function_372d1e	endp

; tanh
; @asm 0x372d25
	public _function_372d25
_function_372d25	proc near
	mov edx, offset _data_466e6a
	jmp from_stack
_function_372d25	endp

; the same three, argument in st
; @asm 0x372d2c
	public _function_372d2c
_function_372d2c	proc near
	mov edx, offset _data_466e2a
from_register::
	jmp __cintrindisp1
_function_372d2c	endp

; @asm 0x372d36
	public _function_372d36
_function_372d36	proc near
	mov edx, offset _data_466e4a
	jmp from_register
_function_372d36	endp

; @asm 0x372d3d
	public _function_372d3d
_function_372d3d	proc near
	mov edx, offset _data_466e6a
	jmp from_register
_function_372d3d	endp

; pow, arguments on the stack
; @asm 0x372d44
	public _function_372d44
_function_372d44	proc near
	jmp __pow_default
	align 4
_function_372d44	endp

; pow, x in st(1) and y in st
; @asm 0x372d48
	public _function_372d48
_function_372d48	proc near
	jmp pow_registers
pow_registers:
	sub esp, 14h
	fxch
	fstp qword ptr [esp]
	fst qword ptr [esp + 8]
	mov eax, [esp + 0ch]
	call _function_372d6c
	add esp, 14h
	ret
_function_372d48	endp

; pow; the second entry has loaded y, its high half is in eax. The control word waits on the stack, the arguments above it
; @asm 0x372d63
	public __pow_default
__pow_default	proc near
	lea edx, [esp + 0ch]
	call __fload_withFB
	public _function_372d6c
_function_372d6c::
	mov ecx, eax
	push eax
	wait
	fnstcw word ptr [esp]
	cmp word ptr [esp], 27fh
	je control_set
	call __load_CW
control_set:
	and ecx, 7ff00000h
	lea edx, [esp + 8]
	cmp ecx, 7ff00000h
	je y_special
	call __fload_withFB
	je x_special
	test eax, 7ff00000h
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
	cmp _data_480cd4, 0
	jne __fast_exit
	lea ecx, _data_466e08
	mov edx, 1dh
	jmp _function_32806d
report:
	cmp _data_480cd4, 0
	jne __fast_exit
	lea ecx, _data_466e08
	mov edx, 1dh
	call __startTwoArgErrorHandling
	pop edx
	ret
y_no_number:
	lea edx, [esp + 8]
	call __fload_withFB
	test byte ptr [esp + 16h], 8
	jne signalling
	inc ecx
	jmp both_loaded
signalling:
	faddp st(1), st
	mov eax, 1
	jmp report
x_no_number:
	test byte ptr [esp + 0eh], 8
	jne signalling
quiet:
	faddp st(1), st
	mov eax, 7
	jmp report
x_special:
	xor ecx, ecx
	jmp both_loaded
y_special:
	xor ecx, ecx
	and eax, 0fffffh
	or eax, [esp + 10h]
	jne y_no_number
	lea edx, [esp + 8]
	call __fload_withFB
both_loaded:
	mov eax, [esp + 0ch]
	mov edx, eax
	and eax, 7ff00000h
	and edx, 0fffffh
	cmp eax, 7ff00000h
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
	mov eax, 1
	jmp report
x_small:
	mov eax, [esp + 0ch]
	and eax, 0fffffh
	or eax, [esp + 8]
	jne y_loaded
	fstp st(0)
	mov eax, [esp + 14h]
	and eax, 7fffffffh
	or eax, [esp + 10h]
	je one
	call _function_372f31
	mov ch, [esp + 0fh]
	shr ch, 7
	test dword ptr [esp + 17h], 80h
	je zero
	fld _data_466e8c
	test cl, ch
	je division_by_zero
	fchs
division_by_zero:
	mov eax, 2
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
	call _function_372f31
	fchs
	test cl, cl
	jne x_positive
	fstp st(0)
	fstp st(0)
	fld _data_462738
	mov eax, 1
	jmp report
__pow_default	endp

; is st a whole number? cl = 0: no, 1: odd, 2: even
; @asm 0x372f31
	public _function_372f31
_function_372f31	proc near
	fld st(0)
	frndint
	fcomp st(1)
	mov cl, 0
	wait
	fnstsw ax
	sahf
	jne no_whole_number
	fmul _data_466e00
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
_function_372f31	endp
_TEXT	ends
	end
