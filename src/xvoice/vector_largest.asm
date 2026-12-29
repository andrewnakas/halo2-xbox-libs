; Intel's signal processing library: the checked entry of the search for the largest element. Output of Intel's C compiler: stack aligned
; through ebx, arguments of the call stored to the bottom of the frame (see fft_tables.asm).

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _vector_largest_float:near

_TEXT	segment para public 'CODE'

; Finds the largest element of a vector, *result. Returns 0, or -8 for a null pointer and -6 for a count below 1.
; int __stdcall ippsMax_32f(const float *vector, int count, float *result)
; @asm 0x366b4c intel
	public _ippsMax_32f@12
_ippsMax_32f@12	proc near
vector	textequ <[ebx + 8]>
count	textequ <[ebx + 12]>
result	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 16
	mov eax, vector
	mov edx, count
	mov ecx, result
	test eax, eax
	je null_pointer
	test ecx, ecx
	je null_pointer
	test edx, edx
	jle bad_count
	mov [esp], eax
	mov [esp + 4], edx
	mov [esp + 8], ecx
	call _vector_largest_float
	xor eax, eax
	mov esp, ebx
	pop ebx
	ret 12
null_pointer:
	mov eax, 0fffffff8h
	mov esp, ebx
	pop ebx
	ret 12
bad_count:
	mov eax, 0fffffffah
	mov esp, ebx
	pop ebx
	ret 12
_ippsMax_32f@12	endp

_TEXT	ends
	end
