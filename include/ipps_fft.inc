; Pieces of the radix-4 Fourier transforms of Intel's signal processing library (src/xvoice/35fba0.asm, 3629e0.asm).
;
; Inside a transform the numbers stand in groups of 4: four real parts in one xmm register, four imaginary parts in another. The twiddle
; table (edx) has 96 bytes for each group: the factors of the third, the second and the fourth quarter of the block, real parts first.
; Forward and inverse transform differ where a value is multiplied by j: `add_j` and `sub_j` are addps and subps, or the reverse.

	extern _eighth_turns_465340:oword	; cos and -sin of k/8 turns, k = 0..3
	extern _turn_forward_465360:oword	; sign bit in the third number
	extern _turn_inverse_465370:oword	; sign bit in the fourth number

forward	macro
add_j	textequ <addps>
sub_j	textequ <subps>
turn	textequ <_turn_forward_465360>
	endm

inverse	macro
add_j	textequ <subps>
sub_j	textequ <addps>
turn	textequ <_turn_inverse_465370>
	endm

; a = a + b, b = b - a
sum_difference macro a, b, t
	movaps t, a
	addps a, b
	subps b, t
	endm

; the same, with both results stored
store_sum_difference macro a, b, t, to_sum, to_difference
	movaps t, a
	addps a, b
	movaps [to_sum], a
	subps b, t
	movaps [to_difference], b
	endm

; one part of `a + j*b` and `a - j*b`. first and second: add_j and sub_j, or the reverse
store_turned macro a, b, t, first, second, to_first, to_second
	movaps t, a
	first a, b
	movaps [to_first], a
	second t, b
	movaps [to_second], t
	endm

; two pairs of elements: x holds elements 0 and 1, y elements 2 and 3 of a radix-4 step; x becomes the difference, with the sign of the
; multiplication by j, y the sum
half_step macro x, y, t
	movaps t, x
	subps x, y
	xorps x, turn
	addps y, t
	endm

; brings together what the second half of the step adds
half_step_cross macro sum, difference, t
	movaps t, sum
	shufps sum, difference, 0beh
	movlhps t, difference
	endm

; four complex numbers in a, b: real parts to a, imaginary parts to im
split_parts macro a, b, im
	movaps im, a
	shufps a, b, 88h
	shufps im, b, 0ddh
	endm

; the same: real parts to re, imaginary parts to a
split_parts_2 macro a, b, re
	movaps re, a
	shufps re, b, 88h
	shufps a, b, 0ddh
	endm

; the group at from_re, from_im times the twiddle factors at edx + factor; the real parts are in `re` already
multiply_group macro re, im, from_re, from_im, factor
	movaps im, [edx + factor]
	mulps re, im
	movaps xmm6, [from_im]
	mulps im, xmm6
	movaps xmm7, [edx + factor + 16]
	mulps xmm6, xmm7
	mulps xmm7, [from_re]
	sub_j re, xmm6
	add_j im, xmm7
	endm

; the same from memory
load_multiply_group macro re, im, from_re, from_im, factor
	movaps re, [from_re]
	multiply_group re, im, from_re, from_im, factor
	endm

; the group in re, im times the factors at p: real parts to product, imaginary parts to im
multiply_values macro product, re, im, p
	movaps product, [p]
	mulps product, re
	movaps xmm7, [p + 16]
	mulps re, xmm7
	mulps xmm7, im
	mulps im, [p]
	sub_j product, xmm7
	add_j im, re
	endm

read_factors_ahead macro
	prefetcht0 byte ptr [edx + 32]
	prefetcht0 byte ptr [edx + 64]
	prefetcht0 byte ptr [edx + 96]
	endm

; A radix-4 step on four groups. Multiplied already: the second in xmm2 (real parts) and xmm3, the third in xmm0 and xmm1, the fourth in xmm4
; and xmm5. re and im: where the parts of the first stand; distance: bytes from group to group
radix4_step macro re, im, distance
	sum_difference xmm4, xmm0, xmm6
	sum_difference xmm5, xmm1, xmm7
	movaps xmm6, [re]
	sum_difference xmm2, xmm6, xmm7
	store_sum_difference xmm4, xmm2, xmm7, re, re + 2*distance
	movaps xmm4, [im]
	subps xmm4, xmm3
	addps xmm3, [im]
	store_sum_difference xmm5, xmm3, xmm7, im, im + 2*distance
	store_turned xmm6, xmm1, xmm7, add_j, sub_j, re + distance, re + 3*distance
	store_turned xmm4, xmm0, xmm5, sub_j, add_j, im + distance, im + 3*distance
	endm

; The same at the end of the first step, with the second group in xmm6 and xmm3, the third in xmm0 and xmm1, the fourth in xmm2 and xmm5
radix4_step_values macro re, im, distance
	sum_difference xmm2, xmm0, xmm7
	sum_difference xmm5, xmm1, xmm7
	movaps xmm4, [re]
	subps xmm4, xmm6
	addps xmm6, [re]
	store_sum_difference xmm2, xmm6, xmm7, re, re + 2*distance
	movaps xmm2, [im]
	subps xmm2, xmm3
	addps xmm3, [im]
	store_sum_difference xmm5, xmm3, xmm7, im, im + 2*distance
	store_turned xmm4, xmm1, xmm7, add_j, sub_j, re + distance, re + 3*distance
	store_turned xmm2, xmm0, xmm7, sub_j, add_j, im + distance, im + 3*distance
	endm

; One radix-4 pass over ebx blocks at esi; the parts of a group stand one behind the other, 32 bytes. ebp: twiddle table. distance: bytes
; between the quarters of a block, steps: groups in a quarter, factors: offset of the pass in the table, ahead: read_factors_ahead for
; the longest
radix4_blocks macro distance, steps, factors, ahead
	local block, group
block:
	lea edx, [ebp + factors]
	mov ecx, steps
	align 16
group:
	load_multiply_group xmm0, xmm1, esi + 2*distance, esi + 2*distance + 16, 0
	load_multiply_group xmm4, xmm5, esi + 3*distance, esi + 3*distance + 16, 64
	load_multiply_group xmm2, xmm3, esi + distance, esi + distance + 16, 32
	add edx, 96
	ahead
	radix4_step esi, esi + 16, distance
	add esi, 32
	dec ecx
	jg group
	add esi, 3*distance
	dec ebx
	jg block
	endm

; The next pass, on the vector `work`. eax: number of blocks of the pass before; with fewer than 4 the transform is finished
radix4_pass macro distance, steps, factors, ahead
	cmp eax, 4
	jl finish
	shr eax, 2
	mov ebx, eax
	mov esi, work
	align 16
	radix4_blocks distance, steps, factors, ahead
	endm

; First step of 8 elements: radix 4 on the even ones (sums in xmm1, differences in xmm0) and the odd ones (xmm4, xmm3), then radix 2 with the
; eighth turns at `factors`. first_re .. second_im: where the two groups go; the others are instructions of the loop that stand inside
first_8	macro factors, first_re, second_re, first_im, second_im, before, between, after_re
	half_step_cross xmm4, xmm3, xmm5
	half_step_cross xmm1, xmm0, xmm2
	sum_difference xmm4, xmm5, xmm3
	sum_difference xmm1, xmm2, xmm0
	split_parts xmm4, xmm5, xmm3
	split_parts xmm1, xmm2, xmm0
	before
	movaps xmm2, [factors]
	mulps xmm2, xmm4
	movaps xmm5, [factors + 16]
	mulps xmm5, xmm3
	mulps xmm4, [factors + 16]
	mulps xmm3, [factors]
	sub_j xmm2, xmm5
	add_j xmm3, xmm4
	between
	movaps xmm4, xmm1
	addps xmm4, xmm2
	movaps [first_re], xmm4
	subps xmm1, xmm2
	movaps [second_re], xmm1
	after_re
	movaps xmm4, xmm0
	addps xmm4, xmm3
	movaps [first_im], xmm4
	subps xmm0, xmm3
	movaps [second_im], xmm0
	endm
