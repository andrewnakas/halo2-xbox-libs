; Intel's signal processing library: the step between the Fourier transform of n real numbers and the complex transform of half that length.
; fft_real.asm uses fft_recombine_real with direction 1 after the forward transform, and fft_recombine_real_to with direction -1 before
; the inverse one.
; Two elements are always made from each other, k and m - k of the m = n/2 complex numbers (a and b), from both ends of the vector at once;
; the one in the middle, k = m/2, has a rule of its own.
; Let conj(b) be b with the sign of its imaginary part changed, d = a - conj(b), p and q the two parts of the factor k in the table, and j
; the imaginary unit. The new elements k and m - k are:
;   fft_recombine_real, forward:       conj(b) + (q - j*p)*d,            and the conjugate of a - (q - j*p)*d
;   the same, other direction:         a - (q + j*p)*d,                  and the conjugate of conj(b) + (q + j*p)*d
;   fft_recombine_real_to, forward:    a + conj(b) + j*(p + j*q)*d,      and the conjugate of a + conj(b) - j*(p + j*q)*d
;   the same, other direction:         a + conj(b) + j*(p - j*q)*d,      and the conjugate of a + conj(b) - j*(p - j*q)*d
; With the table of fft_make_real_factors the first makes the spectrum itself; with that of fft_make_spectrum_factors the last makes twice
; the vector that the first began with. Nothing here calls the other two.
; Element 0 is left to the caller. count is m, a power of two; nothing checks it. For more than 4 elements the factors must be at a
; multiple of 16.
; Hand-written assembly: MASM's filler, the stores of the turn before placed in front of the loop head, x87 code that is ordered by hand.
;
; esi runs up from element 1, edi (and ebp in the result) down from the end, 4 pairs a turn; ecx is the middle. The fourth pair of a turn is
; stored by the next one only (`store_upper`): in the last turn it is the middle, twice, and that has a rule of its own.
; factors (edx): in groups of 4, p of four elements, then q, from k = 1 on; for m = 4 pairs from k = 0 on.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _g_twice:oword	; 2, 2
	extern _g_twice_conjugate:oword	; 2, -2

; Elements 1 to 4 from esi: real parts to re, imaginary parts to im.
load_up	macro re, im, t
	movlps re, qword ptr [esi + 8]
	movhps re, qword ptr [esi + 16]
	movaps im, re
	movlps t, qword ptr [esi + 24]
	movhps t, qword ptr [esi + 32]
	shufps re, t, 88h
	shufps im, t, 0ddh
	endm

; The 4 elements below edi, the last one first.
load_down macro re, im, t
	movlps re, qword ptr [edi - 8]
	movhps re, qword ptr [edi - 16]
	movaps im, re
	movlps t, qword ptr [edi - 24]
	movhps t, qword ptr [edi - 32]
	shufps re, t, 88h
	shufps im, t, 0ddh
	endm

; Stores three of four elements after `to`. re has the first two as pairs already, im the imaginary parts, rest the real parts of all four. The fourth
; element stays in the upper half of rest.
store_up macro re, im, rest, to
	movlps qword ptr [to + 8], re
	movhps qword ptr [to + 16], re
	unpckhps rest, im
	movlps qword ptr [to + 24], rest
	endm

; The same in front of `to`, backward.
store_down macro re, im, rest, to
	movlps qword ptr [to - 8], re
	movhps qword ptr [to - 16], re
	unpckhps rest, im
	movlps qword ptr [to - 24], rest
	endm

; Loads four pairs and multiplies the parts of d, r and i, by those of the factor: p*r to xmm6, q*r to xmm0, q*i to xmm7, p*i to xmm4. a stays in
; xmm2 (real parts) and xmm1, the real parts of b in xmm3, its imaginary parts in xmm5.
load_pair_products macro
	load_up xmm0, xmm1, xmm2
	load_down xmm3, xmm4, xmm5
	movaps xmm2, xmm0
	subps xmm0, xmm3
	movaps xmm6, [edx]
	movaps xmm5, xmm4
	addps xmm4, xmm1
	mulps xmm6, xmm0
	movaps xmm7, [edx + 16]
	mulps xmm0, xmm7
	mulps xmm7, xmm4
	mulps xmm4, [edx]
	endm

; Does the same for the result elsewhere: p*r to xmm6, q*r to xmm0, q*i to xmm7, p*i to xmm5. a + conj(b) is in xmm2 (real parts) and xmm1.
load_pair_sum_and_products macro
	load_up xmm0, xmm1, xmm2
	load_down xmm3, xmm4, xmm5
	movaps xmm2, xmm0
	subps xmm0, xmm3
	addps xmm2, xmm3
	movaps xmm5, xmm1
	addps xmm5, xmm4
	subps xmm1, xmm4
	movaps xmm6, [edx]
	mulps xmm6, xmm0
	movaps xmm7, [edx + 16]
	mulps xmm0, xmm7
	mulps xmm7, xmm5
	mulps xmm5, [edx]
	endm

; Computes the two parts of the product for elements 1 and 3, the only pair in a vector of 4 elements.
; Let r and i be the real and imaginary parts of d. The x87 stack holds these results from the top down:
;   faddp, fsubp: q*r + p*i, q*i - p*r
;   fsubp, faddp: p*i - q*r, q*i + p*r
product_of_pair macro last_1, last_2
	fld dword ptr [edx + 12]
	fld dword ptr [esi + 12]
	fadd dword ptr [esi + 28]
	fmul st(1), st
	fld dword ptr [edx + 8]
	fmul st(1), st
	fld dword ptr [esi + 8]
	fsub dword ptr [esi + 24]
	fmul st(1), st
	fmul dword ptr [edx + 12]
	last_1 st(2), st
	last_2 st(2), st
	endm

; Computes the product and the sum a + conj(b) for elements 1 and 3. With r and i as above, the x87 stack holds from the top down:
;   faddp, fsubrp: q*r + p*i, p*r - q*i, then the real and the imaginary part of the sum
;   fsubrp, faddp: q*r - p*i, q*i + p*r, then the same
product_and_sum_of_pair macro last_1, last_2
	fld dword ptr [esi + 12]
	fld dword ptr [esi + 8]
	fld dword ptr [edx + 12]
	fld dword ptr [esi + 28]
	fsub st(3), st
	fadd dword ptr [esi + 12]
	fmul st(1), st
	fld dword ptr [edx + 8]
	fmul st(1), st
	fld dword ptr [esi + 24]
	fadd st(4), st
	fsubr dword ptr [esi + 8]
	fmul st(1), st
	fmul dword ptr [edx + 12]
	last_1 st(2), st
	last_2 st(2), st
	endm

_TEXT	segment para public 'CODE'

; Makes the spectrum of real numbers from their complex transform of half the length, in place, with the table of fft_make_real_factors.
; void fft_recombine_real(complex *vector, int count, int direction, const float *factors)
; direction 1 is forward: then the middle element is conjugated, otherwise it stays. A count below 2 changes nothing
; @asm 0x3659b0
	public _fft_recombine_real
_fft_recombine_real	proc near
vector	textequ <[esp + 12]>
count	textequ <[esp + 16]>
direction textequ <[esp + 20]>
factors	textequ <[esp + 24]>
	push esi
	push edi
	mov eax, count
	mov edx, direction
	cmp eax, 1
	jle done
	cmp edx, 1
	jne inverse
	mov esi, vector
	mov edx, factors
	lea ecx, [esi + eax*4]
	cmp eax, 2
	je middle
	lea edi, [esi + eax*8]
	cmp eax, 4
	jg loop_forward
	jmp four
	align 16
store_upper:
	movhps qword ptr [esi], xmm0
	movhps qword ptr [edi], xmm5
loop_forward:                         ; Work inward from both ends, leaving the middle element for its own rule.
	load_pair_products
	subps xmm7, xmm6
	addps xmm4, xmm0
	prefetcht0 byte ptr [esi + 72]
	prefetcht0 byte ptr [edi - 96]
	prefetchnta byte ptr [edx + 64]
	movaps xmm6, xmm7
	subps xmm7, xmm5
	addps xmm3, xmm4
	subps xmm2, xmm4
	movaps xmm0, xmm3
	add edx, 32
	unpcklps xmm3, xmm7
	subps xmm6, xmm1
	store_up xmm3, xmm7, xmm0, esi
	add esi, 32
	movaps xmm5, xmm2
	unpcklps xmm2, xmm6
	store_down xmm2, xmm6, xmm5, edi
	sub edi, 32
	cmp esi, ecx
	jne store_upper
middle:				; its conjugate
	xor dword ptr [ecx + 4], 80000000h
	jmp done
four:                                 ; With four elements only one pair needs the scalar formula.
	product_of_pair faddp, fsubp
	fld dword ptr [esi + 8]
	fsub st, st(1)
	fxch
	fadd dword ptr [esi + 24]
	fstp dword ptr [esi + 8]
	fstp dword ptr [esi + 24]
	fld st(0)
	fsub dword ptr [esi + 12]
	fxch
	fsub dword ptr [esi + 28]
	fstp dword ptr [esi + 12]
	fstp dword ptr [esi + 28]
	jmp middle

inverse:                              ; The other direction leaves the middle element alone.
	mov esi, vector
	mov edx, factors
	lea ecx, [esi + eax*4]
	cmp eax, 2
	je done
	lea edi, [esi + eax*8]
	cmp eax, 4
	jg loop_inverse
	jmp four_inverse
	align 16
store_upper_inverse:
	movhps qword ptr [esi], xmm0
	movhps qword ptr [edi], xmm6
loop_inverse:                         ; Combine the same pairs with the opposite signs on the products.
	load_pair_products
	addps xmm7, xmm6
	subps xmm4, xmm0
	prefetcht0 byte ptr [esi + 72]
	prefetcht0 byte ptr [edi - 96]
	prefetchnta byte ptr [edx + 64]
	subps xmm1, xmm7
	addps xmm2, xmm4
	subps xmm3, xmm4
	movaps xmm0, xmm2
	add edx, 32
	unpcklps xmm2, xmm1
	subps xmm5, xmm7
	store_up xmm2, xmm1, xmm0, esi
	add esi, 32
	movaps xmm6, xmm3
	unpcklps xmm3, xmm5
	store_down xmm3, xmm5, xmm6, edi
	sub edi, 32
	cmp esi, ecx
	jne store_upper_inverse
	jmp done
four_inverse:
	product_of_pair fsubp, faddp
	fld dword ptr [esi + 8]
	fadd st, st(1)
	fstp dword ptr [esi + 8]
	fsubr dword ptr [esi + 24]
	fstp dword ptr [esi + 24]
	fld dword ptr [esi + 12]
	fsub st, st(1)
	fstp dword ptr [esi + 12]
	fsubr dword ptr [esi + 28]
	fstp dword ptr [esi + 28]
done:
	pop edi
	pop esi
	ret
_fft_recombine_real	endp

; Makes the vector for the complex inverse transform from the spectrum of real numbers, with the table of fft_make_spectrum_factors; dest
; may be the source.
; void fft_recombine_real_to(const complex *source, complex *dest, int count, int direction, const float *factors)
; Everything comes out twice as large, the middle element too, which is conjugated where direction is not 1. A count below 2 writes nothing
	align 16
; @asm 0x365c20
	public _fft_recombine_real_to
_fft_recombine_real_to	proc near
source	textequ <[esp + 20]>
dest	textequ <[esp + 24]>
count	textequ <[esp + 28]>
direction textequ <[esp + 32]>
factors	textequ <[esp + 36]>
	push ebx
	push esi
	push edi
	push ebp
	mov eax, count
	mov edx, direction
	cmp eax, 1
	jle done
	cmp edx, 1
	jne inverse
	mov esi, source
	mov ebx, dest
	mov edx, factors
	lea ecx, [esi + eax*4]            ; Double the middle element separately because it pairs with itself.
	lea ebp, [ebx + eax*4]
	movlps xmm0, qword ptr [ecx]
	mulps xmm0, _g_twice
	movlps qword ptr [ebp], xmm0
	cmp eax, 2
	je done
	mov edx, factors
	lea edi, [esi + eax*8]
	lea ebp, [ebx + eax*8]
	cmp eax, 4
	jg loop_forward
	jmp four
	align 16
store_upper:
	movhps qword ptr [ebx], xmm0
	movhps qword ptr [ebp], xmm7
loop_forward:                         ; Combine four pairs at a time from opposite ends until the two reads meet.
	load_pair_sum_and_products
	subps xmm6, xmm7
	addps xmm0, xmm5
	prefetcht0 byte ptr [esi + 104]
	prefetcht0 byte ptr [edi - 128]
	prefetchnta byte ptr [edx + 96]
	add esi, 32
	sub edi, 32
	movaps xmm3, xmm2
	subps xmm2, xmm0
	addps xmm3, xmm0
	movaps xmm5, xmm1
	addps xmm1, xmm6
	subps xmm6, xmm5
	movaps xmm0, xmm2
	unpcklps xmm2, xmm1
	store_up xmm2, xmm1, xmm0, ebx
	add edx, 32
	movaps xmm7, xmm3
	add ebx, 32
	unpcklps xmm3, xmm6
	store_down xmm3, xmm6, xmm7, ebp
	sub ebp, 32
	cmp esi, ecx
	jne store_upper
	jmp done
four:                                 ; With only one pair outside the middle, use the scalar calculation.
	product_and_sum_of_pair faddp, fsubrp
	fld st(2)
	fsub st, st(1)
	fstp dword ptr [ebx + 8]
	faddp st(2), st
	fld st(2)
	fadd st, st(1)
	fstp dword ptr [ebx + 12]
	fsubrp st(2), st
	fstp dword ptr [ebx + 24]
	fstp dword ptr [ebx + 28]
	jmp done

inverse:                              ; The inverse direction also conjugates the middle element.
	mov esi, source
	mov ebx, dest
	mov edx, factors
	lea ecx, [esi + eax*4]
	lea ebp, [ebx + eax*4]
	movlps xmm0, qword ptr [ecx]
	mulps xmm0, _g_twice_conjugate
	movlps qword ptr [ebp], xmm0
	cmp eax, 2
	je done
	mov edx, factors
	lea edi, [esi + eax*8]
	lea ebp, [ebx + eax*8]
	cmp eax, 4
	jg loop_inverse
	jmp four_inverse
	align 16
store_upper_inverse:
	movhps qword ptr [ebx], xmm0
	movhps qword ptr [ebp], xmm6
loop_inverse:                         ; Walk inward as above with the inverse signs on the products.
	load_pair_sum_and_products
	addps xmm7, xmm6
	subps xmm0, xmm5
	prefetcht0 byte ptr [esi + 104]
	prefetcht0 byte ptr [edi - 128]
	prefetchnta byte ptr [edx + 96]
	add esi, 32
	sub edi, 32
	movaps xmm3, xmm2
	addps xmm2, xmm0
	subps xmm3, xmm0
	movaps xmm5, xmm1
	addps xmm1, xmm7
	subps xmm7, xmm5
	movaps xmm0, xmm2
	unpcklps xmm2, xmm1
	store_up xmm2, xmm1, xmm0, ebx
	add edx, 32
	movaps xmm6, xmm3
	add ebx, 32
	unpcklps xmm3, xmm7
	store_down xmm3, xmm7, xmm6, ebp
	sub ebp, 32
	cmp esi, ecx
	jne store_upper_inverse
	jmp done
four_inverse:                         ; A single pair needs the same change of sign.
	product_and_sum_of_pair fsubrp, faddp
	fld st(2)
	fadd st, st(1)
	fstp dword ptr [ebx + 8]
	fsubp st(2), st
	fld st(2)
	fadd st, st(1)
	fstp dword ptr [ebx + 12]
	fsubrp st(2), st
	fstp dword ptr [ebx + 24]
	fstp dword ptr [ebx + 28]
done:
	pop ebp
	pop edi
	pop esi
	pop ebx
	ret
_fft_recombine_real_to	endp

_TEXT	ends
	end
