; Pieces of the radix-4 Fourier transforms of Intel's signal processing library (fft_radix4.asm, fft_radix4_split.asm).
;
; A radix-4 step puts four quarters of a block together: from each it takes an element and makes the four sums and differences of them. Inside a
; transform the numbers are in groups of 4: four real parts in one xmm register, four imaginary parts in another. The twiddle
; factors are complex numbers of magnitude 1, which turn the elements before they are put together. Their table (edx) has 96 bytes for
; each group: the factors of the third, the second and the fourth quarter of the block, real parts first. Forward and inverse transform
; differ where a value is multiplied by j, the imaginary unit, which turns it by a quarter of a circle: `add_j` and `sub_j` are addps and subps, or
; the reverse.

	extern _g_eighth_turns:oword	; cos and -sin of k/8 turns, k = 0..3
	extern _g_turn_forward:oword	; sign bit in the third number
	extern _g_turn_inverse:oword	; sign bit in the fourth number

forward	macro
add_j	textequ <addps>
sub_j	textequ <subps>
turn	textequ <_g_turn_forward>
	endm

inverse	macro
add_j	textequ <subps>
sub_j	textequ <addps>
turn	textequ <_g_turn_inverse>
	endm

; Makes a sum and a difference: a becomes a + b, and b becomes b - a, both from the values before. t is lost.
sum_difference macro a, b, t
	movaps t, a
	addps a, b
	subps b, t
	endm

; Does the same and stores both results.
store_sum_difference macro a, b, t, to_sum, to_difference
	movaps t, a
	addps a, b
	movaps [to_sum], a
	subps b, t
	movaps [to_difference], b
	endm

; Computes and stores one part, real or imaginary, of `a + j*b` and of `a - j*b`. `first` and `second` are add_j and sub_j, or the reverse.
store_turned macro a, b, t, first, second, to_first, to_second
	movaps t, a
	first a, b
	movaps [to_first], a
	second t, b
	movaps [to_second], t
	endm

; Does half a radix-4 step on two pairs of elements: x holds elements 0 and 1, y elements 2 and 3. x becomes the difference, with the sign of
; the multiplication by j, and y the sum.
half_step macro x, y, t
	movaps t, x
	subps x, y
	xorps x, turn
	addps y, t
	endm

; Sorts the two complex numbers in each register for the second half of the step, which adds and subtracts them: t gets the first of the sum
; and of the difference, `sum` the second ones, that of the difference with its two parts exchanged. This and the sign from half_step are the
; multiplication by j.
half_step_cross macro sum, difference, t
	movaps t, sum
	shufps sum, difference, 0beh
	movlhps t, difference
	endm

; Sorts the four complex numbers in a and b: the real parts go to a, the imaginary parts to im.
split_parts macro a, b, im
	movaps im, a
	shufps a, b, 88h
	shufps im, b, 0ddh
	endm

; Does the same with other registers: the real parts go to re, the imaginary parts to a.
split_parts_2 macro a, b, re
	movaps re, a
	shufps re, b, 88h
	shufps a, b, 0ddh
	endm

; Multiplies the group at from_re, from_im by the twiddle factors at edx + factor. Its real parts have to be in `re` already.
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

; Loads the real parts and does the same.
load_multiply_group macro re, im, from_re, from_im, factor
	movaps re, [from_re]
	multiply_group re, im, from_re, from_im, factor
	endm

; Multiplies the group in re, im by the factors at p: the real parts go to product, the imaginary parts to im.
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

; Has factors fetched into the cache, 32, 64 and 96 bytes ahead. edx points at the next group already, so the last line belongs to the one after
; it.
read_factors_ahead macro
	prefetcht0 byte ptr [edx + 32]
	prefetcht0 byte ptr [edx + 64]
	prefetcht0 byte ptr [edx + 96]
	endm

; Does a radix-4 step on four groups. The last three are multiplied by their twiddle factors already: the second is in xmm2 (real parts) and xmm3
; (imaginary parts), the third in xmm0 and xmm1, the fourth in xmm4 and xmm5. re and im: where the parts of the first are; distance: bytes from
; group to group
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

; Does the same at the end of the first step, with the second group in xmm6 and xmm3, the third in xmm0 and xmm1, the fourth in xmm2 and xmm5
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

; Does one radix-4 pass over ebx blocks at esi; the parts of a group are one after the other, 32 bytes. ebp: twiddle table. distance: bytes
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

; Does the next pass, on the vector `work`. eax: number of blocks of the pass before; with fewer than 4 the transform is finished
radix4_pass macro distance, steps, factors, ahead
	cmp eax, 4
	jl finish
	shr eax, 2
	mov ebx, eax
	mov esi, work
	align 16
	radix4_blocks distance, steps, factors, ahead
	endm

; The passes after the first step; radix4_blocks says what the numbers are. Each has four times as many groups in a quarter as the
; one before, and 96 bytes of factors for each group. The factors of all passes stand one after the other, but the first step on 16 elements
; uses the first 96 bytes. When the transform is done radix4_pass jumps to the label `finish`, which is after the passes.
passes_after_8 macro
	radix4_pass 64, 2, 0
	radix4_pass 256, 8, 192
	radix4_pass 1024, 32, 960
	endm

passes_after_16 macro
	radix4_pass 128, 4, 96
	radix4_pass 512, 16, 480
	radix4_pass 2048, 64, 2016, read_factors_ahead
	endm

; Does the first step on 8 elements: radix 4 on the even ones (sums in xmm1, differences in xmm0) and the odd ones (xmm4, xmm3), then radix 2
; with the eighth turns at `factors`. first_re .. second_im: where the two groups go. The last three are instructions of the loop that stand
; in between: before the factors are read, between multiplications and sums, and after the real parts are stored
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

; Copies ebx floats from esi, at a multiple of 16, to edi, at any address; ebx is a multiple of 4 and not 0.
copy_back macro
	local aligned, unaligned, copied
	test edi, 7
	jne unaligned
	align 16
aligned:
	movaps xmm0, [esi]
	movlps qword ptr [edi], xmm0
	movhps qword ptr [edi + 8], xmm0
	add esi, 16
	add edi, 16
	sub ebx, 4
	jg aligned
	jmp copied
	align 16
unaligned:
	movlps xmm0, qword ptr [esi + 4]
	movlps qword ptr [edi + 4], xmm0
	mov ecx, [esi]
	mov [edi], ecx
	mov ecx, [esi + 12]
	mov [edi + 12], ecx
	add esi, 16
	add edi, 16
	sub ebx, 4
	jg unaligned
copied:
	endm
