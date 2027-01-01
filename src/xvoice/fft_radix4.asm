; Intel's signal processing library: fast Fourier transforms of complex float vectors, radix 4, forward and inverse. Begin with
; cfft_ordered, which reads the elements of the source through the table of bit-reversed indexes (.._to), or with cfft_in_place, whose
; elements are already in bit-reversed order; the four functions are made from them at the end. The result is in natural order.
; The length is a power of two from 8 to 1024; nothing checks it, and a longer transform stays unfinished. Nothing is divided by the length.
;
; Hand-written assembly: seven general registers with ebp among them, all of xmm0 to xmm7 with the same roles in every pass, and the
; passes of one length after the other as copies that differ in distances only. The macros below are these copies.
; At the end `forward` and `inverse` set the signs, by the names add_j, sub_j and turn, for the two transforms that follow each of them.
;
; Inside the transform the numbers are in groups of 4: four real parts, then four imaginary parts, so a group takes 32 bytes.
; Lengths that are a power of 4 begin with a step of 16 elements (two passes in one), the others with one of 8 (radix 4, then radix 2);
; after it every pass makes the blocks four times longer.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	include ipps_fft.inc

; 16 elements, second half of the radix-4 step of the first two quarters: the first group goes to memory, the second stays in xmm4, xmm3
first_16_low macro dest
	half_step_cross xmm1, xmm0, xmm2
	sum_difference xmm1, xmm2, xmm0
	half_step_cross xmm4, xmm3, xmm5
	sum_difference xmm4, xmm5, xmm3
	movaps xmm0, xmm1
	shufps xmm1, xmm2, 88h
	movaps [dest], xmm1
	shufps xmm0, xmm2, 0ddh
	movaps [dest + 16], xmm0
	split_parts xmm4, xmm5, xmm3
	endm

; The same for the other two quarters, then a radix-4 step over the four groups.
first_16_high macro dest, factors, before
	half_step_cross xmm1, xmm2, xmm0
	half_step_cross xmm5, xmm6, xmm7
	sum_difference xmm1, xmm0, xmm2
	sum_difference xmm5, xmm7, xmm6
	split_parts_2 xmm1, xmm0, xmm2
	split_parts_2 xmm5, xmm7, xmm6
	before
	multiply_values xmm0, xmm2, xmm1, factors
	multiply_values xmm2, xmm6, xmm5, factors + 64
	multiply_values xmm6, xmm4, xmm3, factors + 32
	radix4_step_values dest, dest + 16, 32
	endm

; ---- the result ----

; Groups of 4 real and 4 imaginary parts become pairs again. esi: groups, edi: result, ebx: number of elements
interleave macro
	local aligned, unaligned
	test edi, 0fh
	jne unaligned
	align 16
aligned:
	movaps xmm0, [esi]
	movaps xmm2, [esi + 16]
	movaps xmm1, xmm0
	unpcklps xmm0, xmm2
	unpckhps xmm1, xmm2
	movaps xmm4, [esi + 32]
	movaps xmm6, [esi + 48]
	movaps [edi], xmm0
	movaps xmm5, xmm4
	unpcklps xmm4, xmm6
	movaps [edi + 16], xmm1
	unpckhps xmm5, xmm6
	movaps [edi + 32], xmm4
	movaps [edi + 48], xmm5
	add esi, 64
	add edi, 64
	sub ebx, 8
	jg aligned
	jmp done
	align 16
unaligned:
	movaps xmm0, [esi]
	movaps xmm2, [esi + 16]
	movaps xmm1, xmm0
	unpcklps xmm0, xmm2
	unpckhps xmm1, xmm2
	movaps xmm4, [esi + 32]
	movlps qword ptr [edi], xmm0
	movhps qword ptr [edi + 8], xmm0
	movaps xmm6, [esi + 48]
	movaps xmm5, xmm4
	unpcklps xmm4, xmm6
	movlps qword ptr [edi + 16], xmm1
	movhps qword ptr [edi + 24], xmm1
	unpckhps xmm5, xmm6
	movlps qword ptr [edi + 32], xmm4
	movhps qword ptr [edi + 40], xmm4
	movlps qword ptr [edi + 48], xmm5
	movhps qword ptr [edi + 56], xmm5
	add esi, 64
	add edi, 64
	sub ebx, 8
	jg unaligned
	endm

; ---- the transforms ----

save_all macro
	push ebx
	push esi
	push edi
	push ebp
	sub esp, 4
	endm

restore_all macro
	add esp, 4
	pop ebp
	pop edi
	pop esi
	pop ebx
	ret
	endm

; An element from each quarter of the source: x from the first two quarters (esi, edi), y from the others (ecx, edx). eax comes from the
; order table, twice the index of an element, so four times that is its place in bytes.
load_ordered macro x, y
	movlps x, qword ptr [esi + eax*4]
	movhps x, qword ptr [edi + eax*4]
	movlps y, qword ptr [ecx + eax*4]
	movhps y, qword ptr [edx + eax*4]
	endm

quarters_of_source macro
	mov ebx, order
	mov ebp, count
	mov esi, source
	lea edi, [esi + ebp*2]
	lea ecx, [edi + ebp*2]
	lea edx, [ecx + ebp*2]
	mov ebp, work
	mov eax, [ebx]
	align 16
	endm

; Transforms a vector whose elements are in natural order, and gives the result as pairs in natural order.
; void name(const complex *source, complex *dest, int count, const float *factors, const int *order, float *buffer)
; order: from fft_make_order_table; it begins with a 0 for the first element and ends with another 0. factors: from fft_make_pass_factors.
; Works in `dest`; in `buffer` (8 bytes for an element, at a multiple of 16) where dest is the source or is at no multiple of 16.
; The mask 0aaaaaaaah has the odd bits: it tells the powers of 4, whose only bit is an even one, from the other powers of two.
cfft_ordered macro name
	public name
name	proc near
source	textequ <[esp + 24]>
work	textequ <[esp + 28]>		;; dest, later where the work is done
count	textequ <[esp + 32]>
factors	textequ <[esp + 36]>
order	textequ <[esp + 40]>
buffer	textequ <[esp + 44]>
result	textequ <[esp]>
	save_all
	mov esi, source
	mov edi, work
	mov eax, count
	mov result, edi
	cmp esi, edi
	je use_buffer
	test edi, 0fh
	je power_of_4
use_buffer:                           ;; Shared input and output or an unaligned destination need a separate work buffer.
	mov edi, buffer
	mov work, edi
power_of_4:
	test eax, 0aaaaaaaah
	je by_16
	quarters_of_source
loop_8:                               ;; Gather groups of eight in table order until the next index is zero.
	load_ordered xmm0, xmm1
	mov eax, [ebx + 4]
	load_ordered xmm3, xmm4
	half_step xmm3, xmm4, xmm5
	half_step xmm0, xmm1, xmm2
	first_8 eax, ebp, ebp + 32, ebp + 16, ebp + 48, <lea eax, _g_eighth_turns>, <next_order>
	add ebp, 64
	cmp eax, 0
	jg loop_8
	mov ebp, factors
	mov eax, count
	shr eax, 3
	passes_after_8
	jmp finish

by_16:
	quarters_of_source
loop_16:                              ;; A power of four takes sixteen inputs at a time for two radix-4 passes.
	load_ordered xmm0, xmm1
	mov eax, [ebx + 4]
	load_ordered xmm3, xmm4
	half_step xmm0, xmm1, xmm2
	half_step xmm3, xmm4, xmm5
	first_16_low ebp
	mov eax, [ebx + 8]
	load_ordered xmm2, xmm1
	mov eax, [ebx + 12]
	load_ordered xmm6, xmm5
	half_step xmm2, xmm1, xmm0
	half_step xmm6, xmm5, xmm7
	first_16_high ebp, eax, <mov eax, factors>
	add ebp, 128
	mov eax, [ebx + 16]
	add ebx, 16
	cmp eax, 0
	jg loop_16
	mov ebp, factors
	mov eax, count
	shr eax, 4
	passes_after_16

finish:                               ;; Interleave the real and imaginary parts in the destination.
	mov ebx, count
	mov esi, work
	mov edi, result
	interleave
done:
	restore_all
name	endp
	endm

next_order macro
	mov eax, [ebx + 8]
	add ebx, 8
	endm

; Four neighbors of the source, whose order is bit-reversed already: x gets the first and the third, which are elements 0 and 1 for half_step, y the
; second and the fourth, elements 2 and 3.
load_straight macro x, y, from
	movlps x, qword ptr [esi + from]
	movhps x, qword ptr [esi + from + 16]
	movlps y, qword ptr [esi + from + 8]
	movhps y, qword ptr [esi + from + 24]
	endm

; Transforms a vector of pairs in bit-reversed order; the result is in the same place in natural order.
; void name(complex *vector, int count, const float *factors, float *buffer, int interleaved)
; Works in `buffer` (as above) where the vector is at no multiple of 16, and copies the result back. interleaved 1: the result is in
; pairs, otherwise it stays in groups of 4 real and 4 imaginary parts, for the next step of a longer transform.
cfft_in_place macro name
	public name
name	proc near
vector	textequ <[esp + 24]>
count	textequ <[esp + 28]>
factors	textequ <[esp + 32]>
buffer	textequ <[esp + 36]>
interleaved textequ <[esp + 40]>
work	textequ <[esp]>
	save_all
	mov esi, vector
	mov eax, count
	mov ebp, factors
	mov work, esi
	test esi, 0fh
	je power_of_4
	mov esi, buffer
	mov work, esi
power_of_4:
	test eax, 0aaaaaaaah
	je by_16
	shr eax, 3
	mov ebx, eax
	lea edx, _g_eighth_turns
	mov esi, vector
	mov edi, work
	align 16
loop_8:                               ;; Start with groups of eight when the number of radix-2 stages is odd.
	load_straight xmm3, xmm4, 32
	half_step xmm3, xmm4, xmm5
	load_straight xmm0, xmm1, 0
	half_step xmm0, xmm1, xmm2
	first_8 edx, edi, edi + 32, edi + 16, edi + 48, <add esi, 64>
	add edi, 64
	dec ebx
	jg loop_8
	passes_after_8
	jmp finish

by_16:
	shr eax, 4
	mov ebx, eax
	lea edx, [ebp]
	mov esi, vector
	mov edi, work
	align 16
loop_16:                              ;; A power of four starts with two radix-4 passes on each group of sixteen.
	load_straight xmm0, xmm1, 0
	half_step xmm0, xmm1, xmm2
	load_straight xmm3, xmm4, 32
	half_step xmm3, xmm4, xmm5
	first_16_low edi
	load_straight xmm2, xmm1, 64
	half_step xmm2, xmm1, xmm0
	load_straight xmm6, xmm5, 96
	half_step xmm6, xmm5, xmm7
	first_16_high edi, edx
	add esi, 128
	add edi, 128
	dec ebx
	jg loop_16
	passes_after_16

finish:                               ;; The caller chooses between grouped components and interleaved pairs.
	mov ebx, interleaved
	cmp ebx, 1
	je pairs
	;; the groups stay; only from the buffer they have to go back
	mov esi, work
	mov edi, vector
	cmp edi, esi
	je done
	mov eax, count
	shl eax, 1
	mov ebx, eax
	mov esi, work
	mov edi, vector
	copy_back
	jmp done
pairs:
	mov ebx, count
	mov esi, work
	mov edi, vector
	interleave
done:
	restore_all
name	endp
	endm

_TEXT	segment para public 'CODE'

; Transforms a vector forward, through the order table. `dest` may be the source.
; @asm 0x35fba0
	forward
	cfft_ordered _fft_radix4_forward_to

	align 16
; Computes an unscaled forward FFT of complex pairs in place from bit-reversed input.
; @asm 0x360710
	cfft_in_place _fft_radix4_forward

	align 16
; Transforms a vector back, through the order table. `dest` may be the source.
; @asm 0x3612c0
	inverse
	cfft_ordered _fft_radix4_inverse_to

	align 16
; Computes an unscaled inverse FFT of complex pairs in place from bit-reversed input.
; @asm 0x361e30
	cfft_in_place _fft_radix4_inverse

_TEXT	ends
	end
