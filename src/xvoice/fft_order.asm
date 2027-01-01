; Intel's signal processing library: puts the elements of a vector into bit-reversed order, the first (or last) step of a fast Fourier
; transform: element i changes places with the one whose index has the bits of i in reverse order. swap_order_ works in place (begin with
; exchange_pair), copy_order_ writes to another vector (copy_pair).
; The ending says what the elements are: 4, 8 or 16 bytes, complex numbers of two float or two double, float and double. Integer registers
; or the coprocessor move them; if the vectors lie at multiples of 8, swap_order_4 takes SSE for the pairs, and swap_order_8 and both
; .._complex take MMX, copy_order_complex only from 8 elements on.
;
; count is a power of two, the one the table was made for; nothing checks it. swap_order_ does nothing for fewer than 4 elements, copy_order_
; does not read the table for fewer than 8. 0 is no power of two: with it copy_order_ would copy two elements.
;
; Hand-written assembly: the same register plan and the same table walk in all thirteen, scaled indexes as they are in the table, MASM's own
; long filler in front of the loops. Here the macro to_other_dwords makes copy_order_8 and copy_order_16.
;
; table: made by fft_make_swap_table (fft_tables.asm); that of fft_make_order_table is another one. An entry is twice the index of an
; element, and these indexes are even; so `scale`, by which the macros multiply an entry, is half the size of an element.
; First come pairs (i, j) of the lower half that change places, up to a single 0; then the indexes that stay where they are, up to another
; 0. The first index that stays is 0 itself. The 0 that ends the pairs stands for it and remains in ecx.
; next_pair reads two entries at a time, so it also reads the entry after that 0. next_single reads this entry again at [ebp - 4] and advances the
; pointer by one entry.
; With m half the number of elements, one pair of the table stands for four exchanges: i and j; i + 1 and j + m; i + m and j + 1; i + m + 1
; and j + m + 1.
; esi (and eax or edx) points to the upper half of the vector, elements at `+ item` are the odd ones.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	include ipps_registers.inc

; The next pair of the table.
next_pair macro
	mov ecx, [ebp]
	mov edx, [ebp + 4]
	add ebp, 8
	endm

; The next single index: the table pointer is one entry too far, because next_pair always reads two.
next_single macro
	mov ecx, [ebp - 4]
	add ebp, 4
	test ecx, ecx
	endm

; Two places in memory change their contents: n dwords by integer registers.
exchange_dwords macro a, b, n
	local k
k = 0
	repeat n
	mov eax, [a + k]
	mov ebx, [b + k]
	mov [b + k], eax
	mov [a + k], ebx
k = k + 4
	endm
	endm

; The same with 8 bytes.
exchange_mmx macro a, b
	movq mm0, [a]
	movq mm1, [b]
	movq [b], mm0
	movq [a], mm1
	endm

; The same with one number, `kind` dword or qword.
exchange_real macro a, b, kind
	fld kind ptr [a]
	fld kind ptr [b]
	fstp kind ptr [a]
	fstp kind ptr [b]
	endm

; The same with a complex number, two of them.
exchange_complex macro a, b, kind, part
	exchange_real <a>, <b>, kind
	exchange_real <a + part>, <b + part>, kind
	endm

; Four exchanges for a pair of the table.
exchange_pair macro scale, item, n
	exchange_dwords <edi + ecx*scale>, <edi + edx*scale>, n
	exchange_dwords <esi + ecx*scale + item>, <esi + edx*scale + item>, n
	exchange_dwords <esi + ecx*scale>, <edi + edx*scale + item>, n
	exchange_dwords <edi + ecx*scale + item>, <esi + edx*scale>, n
	endm

; An index that stays: only the elements i + 1 and i + m change places.
exchange_middle macro scale, item, n
	exchange_dwords <edi + ecx*scale + item>, <esi + ecx*scale>, n
	endm

; 8-byte elements at a multiple of 8, both loops
in_place_mmx macro done
	local pairs, singles
	cmp ecx, 0
	jle singles
	align 16
pairs:
	exchange_mmx <esi + ecx*4 + 8>, <esi + edx*4 + 8>
	exchange_mmx <edi + ecx*4>, <edi + edx*4>
	exchange_mmx <edi + ecx*4 + 8>, <esi + edx*4>
	exchange_mmx <esi + ecx*4>, <edi + edx*4 + 8>
	next_pair
	cmp ecx, 0
	jg pairs
singles:
	exchange_mmx <edi + ecx*4 + 8>, <esi + ecx*4>
	next_single
	jne singles
	emms
	jmp done
	endm

; Complex elements on the coprocessor, both loops.
in_place_complex macro scale, kind, part, reach
	local pairs, singles
	cmp ecx, 0
	jle reach singles
	align 16
pairs:
	lea eax, [edi + ecx*scale]
	lea ebx, [edi + edx*scale]
	lea ecx, [esi + ecx*scale]
	lea edx, [esi + edx*scale]
	exchange_complex eax, ebx, kind, part
	exchange_complex <ecx + 2*part>, <edx + 2*part>, kind, part
	exchange_complex <eax + 2*part>, edx, kind, part
	exchange_complex <ebx + 2*part>, ecx, kind, part
	next_pair
	cmp ecx, 0
	jg pairs
singles:
	lea eax, [edi + ecx*scale + 2*part]
	lea ebx, [esi + ecx*scale]
	mov ecx, [ebp - 4]
	add ebp, 4
	exchange_complex eax, ebx, kind, part
	test ecx, ecx
	jne singles
	endm

; arguments of swap_order_
vector	textequ <[esp + 20]>
count	textequ <[esp + 24]>
table	textequ <[esp + 28]>

in_place_start macro scale
	save_all
	mov edi, vector
	mov ecx, count
	mov ebp, table
	cmp ecx, 4
	jl done
	lea esi, [edi + ecx*scale]
	next_pair
	endm

_TEXT	segment para public 'CODE'

; Permutes 4-byte elements in place by reversing the bits of each index, leaving lengths 1 and 2 unchanged.
; void swap_order_4(void *vector, int count, const int *table)
; @asm 0x35eb50
	public _swap_order_4
_swap_order_4	proc near
	in_place_start 2
	test ecx, ecx
	je singles
	test edi, 7
	jne pairs
	align 16
pairs_xmm:			; at a multiple of 8: elements of both halves together
	movlps xmm0, qword ptr [edi + ecx*2]
	movlps xmm1, qword ptr [esi + ecx*2]
	movlps xmm2, qword ptr [edi + edx*2]
	movlps xmm3, qword ptr [esi + edx*2]
	unpcklps xmm0, xmm1
	movhps qword ptr [esi + edx*2], xmm0
	movlps qword ptr [edi + edx*2], xmm0
	unpcklps xmm2, xmm3
	movhps qword ptr [esi + ecx*2], xmm2
	movlps qword ptr [edi + ecx*2], xmm2
	next_pair
	test ecx, ecx
	jne pairs_xmm
	jmp singles
	align 16
pairs:
	exchange_dwords <edi + ecx*2>, <edi + edx*2>, 1
	exchange_dwords <edi + ecx*2 + 4>, <esi + edx*2>, 1
	exchange_dwords <esi + ecx*2>, <edi + edx*2 + 4>, 1
	exchange_dwords <esi + ecx*2 + 4>, <esi + edx*2 + 4>, 1
	next_pair
	test ecx, ecx
	jne pairs
singles:
	exchange_middle 2, 4, 1
	next_single
	jne singles
done:
	restore_all
_swap_order_4	endp

	align 16
; Permutes 8-byte elements in place by reversing the bits of each index, leaving lengths 1 and 2 unchanged.
; @asm 0x35ec40
	public _swap_order_8
_swap_order_8	proc near
	in_place_start 4
	test edi, 7
	jne not_at_8
	in_place_mmx done
not_at_8:
	cmp ecx, 0
	jle singles
	align 16
pairs:
	exchange_pair 4, 8, 2
	next_pair
	test ecx, ecx
	jne pairs
singles:
	exchange_middle 4, 8, 2
	next_single
	jne singles
done:
	restore_all
_swap_order_8	endp

	align 16
; Permutes 16-byte elements in place by reversing the bits of each index, leaving lengths 1 and 2 unchanged.
; @asm 0x35edd0
	public _swap_order_16
_swap_order_16	proc near
	in_place_start 8
	test ecx, ecx
	je singles
	align 16
pairs:
	exchange_pair 8, 16, 4
	next_pair
	test ecx, ecx
	jne pairs
singles:
	exchange_middle 8, 16, 4
	next_single
	jne singles
done:
	restore_all
_swap_order_16	endp

	align 16
; Permutes complex float pairs in place by reversing the bits of each index, leaving lengths 1 and 2 unchanged.
; @asm 0x35ef60
	public _swap_order_complex
_swap_order_complex	proc near
	in_place_start 4
	test edi, 7
	jne not_at_8
	in_place_mmx done
not_at_8:
	in_place_complex 4, dword, 4
done:
	restore_all
_swap_order_complex	endp

	align 16
; Permutes doubles in place by reversing the bits of each index, leaving lengths 1 and 2 unchanged.
; @asm 0x35f0d0
	public _swap_order_double
_swap_order_double	proc near
	in_place_start 4
	cmp ecx, 0
	jle singles
	align 16
pairs:
	exchange_real <edi + ecx*4>, <edi + edx*4>, qword
	exchange_real <edi + ecx*4 + 8>, <esi + edx*4>, qword
	exchange_real <edi + edx*4 + 8>, <esi + ecx*4>, qword
	exchange_real <esi + ecx*4 + 8>, <esi + edx*4 + 8>, qword
	next_pair
	cmp ecx, 0
	jg pairs
singles:
	exchange_real <edi + ecx*4 + 8>, <esi + ecx*4>, qword
	next_single
	jne singles
done:
	restore_all
_swap_order_double	endp

	align 16
; Permutes complex double pairs in place by reversing the bits of each index, leaving lengths 1 and 2 unchanged.
; @asm 0x35f170
	public _swap_order_complex_double
_swap_order_complex_double	proc near
	in_place_start 8
	in_place_complex 8, qword, 8, <near ptr>
done:
	restore_all
_swap_order_complex_double	endp

; ---- to another vector ----

; Copies n dwords from a to b; the other copies of this kind move one element each and do not use n.
copy_dwords macro a, b, n
	local k
k = 0
	repeat n
	mov eax, [a + k]
	mov [b + k], eax
k = k + 4
	endm
	endm

copy_mmx macro a, b, n
	movq mm0, [a]
	movq [b], mm0
	endm

copy_float macro a, b, n
	fld dword ptr [a]
	fstp dword ptr [b]
	endm

copy_double macro a, b, n
	fld qword ptr [a]
	fstp qword ptr [b]
	endm

copy_complex_float macro a, b, n
	fld dword ptr [a]
	fld dword ptr [a + 4]
	fstp dword ptr [b + 4]
	fstp dword ptr [b]
	endm

copy_complex_double macro a, b, n
	fld qword ptr [a]
	fld qword ptr [a + 8]
	fstp qword ptr [b + 8]
	fstp qword ptr [b]
	endm

; Copies eight elements for one pair of the table, the first four to the lower half of the destination, the last four to the upper half. `lower`
; and `upper` are the registers with the addresses of these halves. If both are ebx, `turn` loads the upper address into it after the first four
; copies, otherwise it is empty.
copy_pair macro copy, scale, item, n, lower, upper, turn
	copy <edi + ecx*scale>, <lower + edx*scale>, n
	copy <edi + edx*scale>, <lower + ecx*scale>, n
	copy <esi + ecx*scale>, <lower + edx*scale + item>, n
	copy <esi + edx*scale>, <lower + ecx*scale + item>, n
	turn
	copy <edi + ecx*scale + item>, <upper + edx*scale>, n
	copy <edi + edx*scale + item>, <upper + ecx*scale>, n
	copy <esi + ecx*scale + item>, <upper + edx*scale + item>, n
	copy <esi + edx*scale + item>, <upper + ecx*scale + item>, n
	endm

; An index that stays.
copy_single macro copy, scale, item, n, lower, upper
	copy <edi + ecx*scale>, <lower + ecx*scale>, n
	copy <edi + ecx*scale + item>, <upper + ecx*scale>, n
	copy <esi + ecx*scale>, <lower + ecx*scale + item>, n
	copy <esi + ecx*scale + item>, <upper + ecx*scale + item>, n
	endm

; Fewer than 8 elements, without the table: the first, the last, and with 4 the two in the middle.
copy_few macro copy, scale, item, n, upper
	copy edi, ebx, n
	copy <esi + ecx*scale - item>, <upper + ecx*scale - item>, n
	cmp ecx, 4
	jl done
	copy <edi + item>, <ebx + 2*item>, n
	copy <edi + 2*item>, <ebx + item>, n
	endm

; Elements moved by eax. The destination's halves share ebx, the upper one waits in the slot `upper_half`.
; arguments, with five registers on the stack
upper_half textequ <[esp]>
source	textequ <[esp + 24]>
dest	textequ <[esp + 28]>
count_2	textequ <[esp + 32]>
table_2	textequ <[esp + 36]>

to_other_start macro scale
	save_all
	push ebx
	mov edi, source
	mov ecx, count_2
	mov ebx, dest
	mov ebp, table_2
	lea esi, [edi + ecx*scale]
	lea edx, [ebx + ecx*scale]
	cmp ecx, 8
	jl few
	mov ecx, [ebp]
	add ebp, 8
	test ecx, ecx
	je singles
	mov upper_half, edx
	mov edx, [ebp - 4]
	align 16
	endm

to_other_next macro
	mov ebx, dest
	mov ecx, [ebp - 8]
	mov edx, [ebp - 4]
	test ecx, ecx
	endm

to_other_dwords macro name, scale, item, n
	public name
name	proc near
	to_other_start scale
pairs:
	add ebp, 8
	copy_pair copy_dwords, scale, item, n, ebx, ebx, <mov ebx, upper_half>
	to_other_next
	jne pairs
	mov edx, upper_half
singles:
	add ebp, 4
	copy_single copy_dwords, scale, item, n, ebx, edx
	mov ecx, [ebp - 8]
	test ecx, ecx
	jne singles
	jmp done
few:
	copy_few copy_dwords, scale, item, n, edx
done:
	pop ebx
	restore_all
name	endp
	endm

	align 16
; Copies 4-byte elements in bit-reversed index order, skipping the table for lengths below 8.
; void copy_order_4(const void *source, void *dest, int count, const int *table)
; @asm 0x35f240
	public _copy_order_4
_copy_order_4	proc near
	to_other_start 2
pairs:
	add ebp, 8
	copy_dwords <esi + ecx*2>, <ebx + edx*2 + 4>, 1
	copy_dwords <edi + edx*2>, <ebx + ecx*2>, 1
	copy_dwords <esi + edx*2>, <ebx + ecx*2 + 4>, 1
	copy_dwords <edi + ecx*2>, <ebx + edx*2>, 1
	mov ebx, upper_half
	copy_dwords <edi + ecx*2 + 4>, <ebx + edx*2>, 1
	copy_dwords <edi + edx*2 + 4>, <ebx + ecx*2>, 1
	copy_dwords <esi + ecx*2 + 4>, <ebx + edx*2 + 4>, 1
	copy_dwords <esi + edx*2 + 4>, <ebx + ecx*2 + 4>, 1
	to_other_next
	jne pairs
	mov edx, upper_half
singles:
	add ebp, 4
	copy_single copy_dwords, 2, 4, 1, ebx, edx
	mov ecx, [ebp - 8]
	test ecx, ecx
	jne singles
	jmp done
few:
	copy_few copy_dwords, 2, 4, 1, edx
done:
	pop ebx
	restore_all
_copy_order_4	endp

	align 16
; Copies 8-byte elements in bit-reversed index order, skipping the table for lengths below 8.
; @asm 0x35f320
	to_other_dwords _copy_order_8, 4, 8, 2

	align 16
; Copies 16-byte elements in bit-reversed index order, skipping the table for lengths below 8.
; @asm 0x35f480
	to_other_dwords _copy_order_16, 8, 16, 4

; The coprocessor and MMX need no general register for the data: eax holds the destination's upper half.
; arguments, with four registers on the stack
source	textequ <[esp + 20]>
dest	textequ <[esp + 24]>
count_2	textequ <[esp + 28]>
table_2	textequ <[esp + 32]>

to_other_real_start macro scale, reach
	save_all
	mov edi, source
	mov ecx, count_2
	mov ebx, dest
	mov ebp, table_2
	lea esi, [edi + ecx*scale]
	lea eax, [ebx + ecx*scale]
	cmp ecx, 8
	jl reach few
	next_pair
	endm

pairs_and_singles macro copy, scale, item
	local pairs, singles
	test ecx, ecx
	je singles
	align 16
pairs:
	copy_pair copy, scale, item, , ebx, eax
	next_pair
	test ecx, ecx
	jne pairs
singles:
	copy_single copy, scale, item, , ebx, eax
	next_single
	jne singles
	endm

to_other_real macro name, copy, scale, item, reach
	public name
name	proc near
	to_other_real_start scale, <reach>
	pairs_and_singles copy, scale, item
	jmp done
few:
	copy_few copy, scale, item, , eax
done:
	restore_all
name	endp
	endm

	align 16
; Copies floats in bit-reversed index order, skipping the table for lengths below 8.
; @asm 0x35f6d0
	to_other_real _copy_order_float, copy_float, 2, 4, <near ptr>

	align 16
; Copies complex float pairs in bit-reversed index order, skipping the table for lengths below 8.
; @asm 0x35f790
	public _copy_order_complex
_copy_order_complex	proc near
	to_other_real_start 4
	test edi, 7
	jne not_at_8
	test ebx, 7
	jne not_at_8
	pairs_and_singles copy_mmx, 4, 8
	emms
	jmp done
not_at_8:
	pairs_and_singles copy_complex_float, 4, 8
	jmp done
few:
	copy_few copy_complex_float, 4, 8, , eax
done:
	restore_all
_copy_order_complex	endp

	align 16
; Copies doubles in bit-reversed index order, skipping the table for lengths below 8.
; @asm 0x35f990
	to_other_real _copy_order_double, copy_double, 4, 8, <near ptr>

	align 16
; Copies complex double pairs in bit-reversed index order, skipping the table for lengths below 8.
; @asm 0x35fa50
	to_other_real _copy_order_complex_double, copy_complex_double, 8, 16

_TEXT	ends
	end
