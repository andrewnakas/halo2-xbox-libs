; Intel's signal processing library: the transforms of fft_radix4.asm for a complex vector in two arrays, real and imaginary parts apart.
; Begin with split_fft_ordered (.._to) or split_fft_in_place; the four functions are made from them at the end.
; Hand-written assembly for the same reasons. The ordered transforms use passes from include/ipps_fft.inc. The others use split_pass here.
;
; The ordered ones (.._to) read the source through the table of bit-reversed indexes, work in the buffer in groups of 4 real and 4 imaginary
; parts and take these apart at the end. The others work in the two arrays themselves, or in the buffer if one of them is at no multiple
; of 16; a pass then has two moving pointers. Their source is in bit-reversed order.
; The length is a power of two from 8 to 1024, the result is in natural order, and nothing is divided by the length. The buffer has 8 bytes
; for an element and is at a multiple of 16.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	include ipps_fft.inc

	extern _g_turn_pairs:oword	; sign bits in the first and the third number

	include ipps_registers.inc

; ---- in order, through the table ----

; Two elements that follow each other, real and imaginary parts woven: at offset from the pointers in ecx and eax.
load_two macro x, at
	movlps x, qword ptr [ecx + at]
	movlps xmm7, qword ptr [eax + at]
	unpcklps x, xmm7
	endm

; Transforms a vector whose elements are in natural order.
; void name(const float *re, const float *im, float *dest_re, float *dest_im, int count, const float *factors, const int *order,
;           float *buffer)
; order and factors as in fft_radix4.asm. The first loop does two radix-4 steps at a time, on elements k and k + 1 of each quarter of the
; source. It takes only the entries of the table with an even index. The lowest bit of an index is the highest one of its reverse, so these
; reversed indexes are all those of the first half of a quarter; and because an entry is twice a reversed index, they give each even k of the
; quarter once. In the same way the results of k + 1 lie half the vector after those of k.
; For a power of 4, whose one bit is at an even place (`test eax, 0aaaaaaaah` gives 0), all other passes are radix 4, otherwise a pass of
; radix 2 comes first.
split_fft_ordered macro name
	public name
name	proc near
re	textequ <[esp + 20]>
im	textequ <[esp + 24]>
dest_re	textequ <[esp + 28]>
dest_im	textequ <[esp + 32]>
count	textequ <[esp + 36]>
factors	textequ <[esp + 40]>
order	textequ <[esp + 44]>
work	textequ <[esp + 48]>
	save_all
	mov ebx, order
	mov ebp, count
	mov esi, re
	mov edi, im
	mov edx, work
	mov eax, [ebx]
	align 16
loop_two:                             ;; Take two neighbors from each quarter until the order table returns to zero.
	lea ecx, [esi + eax*4]
	lea eax, [edi + eax*4]
	load_two xmm0, 0
	load_two xmm3, ebp*2
	lea ecx, [ecx + ebp]
	lea eax, [eax + ebp]
	load_two xmm1, 0
	load_two xmm4, ebp*2
	mov eax, [ebx + 8]
	add ebx, 8
	movaps xmm2, xmm0
	addps xmm0, xmm3
	subps xmm2, xmm3
	shufps xmm2, xmm2, 0b1h
	movaps xmm5, xmm1
	addps xmm1, xmm4
	subps xmm5, xmm4
	xorps xmm5, _g_turn_pairs
	movaps xmm3, xmm0
	addps xmm0, xmm1
	subps xmm3, xmm1
	movaps xmm6, xmm2
	add_j xmm2, xmm5
	sub_j xmm6, xmm5
	;; from pairs to groups of 4, and the two transforms apart: that of k goes to edx, that of k + 1 half the vector further on
	movaps xmm1, xmm0
	movlhps xmm0, xmm2
	movhlps xmm2, xmm1
	movaps xmm4, xmm3
	movlhps xmm3, xmm6
	movhlps xmm6, xmm4
	movaps xmm1, xmm0
	shufps xmm0, xmm3, 0cch
	movaps [edx], xmm0
	shufps xmm1, xmm3, 99h
	movaps [edx + 16], xmm1
	movaps xmm4, xmm2
	shufps xmm2, xmm6, 0cch
	movaps [edx + ebp*4], xmm2
	shufps xmm4, xmm6, 99h
	movaps [edx + ebp*4 + 16], xmm4
	add edx, 32
	cmp eax, 0
	jg loop_two

	mov ebp, factors
	mov eax, count
	test eax, 0aaaaaaaah
	je power_of_4
	shr eax, 3
	mov ebx, eax
	lea edx, _g_eighth_turns
	mov esi, work
	align 16
loop_radix2:                          ;; Join pairs of four-point results before the remaining radix-4 passes.
	movaps xmm2, [edx]
	movaps xmm4, [esi + 32]
	mulps xmm2, xmm4
	movaps xmm5, [edx + 16]
	movaps xmm3, [esi + 48]
	mulps xmm5, xmm3
	mulps xmm4, [edx + 16]
	mulps xmm3, [edx]
	sub_j xmm2, xmm5
	add_j xmm3, xmm4
	movaps xmm1, [esi]
	subps xmm1, xmm2
	addps xmm2, [esi]
	movaps xmm0, [esi + 16]
	subps xmm0, xmm3
	addps xmm3, [esi + 16]
	movaps [esi], xmm2
	movaps [esi + 16], xmm3
	movaps [esi + 32], xmm1
	movaps [esi + 48], xmm0
	add esi, 64
	dec ebx
	jg loop_radix2
	passes_after_8
	jmp finish

power_of_4:                           ;; A power of four can go straight to the next radix-4 pass.
	shr eax, 4
	mov ebx, eax
	mov esi, work
	align 16
	radix4_blocks 32, 1, 0
	passes_after_16

finish:                               ;; Separate the real and imaginary arrays, choosing stores that suit both addresses.
	mov ebx, count
	mov esi, dest_re
	mov edi, dest_im
	mov edx, work
	test esi, 0fh
	jne unaligned
	test edi, 0fh
	jne unaligned
	align 16
loop_aligned:
	movaps xmm0, [edx]
	movaps xmm1, [edx + 16]
	movaps [esi], xmm0
	movaps [edi], xmm1
	movaps xmm2, [edx + 32]
	movaps xmm3, [edx + 48]
	movaps [esi + 16], xmm2
	movaps [edi + 16], xmm3
	add esi, 32
	add edi, 32
	add edx, 64
	sub ebx, 8
	jg loop_aligned
	jmp done
	align 16
unaligned:
	movaps xmm0, [edx]
	movaps xmm1, [edx + 16]
	movlps qword ptr [esi], xmm0
	movhps qword ptr [esi + 8], xmm0
	movlps qword ptr [edi], xmm1
	movhps qword ptr [edi + 8], xmm1
	movaps xmm2, [edx + 32]
	movaps xmm3, [edx + 48]
	movlps qword ptr [esi + 16], xmm2
	movhps qword ptr [esi + 24], xmm2
	movlps qword ptr [edi + 16], xmm3
	movhps qword ptr [edi + 24], xmm3
	add esi, 32
	add edi, 32
	add edx, 64
	sub ebx, 8
	jg unaligned
done:
	restore_all
name	endp
	endm

; ---- in place ----

; Four elements from offset `at` of both arrays: x gets real and imaginary parts of the first and the third, y of the second and the fourth.
; early: 1 to make the copy in y two instructions earlier.
load_four macro x, y, t, at, early
	movlps x, qword ptr [esi + at]
	movhps x, qword ptr [edi + at]
	if early
	movaps y, x
	endif
	movlps t, qword ptr [esi + at + 8]
	movhps t, qword ptr [edi + at + 8]
	if early eq 0
	movaps y, x
	endif
	shufps x, t, 88h
	shufps y, t, 0ddh
	endm

; Does the same as multiply_values with the subtraction one place earlier.
multiply_values_early_sub macro product, re, im, p
	movaps product, [p]
	mulps product, re
	movaps xmm7, [p + 16]
	mulps re, xmm7
	mulps xmm7, im
	sub_j product, xmm7
	mulps im, [p]
	add_j im, re
	endm

; Does the same as radix4_pass on two arrays, esi and edi. The real parts of the third quarter are loaded at the end of the loop for the next turn.
split_pass macro distance, steps, factors, ahead
	local block, group
	cmp eax, 4
	jl finish
	shr eax, 2
	mov ebx, eax
	mov esi, work_re
	mov edi, work_im
	align 16
block:
	lea edx, [ebp + factors]
	mov ecx, steps
	movaps xmm0, [esi + 2*distance]
	nop
	align 16
group:
	multiply_group xmm0, xmm1, esi + 2*distance, edi + 2*distance, 0
	load_multiply_group xmm4, xmm5, esi + 3*distance, edi + 3*distance, 64
	load_multiply_group xmm2, xmm3, esi + distance, edi + distance, 32
	add edx, 96
	ahead
	radix4_step esi, edi, distance
	add esi, 16
	add edi, 16
	movaps xmm0, [esi + 2*distance]
	dec ecx
	jg group
	add esi, 3*distance
	add edi, 3*distance
	dec ebx
	jg block
	endm

; Transforms a vector in bit-reversed order; the result is in the same arrays in natural order.
; void name(float *re, float *im, int count, const float *factors, float *buffer)
; If one of the arrays is at no multiple of 16, both halves of the buffer take their place, and at the end the result is copied back.
; The first loop does two passes at once: 8 elements (radix 4, then 2), or 16 for a power of 4. There ebp points to where the imaginary
; parts go; after it, ebp holds the factors.
split_fft_in_place macro name
	public name
name	proc near
work_re	textequ <[esp]>
work_im	textequ <[esp + 4]>
re	textequ <[esp + 28]>
im	textequ <[esp + 32]>
count	textequ <[esp + 36]>
factors	textequ <[esp + 40]>
buffer	textequ <[esp + 44]>
	save_all
	sub esp, 8
	mov eax, count
	mov ebp, factors
	mov esi, re
	mov work_re, esi
	mov edi, im
	mov work_im, edi
	test esi, 0fh
	jne use_buffer
	test edi, 0fh
	je in_place
use_buffer:                           ;; An unaligned array sends both parts of the transform through the buffer.
	mov esi, buffer
	mov work_re, esi
	lea esi, [esi + eax*4]
	mov work_im, esi
in_place:
	test eax, 0aaaaaaaah
	je by_16
	shr eax, 3
	mov ebx, eax
	lea edx, _g_eighth_turns
	mov esi, re
	mov edi, im
	mov ecx, work_re
	mov ebp, work_im
	align 16
loop_8:                               ;; Combine the first two passes in groups of eight.
	load_four xmm3, xmm4, xmm5, 16, 0
	half_step xmm3, xmm4, xmm5
	load_four xmm0, xmm1, xmm2, 0, 0
	half_step xmm0, xmm1, xmm2
	first_8 edx, ecx, ecx + 16, ebp, ebp + 16, <next_8>, , <add ecx, 32>
	add ebp, 32
	dec ebx
	jg loop_8
	mov ebp, factors
	split_pass 32, 2, 0
	split_pass 128, 8, 192
	split_pass 512, 32, 960
	jmp finish

by_16:                                ;; A power of four starts with two radix-4 passes over each group of sixteen.
	shr eax, 4
	mov ebx, eax
	lea edx, [ebp]
	mov esi, re
	mov edi, im
	mov ecx, work_re
	mov ebp, work_im
	align 16
loop_16:
	load_four xmm0, xmm1, xmm2, 0, 1
	half_step xmm0, xmm1, xmm2
	load_four xmm3, xmm4, xmm5, 16, 1
	half_step xmm3, xmm4, xmm5
	half_step_cross xmm1, xmm0, xmm2
	half_step_cross xmm4, xmm3, xmm5
	sum_difference xmm1, xmm2, xmm0
	sum_difference xmm4, xmm5, xmm3
	movaps xmm0, xmm1
	shufps xmm1, xmm2, 88h
	movaps [ecx], xmm1
	shufps xmm0, xmm2, 0ddh
	movaps [ebp], xmm0
	split_parts xmm4, xmm5, xmm3
	load_four xmm2, xmm1, xmm7, 32, 1
	half_step xmm2, xmm1, xmm0
	load_four xmm6, xmm5, xmm7, 48, 1
	half_step xmm6, xmm5, xmm7
	half_step_cross xmm1, xmm2, xmm0
	half_step_cross xmm5, xmm6, xmm7
	sum_difference xmm1, xmm0, xmm2
	sum_difference xmm5, xmm7, xmm6
	split_parts_2 xmm1, xmm0, xmm2
	split_parts_2 xmm5, xmm7, xmm6
	multiply_values xmm0, xmm2, xmm1, edx
	multiply_values_early_sub xmm2, xmm6, xmm5, edx + 64
	multiply_values_early_sub xmm6, xmm4, xmm3, edx + 32
	radix4_step_values ecx, ebp, 16
	add esi, 64
	add edi, 64
	add ecx, 64
	add ebp, 64
	dec ebx
	jg loop_16
	mov ebp, factors
	split_pass 64, 4, 96
	split_pass 256, 16, 480
	split_pass 1024, 64, 2016, read_factors_ahead

finish:                               ;; Copy back both arrays only when the transform used the buffer.
	mov esi, work_re
	mov edi, re
	cmp edi, esi
	je done
	mov ebx, count
	mov esi, work_re
	mov edi, re
	copy_back
	mov ebx, count
	mov esi, work_im
	mov edi, im
	copy_back
done:
	add esp, 8
	restore_all
name	endp
	endm

next_8	macro
	add esi, 32
	add edi, 32
	endm

_TEXT	segment para public 'CODE'

	forward
; Computes an unscaled forward FFT of separate real and imaginary arrays through the index table.
; @asm 0x3629e0
	split_fft_ordered _fft_split_radix4_forward_to

	align 16
; Computes an unscaled forward FFT of separate real and imaginary arrays in place from bit-reversed input.
; @asm 0x363450
	split_fft_in_place _fft_split_radix4_forward

	inverse
	align 16
; Computes an unscaled inverse FFT of separate real and imaginary arrays through the index table.
; @asm 0x364070
	split_fft_ordered _fft_split_radix4_inverse_to

	align 16
; Computes an unscaled inverse FFT of separate real and imaginary arrays in place from bit-reversed input.
; @asm 0x364ae0
	split_fft_in_place _fft_split_radix4_inverse

_TEXT	ends
	end
