; Tells a debugger where a jump out of a block with __try, or a call of its __finally, leads to: written by hand. try_frames.cpp and
; frame_jumps.cpp call it; crt_eh.h has the codes (_notice_..).

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_eh.h"
	~

	extern _g_unwind_notice:dword      ; signature, address, code, frame

_TEXT	segment para public 'CODE'
; Notes the address in eax, the frame in ebp and the code in ecx. The code lies on the stack too and is taken off.
; @asm 0x320cd1
	public _notify_unwind@4
_notify_unwind@4	proc near
	push ebx
	push ecx
	mov ebx, offset _g_unwind_notice
	jmp store
; Does the same for a caller that has the code only on the stack. As in the original __NLG_Notify does not note that code but [ebp + 8], the
; first argument of the function that the frame belongs to: a debugger would be told a wrong code.
	public __NLG_Notify
__NLG_Notify::
	push ebx
	push ecx
	mov ebx, offset _g_unwind_notice
	mov ecx, [ebp + 8]
store:
	mov [ebx + 8], ecx
	mov [ebx + 4], eax
	mov [ebx + 12], ebp
	pop ecx
	pop ebx
	ret 4
_notify_unwind@4	endp
_TEXT	ends
	end
