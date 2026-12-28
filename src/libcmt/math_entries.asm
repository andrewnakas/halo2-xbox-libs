; C library: the entries of sinh, cosh, tanh, exp and fmod. Each has two: one for the argument on the stack, as in C, and one
; with a name that begins with __CI, which compiled code calls with the argument on the floating point stack. They hand the
; description of the function (name, number, jump table) to the frames in math_finite.asm, which call the dispatcher.

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_math.h"
	~

	extern __cintrindisp1:near

	extern __cintrindisp2:near
	extern __ctrandisp1:near
	extern __ctrandisp2:near
	extern _g_cosh_description:byte      ; cosh
	extern _g_exp_description:byte      ; exp
	extern _g_fmod_description:byte      ; fmod
	extern _g_sinh_description:byte      ; sinh
	extern _g_tanh_description:byte      ; tanh

_TEXT	segment para public 'CODE'
; sinh, argument on the stack
; @asm 0x372d14
	public _sinh
_sinh	proc near
	mov edx, offset _g_sinh_description
from_stack::
	jmp __ctrandisp1
_sinh	endp

; cosh
; @asm 0x372d1e
	public _cosh
_cosh	proc near
	mov edx, offset _g_cosh_description
	jmp from_stack
_cosh	endp

; tanh
; @asm 0x372d25
	public _tanh
_tanh	proc near
	mov edx, offset _g_tanh_description
	jmp from_stack
_tanh	endp

; the same three, argument in st
; @asm 0x372d2c
	public __CIsinh
__CIsinh	proc near
	mov edx, offset _g_sinh_description
from_register::
	jmp __cintrindisp1
__CIsinh	endp

; @asm 0x372d36
	public __CIcosh
__CIcosh	proc near
	mov edx, offset _g_cosh_description
	jmp from_register
__CIcosh	endp

; @asm 0x372d3d
	public __CItanh
__CItanh	proc near
	mov edx, offset _g_tanh_description
	jmp from_register
__CItanh	endp
_TEXT	ends

_TEXT2	segment para public 'CODE'   ; at an address of its own, as in the original
; exp, argument on the stack; the second jump is the entry for an argument in st
; @asm 0x372ff8
	public _exp
_exp	proc near
	jmp exp_from_stack
	align 4
	jmp exp_from_register
exp_from_stack:
	mov edx, offset _g_exp_description
	jmp __ctrandisp1
exp_from_register:
	mov edx, offset _g_exp_description
	jmp __cintrindisp1
_exp	endp
_TEXT2	ends

_TEXT3	segment para public 'CODE'   ; at an address of its own, as in the original
; fmod, arguments on the stack; behind it the entry for arguments in st(1) and st
; @asm 0x373b60
	public _fmod
_fmod	proc near
	mov edx, offset _g_fmod_description
	jmp __ctrandisp2
_fmod	endp

; @asm 0x373b6a
	public __CIfmod
__CIfmod	proc near
	mov edx, offset _g_fmod_description
	jmp __cintrindisp2
__CIfmod	endp
_TEXT3	ends
	end
