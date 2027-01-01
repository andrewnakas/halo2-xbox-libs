; Intel's signal processing library: the largest element of a vector and its index. Output of Intel's C compiler: stack aligned through ebx,
; arguments of calls stored to the bottom of the frame or, for functions that take them off, pushed (see fft_real.asm).
; The comparison loops use `fcomi` and `fcmovnbe`. ippsMinIndx_32f is the name in the table of functions, though it looks for the
; largest, not the smallest element; C code calls it vector_find_largest (ipps_lib.h).

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _ippsMax_32f@12:near
	extern _largest_float_of_blocks:near
	extern _find_dword:near	; int (const float *vector, float value): the first element of this value
	extern _find_largest_float_x87:near
	include ipps_filler.inc

_TEXT	segment para public 'CODE'

; Finds the largest element, *result, and the index of the first one that is as large, *index; `index` may be null if only the value is
; wanted. Returns 0, or -8 for a null pointer (`vector`, `result`) and -6 for a count below 1. As in the original the index of ippsMinIndx_32f
; can be that of a later element if the largest one is 0 and the vector has both 0 and -0, because the search in blocks looks for the bits of
; the one that it has found. That search is used if `index` is not null, from 34 elements on, if the vector
; is at a multiple of 4 bytes.
;
; int __stdcall ippsMinIndx_32f(const float *vector, int count, float *result, int *index)
; @asm 0x356e24 intel
	public _ippsMinIndx_32f@16
_ippsMinIndx_32f@16	proc near
vector	textequ <[ebx + 8]>
count	textequ <[ebx + 12]>
result	textequ <[ebx + 16]>
index	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push esi
	sub esp, 28
	mov ecx, vector
	mov edx, count
	mov esi, result
	mov eax, index
	test ecx, ecx
	je null_pointer
	test esi, esi
	je null_pointer
	test edx, edx
	jle bad_count
	test eax, eax
	je no_index
	test cl, 3
	jne small
	cmp edx, 34
	jge large
small:                                ; Short vectors and addresses between float boundaries use the scalar search.
	mov [esp], ecx
	mov [esp + 4], edx
	mov [esp + 8], eax
	call _find_largest_float_x87
	fstp dword ptr [esi]
	xor eax, eax
	add esp, 28
	pop esi
	mov esp, ebx
	pop ebx
	ret 16
large:                                ; Longer aligned vectors can search for a maximum by blocks.
	mov [esp], ecx
	mov [esp + 4], edx
	mov [esp + 8], eax
	call _find_largest_float
	fstp dword ptr [esi]
	xor eax, eax
	add esp, 28
	pop esi
	mov esp, ebx
	pop ebx
	ret 16
no_index:                             ; A caller that wants only the value can skip the search for its position.
	push esi
	push edx
	push ecx
	call _ippsMax_32f@12
	add esp, 28
	pop esi
	mov esp, ebx
	pop ebx
	ret 16
null_pointer:
	mov eax, 0fffffff8h
	add esp, 28
	pop esi
	mov esp, ebx
	pop ebx
	ret 16
bad_count:
	mov eax, 0fffffffah
	add esp, 28
	pop esi
	mov esp, ebx
	pop ebx
	ret 16
_ippsMinIndx_32f@16	endp
	fill 4

k_block_elements equ 800h	; so many are looked at at once, 8192 bytes

; Returns the maximum and its first index, which may skip an earlier zero of the opposite sign. Pass at least 34 elements at a
; multiple of 4 bytes, and a place for the index.
; float find_largest_float(const float *vector, int count, int *index)
; Single elements up to a multiple of 16 bytes; then blocks of k_block_elements, whose largest is found with the SSE unit and looked up only if
; it beats the one before; a last block of 8 to k_block_elements elements, a multiple of 8; and the last 0 to 7 alone. find_dword, which looks
; an element up, needs no length, because the element is in the block.
; edi: elements done; esi: index of the largest so far, but in the loop over the blocks their address, while the index waits in saved_best
; @asm 0x356ec4 intel
	public _find_largest_float
_find_largest_float	proc near
vector	textequ <[ebx + 8]>
count	textequ <[ebx + 12]>
index	textequ <[ebx + 16]>
single	textequ <[esp + 24]>
saved_left	textequ <[esp + 32]>
largest	textequ <[esp + 40]>
saved_best	textequ <[esp + 48]>
tail	textequ <[esp + 52]>
last_block	textequ <[esp + 56]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	push ebp
	sub esp, 68
	mov edx, vector
	mov ebp, count
	xor edi, edi
	xor esi, esi
	fld dword ptr [edx]
	test dl, 0ch
	fstp qword ptr largest
	je at_16
	mov ecx, vector
	fld qword ptr largest
	fill 8
single_elements:                      ; Scan single values up to the first aligned block.
	fld dword ptr [ecx + edi*4]
	fld st(1)
	add edx, 4
	fxch
	fcomi st, st(2)
	fxch st(2)
	fcmovnbe st, st(2)
	fxch st(2)
	fcomip st, st(1)
	fstp st(0)
	cmova esi, edi
	inc edi
	dec ebp
	je store_early
	test dl, 0ch
	jne single_elements
	fstp qword ptr largest
at_16:
	mov edx, ebp
	and edx, 7
	sub ebp, edx
	mov tail, edx
	lea eax, [ebp - k_block_elements]
	test eax, eax
	jle last_blocks
	mov edx, vector
	lea edx, [edx + edi*4]
	mov ebp, eax
	mov saved_best, esi
	mov esi, edx
	fill 3
next_block:                           ; Compare each full block's maximum with the best value so far.
	mov saved_left, ebp
	mov [esp], esi
	mov dword ptr [esp + 4], k_block_elements
	call _largest_float_of_blocks
	fld qword ptr largest
	fcomip st, st(1)
	jb larger_in_block
	fstp st(0)
	jmp block_done
larger_in_block:                      ; Only a new maximum needs a second search for its first position in the block.
	fst dword ptr single
	fld dword ptr single
	fstp qword ptr largest
	mov [esp], esi
	fstp dword ptr [esp + 4]
	call _find_dword
	mov saved_best, eax
	add saved_best, edi
block_done:
	add esi, 4*k_block_elements
	add edi, k_block_elements
	add ebp, -k_block_elements
	test ebp, ebp
	jg next_block
	mov ebp, saved_left
	mov esi, saved_best
last_blocks:                          ; Process the remaining complete groups before looking at individual values.
	mov edx, vector
	lea ecx, [edx + edi*4]
	mov last_block, ecx
	mov [esp], ecx
	mov [esp + 4], ebp
	call _largest_float_of_blocks
	fld qword ptr largest
	fcomip st, st(1)
	jb larger_in_last
	fstp st(0)
	jmp last_done
larger_in_last:
	fst dword ptr single
	mov eax, last_block
	fld dword ptr single
	fstp qword ptr largest
	mov [esp], eax
	fstp dword ptr [esp + 4]
	call _find_dword
	mov esi, eax
	add esi, edi
last_done:
	add ebp, edi
	mov edx, tail
	test edx, edx
	je store
	mov ecx, edx
	mov edx, vector
	fld qword ptr largest
tail_elements:                        ; Compare the trailing elements one by one, keeping the earlier index on ties.
	fld dword ptr [edx + ebp*4]
	fxch
	fst dword ptr single
	fld dword ptr single
	fxch st(2)
	fcomi st, st(1)
	fxch
	fcmovnbe st, st(1)
	fstp dword ptr single
	fld dword ptr single
	fxch
	fcomip st, st(2)
	fxch
	fstp st(0)
	cmova esi, ebp
	inc ebp
	dec ecx
	jne tail_elements
	fstp qword ptr largest
store:
	mov edx, index
	mov [edx], esi
	fld qword ptr largest
	add esp, 68
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
store_early:
	fstp qword ptr largest
	mov edx, index
	mov [edx], esi
	fld qword ptr largest
	add esp, 68
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
_find_largest_float	endp

_TEXT	ends
	end
