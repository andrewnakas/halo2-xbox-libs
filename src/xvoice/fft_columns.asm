; Intel's signal processing library: the parts of the Fourier transform of a long vector, which is seen as a matrix with `count` rows of
; `stride` elements. fft_columns_to_rows cuts out four columns at a time, multiplies them by the twiddle factors (complex numbers of
; magnitude 1, which turn each element by an angle of its own) and writes them as rows of a buffer, there as pairs of a real and an
; imaginary part. The caller in fft_tables.asm transforms these rows, which leaves them in groups of 4 (see below), and
; fft_rows_to_columns puts them back.
; fft_.._join_halves is the last radix-2 step. The first half of its vector is the transform of the elements with an even index, the second half
; that of the elements with an odd one, which is turned first; then the sums go to the first half, the differences to the second.
; Hand-written assembly: seven general registers, the same loop written out for aligned and unaligned vectors and for both directions,
; MASM's own filler. fft_rows_to_columns can write groups of 4 real and 4 imaginary parts or pairs. fft_split_.. uses two arrays.
; `count` is a multiple of 4, for the joining steps of 16, and is not checked; factors and buffer are at multiples of 16.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	include ipps_registers.inc

; Four complex numbers at from_re, from_im times the factors: re = f*v - g*w, im = f*w + g*v with f, g at factor_re, factor_im and v, w the
; parts of the vector. minus, plus: subps and addps, or the reverse for the conjugate factor. load: movaps or movups for the vector
multiply_4 macro re, v, g, im, factor_re, factor_im, from_re, from_im, load, minus, plus
	movaps re, [factor_re]
	load v, [from_re]
	mulps re, v
	movaps g, [factor_im]
	mulps v, g
	load im, [from_im]
	mulps g, im
	mulps im, [factor_re]
	minus re, g
	plus im, v
	endm

; ---- four columns to rows ----

; Weaves real parts (re) and imaginary parts (im) into pairs: numbers 0 and 1 go to re, 2 and 3 to high.
weave	macro re, im, high
	movaps high, re
	unpcklps re, im
	unpckhps high, im
	endm

; Two rows of four numbers (xmm0, xmm2 and xmm4, xmm6) become two columns of the result: edi, edi + eax, edx, edx + eax are its rows.
store_columns macro at
	movlps qword ptr [edi + at], xmm0
	movlps qword ptr [edi + at + 8], xmm4
	movhps qword ptr [edi + eax + at], xmm0
	movhps qword ptr [edi + eax + at + 8], xmm4
	movlps qword ptr [edx + at], xmm2
	movlps qword ptr [edx + at + 8], xmm6
	movhps qword ptr [edx + eax + at], xmm2
	movhps qword ptr [edx + eax + at + 8], xmm6
	endm

; Two rows of the source at esi, with the factors at ebx + at.
two_rows macro at, load, minus, plus
	multiply_4 xmm0, xmm1, xmm2, xmm3, ebx + at, ebx + at + 16, esi, esi + 16, load, minus, plus
	multiply_4 xmm4, xmm5, xmm6, xmm7, ebx + at + 32, ebx + at + 48, esi + ebp, esi + ebp + 16, load, minus, plus
	lea esi, [esi + ebp*2]
	prefetchnta byte ptr [esi + ebp]
	prefetchnta byte ptr [esi + ebp*2]
	prefetchnta byte ptr [ebx + at + 128]
	prefetchnta byte ptr [ebx + at + 160]
	weave xmm0, xmm3, xmm2
	weave xmm4, xmm7, xmm6
	store_columns at/4
	endm

merge_loop macro load, minus, plus
	local rows
rows:
	two_rows 0, load, minus, plus
	two_rows 64, load, minus, plus
	add ebx, 128
	add edi, 32
	add edx, 32
	sub ecx, 4
	jg rows
	endm

; The same with real parts at esi, imaginary parts at ecx.
two_rows_apart macro at, load, minus, plus
	multiply_4 xmm0, xmm1, xmm2, xmm3, ebx + at, ebx + at + 16, esi, ecx, load, minus, plus
	multiply_4 xmm4, xmm5, xmm6, xmm7, ebx + at + 32, ebx + at + 48, esi + ebp, ecx + ebp, load, minus, plus
	lea esi, [esi + ebp*2]
	lea ecx, [ecx + ebp*2]
	prefetchnta byte ptr [ebx + at + 128]
	prefetchnta byte ptr [ebx + at + 160]
	prefetchnta byte ptr [esi + ebp]
	prefetchnta byte ptr [ecx + ebp]
	weave xmm0, xmm3, xmm2
	weave xmm4, xmm7, xmm6
	store_columns at/4
	prefetchnta byte ptr [esi + ebp*2]
	prefetchnta byte ptr [ecx + ebp*2]
	endm

merge_loop_apart macro load, minus, plus
	local rows
rows:
	two_rows_apart 0, load, minus, plus
	two_rows_apart 64, load, minus, plus
	add ebx, 128
	add edi, 32
	add edx, 32
	sub dword ptr count, 4
	jg rows
	endm

_TEXT	segment para public 'CODE'

; Cuts four columns out of the matrix, multiplies them by the factors and writes them as four rows, one after the other, as pairs, `count`
; elements each.
; `factors` has for each row four real parts, then four imaginary parts. Direction 1 is forward, otherwise the factors are conjugated.
; void fft_columns_to_rows(const float *source, complex *dest, const float *factors, int direction, int stride, int count)
; @asm 0x36a180
	public _fft_columns_to_rows
_fft_columns_to_rows	proc near
source	textequ <[esp + 20]>
dest	textequ <[esp + 24]>
factors	textequ <[esp + 28]>
direction textequ <[esp + 32]>
stride	textequ <[esp + 36]>
count	textequ <[esp + 40]>
	save_all
	mov esi, source
	mov edi, dest
	mov eax, count
	shl eax, 3
	lea edx, [edi + eax*2]
	mov ebp, stride
	shl ebp, 3
	mov ecx, count
	mov ebx, direction
	cmp ebx, 1
	mov ebx, factors
	jne inverse
	test esi, 0fh
	jne forward_unaligned
	align 16
	merge_loop movaps, subps, addps
	jmp done
	align 16
forward_unaligned:
	merge_loop movups, subps, addps
	jmp done
inverse:
	test esi, 0fh
	jne inverse_unaligned
	align 16
	merge_loop movaps, addps, subps
	jmp done
	align 16
inverse_unaligned:
	merge_loop movups, addps, subps
done:
	restore_all
_fft_columns_to_rows	endp

	align 16
; Multiplies four split columns by complex factors and writes four rows of pairs, conjugating the factors for an inverse FFT.
; void fft_split_columns_to_rows(const float *re, const float *im, complex *dest, const float *factors, int direction, int stride, int count)
; @asm 0x36a700
	public _fft_split_columns_to_rows
_fft_split_columns_to_rows	proc near
re	textequ <[esp + 20]>
im	textequ <[esp + 24]>
dest	textequ <[esp + 28]>
factors	textequ <[esp + 32]>
direction textequ <[esp + 36]>
stride	textequ <[esp + 40]>
count	textequ <[esp + 44]>
	save_all
	mov esi, re
	mov ecx, im
	mov edi, dest
	mov eax, count
	shl eax, 3
	lea edx, [edi + eax*2]
	mov ebp, stride
	shl ebp, 2
	mov ebx, direction
	cmp ebx, 1
	mov ebx, factors
	jne inverse
	test esi, 0fh
	jne forward_unaligned
	test ecx, 0fh
	jne forward_unaligned
	align 16
	merge_loop_apart movaps, subps, addps
	jmp done
	align 16
forward_unaligned:
	merge_loop_apart movups, subps, addps
	jmp done
inverse:
	test esi, 0fh
	jne inverse_unaligned
	test ecx, 0fh
	jne inverse_unaligned
	align 16
	merge_loop_apart movaps, addps, subps
	jmp done
	align 16
inverse_unaligned:
	merge_loop_apart movups, addps, subps
done:
	restore_all
_fft_split_columns_to_rows	endp

; ---- rows back to columns ----

; Two floats from each of two places, woven: first, second, first, second.
load_woven macro x, t, first, second
	movlps x, qword ptr [first]
	movlps t, qword ptr [second]
	unpcklps x, t
	endm

; Four rows (edi, edi + eax, edx, edx + eax) give two rows of the result, as pairs.
load_pairs macro at
	load_woven xmm0, xmm1, edi + at, edi + at + 16
	load_woven xmm2, xmm3, edi + eax + at, edi + eax + at + 16
	load_woven xmm4, xmm5, edx + at, edx + at + 16
	load_woven xmm6, xmm7, edx + eax + at, edx + eax + at + 16
	endm

; The same in groups of 4 real and 4 imaginary parts.
load_groups macro at
	load_woven xmm0, xmm1, edi + at, edi + eax + at
	load_woven xmm2, xmm3, edx + at, edx + eax + at
	load_woven xmm4, xmm5, edi + at + 16, edi + eax + at + 16
	load_woven xmm6, xmm7, edx + at + 16, edx + eax + at + 16
	endm

store_two_rows macro
	movlps qword ptr [esi], xmm0
	movlps qword ptr [esi + 8], xmm2
	movlps qword ptr [esi + 16], xmm4
	movlps qword ptr [esi + 24], xmm6
	movhps qword ptr [esi + ebp], xmm0
	movhps qword ptr [esi + ebp + 8], xmm2
	movhps qword ptr [esi + ebp + 16], xmm4
	movhps qword ptr [esi + ebp + 24], xmm6
	lea esi, [esi + ebp*2]
	endm

; Puts all rows back, four a turn: ecx counts them.
split_loop macro load_two_rows, store
	local rows
rows:
	load_two_rows 0
	store
	load_two_rows 8
	store
	add edi, 32
	add edx, 32
	sub ecx, 4
	jg rows
	endm

	align 16
; Puts four rows back as four columns of the matrix, with `stride` elements from row to row. The source is in groups of 4 real and 4 imaginary
; parts. With `interleaved` 1 the result is in pairs, otherwise in groups, too.
; void fft_rows_to_columns(float *dest, const float *source, int stride, int count, int interleaved)
; @asm 0x36acf0
	public _fft_rows_to_columns
_fft_rows_to_columns	proc near
dest	textequ <[esp + 16]>
source	textequ <[esp + 20]>
stride	textequ <[esp + 24]>
count	textequ <[esp + 28]>
interleaved textequ <[esp + 32]>
	push esi
	push edi
	push ebp
	mov esi, dest
	mov edi, source
	mov eax, count
	shl eax, 3
	lea edx, [edi + eax*2]
	mov ebp, stride
	shl ebp, 3
	mov ecx, interleaved
	cmp ecx, 1
	mov ecx, count
	jne groups
	align 16
	split_loop load_pairs, store_two_rows
	jmp done
	align 16
groups:
	split_loop load_groups, store_two_rows
done:
	pop ebp
	pop edi
	pop esi
	ret
_fft_rows_to_columns	endp

; The same to two arrays.
store_two_rows_apart macro
	movlps qword ptr [esi], xmm0
	movlps qword ptr [esi + 8], xmm2
	movlps qword ptr [ebx], xmm4
	movlps qword ptr [ebx + 8], xmm6
	movhps qword ptr [esi + ebp], xmm0
	movhps qword ptr [esi + ebp + 8], xmm2
	movhps qword ptr [ebx + ebp], xmm4
	movhps qword ptr [ebx + ebp + 8], xmm6
	lea esi, [esi + ebp*2]
	lea ebx, [ebx + ebp*2]
	endm

	align 16
; Scatters four rows of grouped real and imaginary values into four columns of separate real and imaginary arrays.
; void fft_split_rows_to_columns(float *re, float *im, const float *source, int stride, int count)
; @asm 0x36aea0
	public _fft_split_rows_to_columns
_fft_split_rows_to_columns	proc near
re	textequ <[esp + 20]>
im	textequ <[esp + 24]>
source	textequ <[esp + 28]>
stride	textequ <[esp + 32]>
count	textequ <[esp + 36]>
	save_all
	mov esi, re
	mov ebx, im
	mov edi, source
	mov eax, count
	shl eax, 3
	lea edx, [edi + eax*2]
	mov ebp, stride
	shl ebp, 2
	mov ecx, count
	align 16
	split_loop load_groups, store_two_rows_apart
	restore_all
_fft_split_rows_to_columns	endp

; ---- the last radix-2 step ----

; `product` and what is at `at` give their sum (in product) and the difference
add_and_subtract macro product, difference, at
	movaps difference, [at]
	subps difference, product
	addps product, [at]
	endm

; The same for a vector at any address.
add_and_subtract_u macro product, difference, at
	movups difference, [at]
	movaps xmm7, difference
	subps difference, product
	addps product, xmm7
	endm

; The sums to the first half of the vector, the differences to the second.
store_as_groups macro move
	prefetchnta byte ptr [esi + eax + 64]
	move [esi + eax], xmm0
	move [esi + eax + 16], xmm3
	move [edi + eax], xmm1
	move [edi + eax + 16], xmm2
	endm

store_as_pairs macro move
	weave xmm1, xmm2, xmm5
	weave xmm0, xmm3, xmm6
	prefetchnta byte ptr [esi + eax + 64]
	move [edi + eax], xmm1
	move [edi + eax + 16], xmm5
	move [esi + eax], xmm0
	move [esi + eax + 16], xmm6
	endm

; A quarter of the vector, each turn 4 numbers of the first half and 4 of the second. ecx starts with the length of the whole vector, four times
; as much, so it goes down by 16; the same in quarter_apart. In the second quarter the factors are multiplied by -j (forward), which changes
; places and signs of their parts.
quarter macro move, combine, store, factor_re, factor_im, minus, plus
	local groups
groups:
	prefetchnta byte ptr [edx + eax + 32]
	prefetchnta byte ptr [edi + eax + 32]
	multiply_4 xmm0, xmm1, xmm2, xmm3, factor_re, factor_im, edi + eax, edi + eax + 16, move, minus, plus
	combine xmm0, xmm1, esi + eax
	combine xmm3, xmm2, esi + eax + 16
	store move
	add eax, 32
	sub ecx, 16
	jg groups
	endm

both_quarters macro move, combine, store, minus, plus
	quarter move, combine, store, edx + eax, edx + eax + 16, minus, plus
	mov ecx, count
	lea esi, [esi + ecx*2]
	lea edi, [edi + ecx*2]
	xor eax, eax
	align 16
	quarter move, combine, store, edx + eax + 16, edx + eax, plus, minus
	endm

; Makes a function that joins the transforms of the two halves of a vector.
; void name(float *vector, int count, const float *factors, int interleaved)
; count: elements of the whole vector. The two halves are transforms in groups of 4 real and 4 imaginary parts; interleaved 1: the result is in
; pairs, otherwise in groups. The factors reach over a quarter of a turn.
last_step macro name, minus, plus
	public name
name	proc near
vector	textequ <[esp + 12]>
count	textequ <[esp + 16]>
factors	textequ <[esp + 20]>
interleaved textequ <[esp + 24]>
	push esi
	push edi
	mov esi, vector
	mov ecx, count
	lea edi, [esi + ecx*4]
	mov edx, factors
	mov eax, interleaved
	cmp eax, 1
	je pairs
	xor eax, eax
	test esi, 0fh
	jne groups_unaligned
	align 16
	both_quarters movaps, add_and_subtract, store_as_groups, minus, plus
	jmp done
	align 16
groups_unaligned:
	both_quarters movups, add_and_subtract_u, store_as_groups, minus, plus
	jmp done
pairs:
	xor eax, eax
	test esi, 0fh
	jne pairs_unaligned
	align 16
	both_quarters movaps, add_and_subtract, store_as_pairs, minus, plus
	jmp done
	align 16
pairs_unaligned:
	both_quarters movups, add_and_subtract_u, store_as_pairs, minus, plus
done:
	pop edi
	pop esi
	ret
name	endp
	endm

	align 16
; Combines the even and odd terms of a forward FFT in place. Sums go in the first half and differences in the second.
; @asm 0x36af90
	last_step _fft_forward_join_halves, subps, addps

	align 16
; Combines the even and odd terms of an inverse FFT in place. Sums go in the first half and differences in the second.
; @asm 0x36b3d0
	last_step _fft_inverse_join_halves, addps, subps

; The same on two arrays: esi and ebx are the first halves, edi and ebp the second.
quarter_apart macro move, combine, factor_re, factor_im, minus, plus
	local groups
groups:
	prefetchnta byte ptr [edx + eax*2 + 32]
	prefetchnta byte ptr [edi + eax + 32]
	prefetchnta byte ptr [ebp + eax + 32]
	multiply_4 xmm0, xmm1, xmm2, xmm3, factor_re, factor_im, edi + eax, ebp + eax, move, minus, plus
	prefetchnta byte ptr [esi + eax + 32]
	prefetchnta byte ptr [ebx + eax + 32]
	combine xmm0, xmm1, esi + eax
	combine xmm3, xmm2, ebx + eax
	move [esi + eax], xmm0
	move [ebx + eax], xmm3
	move [edi + eax], xmm1
	move [ebp + eax], xmm2
	add eax, 16
	sub ecx, 16
	jg groups
	endm

both_quarters_apart macro move, combine, minus, plus
	quarter_apart move, combine, edx + eax*2, edx + eax*2 + 16, minus, plus
	mov ecx, count
	lea esi, [ecx + esi]
	lea edi, [ecx + edi]
	lea ebx, [ecx + ebx]
	lea ebp, [ecx + ebp]
	xor eax, eax
	align 16
	quarter_apart move, combine, edx + eax*2 + 16, edx + eax*2, plus, minus
	endm

; Makes a function that does the same on two arrays.
; void name(float *re, float *im, int count, const float *factors)
last_step_apart macro name, minus, plus
	public name
name	proc near
re	textequ <[esp + 20]>
im	textequ <[esp + 24]>
count	textequ <[esp + 28]>
factors	textequ <[esp + 32]>
	save_all
	mov esi, re
	mov ebx, im
	mov ecx, count
	lea edi, [esi + ecx*2]
	lea ebp, [ebx + ecx*2]
	mov edx, factors
	xor eax, eax
	test esi, 0fh
	jne unaligned
	test ebx, 0fh
	jne unaligned
	align 16
	both_quarters_apart movaps, add_and_subtract, minus, plus
	jmp done
	align 16
unaligned:
	both_quarters_apart movups, add_and_subtract_u, minus, plus
done:
	restore_all
name	endp
	endm

	align 16
; Joins the halves of a forward FFT in separate real and imaginary arrays, putting sums first and differences second.
; @asm 0x36b810
	last_step_apart _fft_split_forward_join_halves, subps, addps

	align 16
; Joins the halves of an inverse FFT in separate real and imaginary arrays, putting sums first and differences second.
; @asm 0x36ba60
	last_step_apart _fft_split_inverse_join_halves, addps, subps

_TEXT	ends
	end
