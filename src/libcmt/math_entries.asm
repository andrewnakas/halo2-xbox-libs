; The entries of sinh, cosh, tanh, exp and fmod. Each function has two: one for arguments on the stack, as in C, and one for calls from
; compiled code, with the arguments in registers of the floating point unit. The second has a name that begins with __CI; that of exp,
; __CIexp, is the second jump in _exp. All of them load edx with the description of the function and jump to one of the four functions of
; math_finite.asm that open the frame and call the dispatcher. The result comes back in st.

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
; Returns in st the hyperbolic sine of x, which is on the stack.
; @asm 0x372d14
	public _sinh
_sinh	proc near
	mov edx, offset _g_sinh_description
from_stack::
	jmp __ctrandisp1
_sinh	endp

; Returns in st the hyperbolic cosine of x, which is on the stack.
; @asm 0x372d1e
	public _cosh
_cosh	proc near
	mov edx, offset _g_cosh_description
	jmp from_stack
_cosh	endp

; Returns in st the hyperbolic tangent of x, which is on the stack.
; @asm 0x372d25
	public _tanh
_tanh	proc near
	mov edx, offset _g_tanh_description
	jmp from_stack
_tanh	endp

; Returns the hyperbolic sine of st.
; @asm 0x372d2c
	public __CIsinh
__CIsinh	proc near
	mov edx, offset _g_sinh_description
from_register::
	jmp __cintrindisp1
__CIsinh	endp

; Returns the hyperbolic cosine of st.
; @asm 0x372d36
	public __CIcosh
__CIcosh	proc near
	mov edx, offset _g_cosh_description
	jmp from_register
__CIcosh	endp

; Returns the hyperbolic tangent of st.
; @asm 0x372d3d
	public __CItanh
__CItanh	proc near
	mov edx, offset _g_tanh_description
	jmp from_register
__CItanh	endp
_TEXT	ends

_TEXT2	segment para public 'CODE'   ; at an address of its own, as in the original
; Returns in st e to the power of x, which is on the stack. The second jump, 4 bytes after the first, is __CIexp, the entry for x in st.
; @asm 0x372ff8
	public _exp, __CIexp
_exp	proc near
	jmp exp_from_stack
	align 4
__CIexp::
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
; Returns the remainder of x / y with the sign of x, both on the stack; for an x of 0 always plus 0. As in the original fmod takes an
; infinite y as a domain error; the C standard asks for x then.
; @asm 0x373b60
	public _fmod
_fmod	proc near
	mov edx, offset _g_fmod_description
	jmp __ctrandisp2
_fmod	endp

; Returns the remainder of st(1) divided by st. An infinite divisor causes a domain error.
; @asm 0x373b6a
	public __CIfmod
__CIfmod	proc near
	mov edx, offset _g_fmod_description
	jmp __cintrindisp2
__CIfmod	endp
_TEXT3	ends
	end
