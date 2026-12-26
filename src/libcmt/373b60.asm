; C runtime: the entries of fmod, with the arguments on the stack or in registers.

	.686
	.model flat

	extern __cintrindisp2:near
	extern __ctrandisp2:near
	extern _data_4800ac:byte      ; fmod

_TEXT	segment para public 'CODE'
; @asm 0x373b60
	public _function_373b60
_function_373b60	proc near
	mov edx, offset _data_4800ac
	jmp __ctrandisp2
_function_373b60	endp

; @asm 0x373b6a
	public __CIfmod
__CIfmod	proc near
	mov edx, offset _data_4800ac
	jmp __cintrindisp2
__CIfmod	endp
_TEXT	ends
	end
