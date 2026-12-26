; C runtime: helpers of the mathematical functions: arguments that are no numbers, control words, and the ends of the
; functions, which look for exceptions. ecx: name of the function, edx: its number, for the report of an error.

	.686
	.model flat

	extern __startTwoArgErrorHandling:near
	extern _data_416204:qword      ; 1.0
	extern _data_416218:qword      ; the largest number
	extern _data_416220:qword      ; the smallest normal number
	extern _data_416228:qword      ; -1536.0
	extern _data_416230:qword      ; 1536.0
	extern _data_416238:qword      ; infinity
	extern _data_416240:qword      ; 0.0
	extern _function_327f47:near

_TEXT	segment para public 'CODE'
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

; all exceptions masked, 53 bits at least; the control word of the caller is on the stack above the return address
; @asm 0x327f99
	public __load_CW
__load_CW	proc near
	mov edx, [esp + 4]
	and edx, 300h
	or edx, 7fh
	mov [esp + 6], dx
	fldcw word ptr [esp + 6]
	ret
__load_CW	endp

; st is no number, its high half is in eax; returns the kind of error: 7 quiet, 1 signalling
; @asm 0x327fb0
	public __convertTOStoQNaN
__convertTOStoQNaN	proc near
	test eax, 80000h
	je signalling
	mov eax, 7
	ret
signalling:
	fadd _data_416204
	mov eax, 1
	ret
__convertTOStoQNaN	endp

; loads the number at edx; equal flags: it is infinite or no number, its high half in eax. The load as 80 bits keeps a
; signalling one as it is
; @asm 0x327fc9
	public __fload_withFB
__fload_withFB	proc near
	mov eax, [edx + 4]
	and eax, 7ff00000h
	cmp eax, 7ff00000h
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
	test eax, 0
	mov eax, [edx + 4]
	ret
__fload_withFB	endp

; the same test for the number at [esp + 4]
; @asm 0x32800c
	public __checkTOS_withFB
__checkTOS_withFB	proc near
	mov eax, [esp + 8]
	and eax, 7ff00000h
	cmp eax, 7ff00000h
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
	cmp word ptr [esp], 27fh
	je control_usual
	fldcw word ptr [esp]
control_usual:
	pop edx
	ret
__fast_exit	endp

; the same, but a lost precision is reported if the caller has not masked it
; @asm 0x32802f
	public __math_exit
__math_exit	proc near
	mov ax, [esp]
	cmp ax, 27fh
	je control_usual_2
	and ax, 20h
	je restore_control
	wait
	fnstsw ax
	and ax, 20h
	je restore_control
	mov eax, 8
	call _function_327f47
	pop edx
	ret
restore_control:
	fldcw word ptr [esp]
control_usual_2:
	pop edx
	ret
__math_exit	endp

; also looks whether the result fits into a double; the second entry tests for numbers that are too small, too
; @asm 0x328059
	public __check_overflow_exit
__check_overflow_exit	proc near
	sub esp, 8
	fst qword ptr [esp]
	mov eax, [esp + 4]
	add esp, 8
	and eax, 7ff00000h
	jmp test_high_half
	public _function_32806d
_function_32806d::
	sub esp, 8
	fst qword ptr [esp]
	mov eax, [esp + 4]
	add esp, 8
	and eax, 7ff00000h
	je underflow
test_high_half:
	cmp eax, 7ff00000h
	je overflow
	mov ax, [esp]
	cmp ax, 27fh
	je control_usual_3
	and ax, 20h
	jne restore_control_2
	wait
	fnstsw ax
	and ax, 20h
	je restore_control_2
	mov eax, 8   ; loss of precision
report:
	cmp edx, 1dh   ; pow
	je two_arguments
	call _function_327f47
	pop edx
	ret
two_arguments:
	call __startTwoArgErrorHandling
	pop edx
	ret
restore_control_2:
	fldcw word ptr [esp]
control_usual_3:
	pop edx
	ret
underflow:
	fld _data_416230
	fxch   ; the exponent comes back into the range
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _data_416220
	wait
	fnstsw ax
	sahf
	mov eax, 4
	jae report
	fmul _data_416240
	jmp report
overflow:
	fld _data_416228
	fxch
	fscale
	fstp st(1)
	fld st(0)
	fabs
	fcomp _data_416218
	wait
	fnstsw ax
	sahf
	mov eax, 3
	jbe report
	fmul _data_416238
	jmp report
__check_overflow_exit	endp
_TEXT	ends
	end
