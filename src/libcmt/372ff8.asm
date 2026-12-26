; C runtime: the entries of exp, with the argument on the stack or in a register.

	.686
	.model flat

	extern __cintrindisp1:near
	extern __ctrandisp1:near
	extern _data_466ec6:byte      ; exp

_TEXT	segment para public 'CODE'
; @asm 0x372ff8
	public _function_372ff8
_function_372ff8	proc near
	jmp from_stack
	align 4
	jmp from_register
from_stack:
	mov edx, offset _data_466ec6
	jmp __ctrandisp1
from_register:
	mov edx, offset _data_466ec6
	jmp __cintrindisp1
_function_372ff8	endp
_TEXT	ends
	end
