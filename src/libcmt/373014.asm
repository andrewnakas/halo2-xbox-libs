; C runtime: asin on the floating point unit.

	.686
	.model flat

	extern __checkTOS_withFB:near
	extern __convertTOStoQNaN:near
	extern __fast_exit:near
	extern __fload_withFB:near
	extern __load_CW:near
	extern __math_exit:near
	extern _data_462738:tbyte      ; the result of an invalid operation
	extern _data_462742:tbyte      ; half of pi
	extern _data_466e0c:dword      ; "asin"
	extern _data_480cd4:dword      ; leave without a look at the exceptions
	extern _function_327f47:near

_TEXT	segment para public 'CODE'
; asin of st
; @asm 0x373014
	public _function_373014
_function_373014	proc near
	sub esp, 0ch
	fst qword ptr [esp]
	call __checkTOS_withFB
	call _function_373031
	add esp, 0ch
	ret
_function_373014	endp

; double asin(double x) = atan2(x, sqrt((1 + x) * (1 - x)))
; @asm 0x373028
	public _asin
_asin	proc near
	lea edx, [esp + 4]
	call __fload_withFB
; x in st and on the stack, its high half in eax; equal: infinite or no number
	public _function_373031
_function_373031::
	push edx
	wait
	fnstcw word ptr [esp]
	je special
	cmp word ptr [esp], 27fh
	je control_set
	call __load_CW
control_set:
	cmp eax, 3ff00000h
	jae not_below_1
	fld1
	fadd st, st(1)
	fld1
	fsub st, st(2)
	fmulp st(1), st
	fsqrt
	fpatan
finish:
	cmp _data_480cd4, 0
	jne __fast_exit
	mov edx, 0eh
	lea ecx, _data_466e0c
	jmp __math_exit
not_below_1:
	ja out_of_range   ; negative numbers, too, are above in this comparison
	mov eax, [esp + 0ch]
	mov ecx, eax
	and eax, 0fffffh
	or eax, [esp + 8]
	jne out_of_range
	and ecx, 80000000h
	fstp st(0)
	fld _data_462742
	je finish
	fchs
	jmp finish
no_number:
	call __convertTOStoQNaN
	jmp report
special:
	test eax, 0fffffh
	jne no_number
	cmp dword ptr [esp + 8], 0
	jne no_number
out_of_range:
	fstp st(0)
	fld _data_462738
	mov eax, 1
report:
	cmp _data_480cd4, 0
	jne __fast_exit
	mov edx, 0eh
	lea ecx, _data_466e0c
	call _function_327f47
	pop edx
	ret
_asin	endp
_TEXT	ends
	end
