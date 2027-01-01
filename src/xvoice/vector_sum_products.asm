; Intel's signal processing library: sums of the products of two vectors. Each group has a function for two real vectors, for two complex ones
; and for a real and a complex one: float (begin with sum_products_float); 16-bit elements with a sum of 64 bits (`short`); and 16-bit elements
; with a sum of 32 bits, which may overflow and is `scaled` at the end.
;
; Only sum_products_float is called, by ippsDotProd_32f (vector_entries.asm).
;
; Vectors may be at any address that suits their elements. A count of 0 gives 0, except where `a` is not at a multiple of 16 (float) or 8:
; then sum_products_float multiplies one element, sum_products_short and sum_products_short_scaled two.
;
; The shuffles of 16-bit elements: 0d8h brings two complex numbers into the order re, re, im, im, and 4eh exchanges these two halves; 44h repeats
; the first two of four elements, 0eeh the last two.
;
; Hand-written assembly: the sums are one turn of the loop behind (products are added while the next ones are loaded),
; ebp serves as loop counter where the general registers do not suffice and waits in an MMX register or below the stack pointer
; meanwhile, epilogues are written out at every end, MASM's own long filler is in front of the loops.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

; Divides x, two long, by 2 to the power of ecx, which is above 0. A half is rounded to the even neighbor; limit_16 comes after it. Rounding
; may overflow: half of 7fffffffh becomes negative; and from an ecx of 32 on only the sign of x - 1 is left, 0 or -1.
divide_rounded macro x, shift, half, one, sum
	movd shift, ecx
	pcmpeqd half, half
	psrld half, 31
	movq one, half
	pslld half, shift
	psrld half, 1
	psubd half, one
	movq sum, x
	psrld x, shift
	paddd sum, half
	pand x, one
	paddd x, sum
	psrad x, shift
	endm

; Limits x, two long, to 16 bits.
limit_16 macro x
	packssdw x, x
	punpcklwd x, x
	psrad x, 16
	endm

; Multiplies x, two long, by 2 to the power of -ecx, limited to 16 bits before the multiplication and (limit_16) after it. That is right down
; to an ecx of -14: -15 changes the sign, since 8000h is negative, and less gives 0.
multiply_limited macro x, power, t
	neg ecx
	movd power, ecx
	pcmpeqd t, t
	psllw t, power
	pxor power, power
	psubw power, t
	psrld power, 16
	packssdw x, x
	punpcklwd x, x
	pmaddwd x, power
	endm

leave_3	macro
	emms
	pop ebx
	pop edi
	pop esi
	leave
	ret
	endm

leave_2	macro
	emms
	pop edi
	pop esi
	leave
	ret
	endm

; Adds the product of two short to ebx:ecx.
add_product macro a_at, b_at
	movsx eax, word ptr [a_at]
	movsx edx, word ptr [b_at]
	imul eax, edx
	cdq
	add ecx, eax
	adc ebx, edx
	endm

; Subtracts the product of two short from ebx:ecx.
subtract_product macro a_at, b_at
	movsx eax, word ptr [a_at]
	movsx edx, word ptr [b_at]
	imul eax, edx
	cdq
	sub ecx, eax
	sbb ebx, edx
	endm

; Adds the low half of x to ebx:ecx, and moves the high half down.
add_low macro x
	movd eax, x
	psrlq x, 32
	cdq
	add ecx, eax
	adc ebx, edx
	endm

; Adds what is left of x.
add_high macro x
	movd eax, x
	cdq
	add ecx, eax
	adc ebx, edx
	endm

subtract_high macro x
	movd eax, x
	cdq
	sub ecx, eax
	sbb ebx, edx
	endm

; Load and keep a 64-bit sum: from two MMX registers to ebx:ecx, and back.
load_sum macro low, high
	movd ecx, low
	movd ebx, high
	endm

keep_sum macro low, high
	movd low, ecx
	movd high, ebx
	endm

; Stores a 64-bit sum from two MMX registers in memory.
store_sum macro low, high, at_low, at_high
	movd eax, low
	movd ebx, high
	mov [at_low], eax
	mov [at_high], ebx
	endm

; Multiplies x, two long, by 2 to the power of -scale, limits it to 16 bits, stores it with `store` in *sum and returns by the macro `leave_with`.
; t1 to t4 are lost.
store_scaled macro x, t1, t2, t3, t4, store, leave_with
	local multiplied, divided
	mov ecx, scale
	mov edi, sum
	cmp ecx, 0
	jg divided
	jl multiplied
	limit_16 x
	store [edi], x
	leave_with
multiplied:
	multiply_limited x, t1, t2
	limit_16 x
	store [edi], x
	leave_with
divided:
	divide_rounded x, t1, t2, t3, t4
	limit_16 x
	store [edi], x
	leave_with
	endm

; Adds the product of one element of each vector (esi, edi) to eax and goes on to the next; the flags say how many are left (ecx).
add_short_product_and_advance macro
	movsx edx, word ptr [esi]
	movsx ebx, word ptr [edi]
	imul edx, ebx
	add eax, edx
	add esi, 2
	add edi, 2
	dec ecx
	endm

; Stores the two sums of 64 bits for real and imaginary part, and ends the function.
store_complex_sum_and_leave macro
	mov ebp, [esp - 4]
	mov edi, sum
	store_sum mm4, mm5, edi, edi + 4
	store_sum mm6, mm7, edi + 8, edi + 12
	leave_3
	endm

_TEXT	segment para public 'CODE'

; Sums products of corresponding floats. If a lacks 16-byte alignment, even a zero count includes the first pair.
; After aligning a, separate loops handle groups of 16 according to the alignment of b, followed by the remaining pairs.
; xmm7 and xmm6 gather four sums each. xmm2 and xmm3 wait with the last eight products of a turn: the next turn adds xmm2 to xmm7 and xmm3 to
; xmm6, but after the last one it is the other way round. The order matters for the rounding.
; void sum_products_float(const float *a, const float *b, int count, float *sum)
; @asm 0x365ee0
	public _sum_products_float
_sum_products_float	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	mov esi, a
	mov edi, b
	mov ecx, count
	xorps xmm7, xmm7
	xorps xmm6, xmm6
	xorps xmm2, xmm2
	xorps xmm3, xmm3
	mov eax, esi
	or eax, edi
	test eax, 0fh
	jne align_a
	align 16
aligned:
	sub ecx, 16
	jl rest
loop_16:                              ; Accumulate four partial sums across each group of sixteen products.
	movaps xmm0, [esi]
	add esi, 64
	mulps xmm0, [edi]
	add edi, 64
	movaps xmm1, [esi - 48]
	addps xmm7, xmm2
	mulps xmm1, [edi - 48]
	addps xmm6, xmm3
	movaps xmm2, [esi - 32]
	addps xmm7, xmm0
	movaps xmm3, [esi - 16]
	addps xmm6, xmm1
	mulps xmm2, [edi - 32]
	sub ecx, 16
	mulps xmm3, [edi - 16]
	jge loop_16
	addps xmm6, xmm2
	addps xmm7, xmm3
rest:
	add ecx, 16
	addps xmm7, xmm6
	jne loop_rest
	; the four partial sums become one
store:
	mov edx, sum
	movhlps xmm6, xmm7
	addps xmm7, xmm6
	movss xmm6, xmm7
	shufps xmm7, xmm7, 1
	addss xmm7, xmm6
	movss [edx], xmm7
	pop edi
	pop esi
	leave
	ret
loop_rest:                            ; Add the last few products one at a time before combining the sums.
	movss xmm0, [esi]
	mulss xmm0, [edi]
	addps xmm7, xmm0
	add esi, 4
	add edi, 4
	dec ecx
	jg loop_rest
	jmp store
align_a:
	test esi, 0fh
	jne loop_align
	align 16
b_unaligned:                          ; Only the first vector is aligned. Read the second with unaligned loads.
	sub ecx, 16
	jl rest
loop_16_b:
	movups xmm0, [edi]
	add edi, 64
	mulps xmm0, [esi]
	add esi, 64
	movups xmm1, [edi - 48]
	addps xmm7, xmm2
	mulps xmm1, [esi - 48]
	addps xmm6, xmm3
	movups xmm2, [edi - 32]
	addps xmm7, xmm0
	movups xmm3, [edi - 16]
	addps xmm6, xmm1
	mulps xmm2, [esi - 32]
	sub ecx, 16
	mulps xmm3, [esi - 16]
	jge loop_16_b
	addps xmm6, xmm2
	addps xmm7, xmm3
	jmp rest
loop_align:
	test esi, 0fh
	je a_aligned
	; single elements until a is at a multiple of 16
	movss xmm0, [esi]
	mulss xmm0, [edi]
	addps xmm7, xmm0
	add esi, 4
	add edi, 4
	dec ecx
	jg loop_align
	jmp store
a_aligned:
	test edi, 0fh
	jne b_unaligned
	jmp aligned
_sum_products_float	endp
	align 16

; Calculates the sum of the products of complex numbers. xmm6 gathers re*re and im*im, xmm7 re*im and im*re.
; The shuffle 0b1h exchanges the two parts of each number for the second kind. For a single number at the end 14h brings its parts in b into the
; order re, im, im, re, so that one multiplication makes all four products; 0e4h then clears the upper two in xmm0, which are in xmm1 by then.
; void sum_products_complex(const complex *a, const complex *b, int count, complex *sum)
; @asm 0x366020
	public _sum_products_complex
_sum_products_complex	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	mov esi, a
	mov edi, b
	mov ecx, count
	mov edx, sum
	xorps xmm6, xmm6
	xorps xmm7, xmm7
	xorps xmm0, xmm0
	xorps xmm1, xmm1
	mov eax, esi
	sub ecx, 2
	jl rest
	or eax, edi
	test eax, 0fh
	jne loop_2_unaligned
	align 16
loop_2:                               ; Accumulate two complex products at a time, keeping the cross products separate.
	addps xmm6, xmm0
	movaps xmm0, [esi]
	add esi, 16
	mulps xmm0, [edi]
	addps xmm7, xmm1
	movaps xmm1, [edi]
	add edi, 16
	shufps xmm1, xmm1, 0b1h
	sub ecx, 2
	mulps xmm1, [esi - 16]
	jge loop_2
rest:                                 ; An odd count leaves one complex product for both sums.
	add ecx, 2
	je store
	addps xmm6, xmm0
	movlps xmm0, [esi]
	addps xmm7, xmm1
	movlps xmm1, [edi]
	movlhps xmm0, xmm0
	shufps xmm1, xmm1, 14h
	mulps xmm0, xmm1
	xorps xmm1, xmm1
	movhlps xmm1, xmm0
	shufps xmm0, xmm1, 0e4h
store:                                ; The real part uses a difference and the imaginary part a sum of cross products.
	addps xmm6, xmm0
	addps xmm7, xmm1
	movhlps xmm0, xmm6
	movhlps xmm1, xmm7
	addps xmm6, xmm0
	addps xmm7, xmm1
	movss xmm0, xmm6
	shufps xmm6, xmm6, 1
	movss xmm1, xmm7
	shufps xmm7, xmm7, 1
	subss xmm0, xmm6
	addss xmm1, xmm7
	unpcklps xmm0, xmm1
	movlps [edx], xmm0
	pop edi
	pop esi
	leave
	ret
	align 16
loop_2_unaligned:                     ; Unaligned vectors supply each pair in two loads.
	addps xmm6, xmm0
	movlps xmm0, [esi]
	movhps xmm0, [esi + 8]
	add esi, 16
	addps xmm7, xmm1
	movlps xmm1, [edi]
	movhps xmm1, [edi + 8]
	add edi, 16
	movaps xmm2, xmm0
	mulps xmm0, xmm1
	shufps xmm2, xmm2, 0b1h
	sub ecx, 2
	mulps xmm1, xmm2
	jge loop_2_unaligned
	jmp rest
_sum_products_complex	endp
	align 16

; Calculates the sum of the products of a real and a complex vector. Each real number is twice in its register, to multiply both parts; xmm6
; and xmm7 hold two partial sums each.
; void sum_products_real_complex(const float *a, const complex *b, int count, complex *sum)
; @asm 0x366120
	public _sum_products_real_complex
_sum_products_real_complex	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	mov esi, a
	mov edi, b
	mov ecx, count
	mov eax, esi
	or eax, edi
	xorps xmm6, xmm6
	xorps xmm7, xmm7
	sub ecx, 8
	jl rest
	xorps xmm2, xmm2
	xorps xmm3, xmm3
	test eax, 0fh
	jne loop_8_unaligned
loop_8:                               ; Multiply eight complex elements at a time, repeating each real input for both components.
	movaps xmm0, [esi]
	add esi, 32
	movaps xmm1, xmm0
	shufps xmm0, xmm0, 50h
	addps xmm6, xmm2
	mulps xmm0, [edi]
	shufps xmm1, xmm1, 0fah
	addps xmm7, xmm3
	mulps xmm1, [edi + 16]
	movaps xmm2, [esi - 16]
	add edi, 64
	movaps xmm3, xmm2
	shufps xmm2, xmm2, 50h
	addps xmm6, xmm0
	mulps xmm2, [edi - 32]
	shufps xmm3, xmm3, 0fah
	addps xmm7, xmm1
	mulps xmm3, [edi - 16]
	sub ecx, 8
	jge loop_8
	addps xmm6, xmm2
	addps xmm7, xmm3
rest:                                 ; Combine the running sums before adding any leftover elements.
	mov edx, sum
	add ecx, 8
	addps xmm7, xmm6
	jne loop_rest
store:                                ; Fold the two remaining complex sums into one pair.
	movaps xmm6, xmm7
	movhlps xmm7, xmm7
	addps xmm7, xmm6
	movlps [edx], xmm7
	pop edi
	pop esi
	leave
	ret
loop_rest:
	movss xmm0, [esi]
	add esi, 4
	shufps xmm0, xmm0, 50h
	movlps xmm6, [edi]
	add edi, 8
	mulps xmm0, xmm6
	dec ecx
	addps xmm7, xmm0
	jg loop_rest
	jmp store
loop_8_unaligned:                     ; Load both inputs separately when either one is unaligned.
	movups xmm0, [esi]
	add esi, 32
	movaps xmm1, xmm0
	movups xmm4, [edi]
	shufps xmm0, xmm0, 50h
	addps xmm6, xmm2
	mulps xmm0, xmm4
	movups xmm4, [edi + 16]
	shufps xmm1, xmm1, 0fah
	addps xmm7, xmm3
	mulps xmm1, xmm4
	movups xmm2, [esi - 16]
	add edi, 64
	movaps xmm3, xmm2
	movups xmm4, [edi - 32]
	shufps xmm2, xmm2, 50h
	addps xmm6, xmm0
	mulps xmm2, xmm4
	movups xmm4, [edi - 16]
	shufps xmm3, xmm3, 0fah
	addps xmm7, xmm1
	mulps xmm3, xmm4
	sub ecx, 8
	jge loop_8_unaligned
	addps xmm6, xmm2
	addps xmm7, xmm3
	jmp rest
_sum_products_real_complex	endp
	org $ + 8		; zeros in the original, not a filler

; Calculates the sum of the products of elements of 16 bits, divides it by 2 to the power of `scale` (divide_rounded; if `scale` is
; negative it multiplies, see multiply_limited) and limits it to 16 bits. As in the original the three functions
; sum_products_.._short_scaled are wrong at the ends of their range: a sum just below 2^31 becomes negative when it is rounded up, with a
; `scale` of 32 or more 0 becomes -1, with one of -15 the sign changes, and with less all becomes 0; but nothing in the program calls them.
; A `count` of 0 is not allowed, see the head of the file.
;
; void sum_products_short_scaled(const short *a, const short *b, int count, long *sum, int scale)
; @asm 0x366230
	public _sum_products_short_scaled
_sum_products_short_scaled	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
scale	textequ <[ebp + 24]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	push ebx
	mov esi, a
	mov edi, b
	mov ecx, count
	pxor mm7, mm7
	xor eax, eax
loop_align:
	test esi, 7
	je aligned
	add_short_product_and_advance
	jg loop_align
aligned:
	sub ecx, 16
	jl rest
	pxor mm2, mm2
	pxor mm3, mm3
	align 16
loop_16:
	movq mm0, [esi]
	paddd mm7, mm2
	pmaddwd mm0, [edi]
	movq mm1, [esi + 8]
	paddd mm7, mm3
	pmaddwd mm1, [edi + 8]
	movq mm2, [esi + 16]
	paddd mm7, mm0
	pmaddwd mm2, [edi + 16]
	movq mm3, [esi + 24]
	paddd mm7, mm1
	pmaddwd mm3, [edi + 24]
	add esi, 32
	add edi, 32
	sub ecx, 16
	jge loop_16
	paddd mm7, mm2
	paddd mm7, mm3
rest:
	add ecx, 16
	je store
loop_rest:
	add_short_product_and_advance
	jg loop_rest
store:
	movd mm6, eax
	paddd mm7, mm6
	movq mm6, mm7
	psrlq mm7, 32
	paddd mm7, mm6
	store_scaled mm7, mm0, mm1, mm2, mm3, movd, leave_3
_sum_products_short_scaled	endp
	align 16

; Sums complex products in 32 bits, then scales and clips each component to 16 bits.
; mm6 holds the real and imaginary products for subtraction, mm7 the cross products for addition.
; void sum_products_complex_short_scaled(const complex short *a, const complex short *b, int count, complex long *sum, int scale)
; @asm 0x366370
	public _sum_products_complex_short_scaled
_sum_products_complex_short_scaled	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
scale	textequ <[ebp + 24]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	mov esi, a
	mov edi, b
	mov ecx, count
	pxor mm6, mm6
	pxor mm7, mm7
	pxor mm1, mm1
	pxor mm2, mm2
	sub ecx, 2
	jl rest
	align 16
loop_2:
	paddd mm6, mm1
	pshufw mm1, [esi], 0d8h
	add esi, 8
	paddd mm7, mm2
	pshufw mm2, [edi], 0d8h
	add edi, 8
	pshufw mm0, mm1, 4eh
	pmaddwd mm1, mm2
	sub ecx, 2
	pmaddwd mm2, mm0
	jge loop_2
rest:
	add ecx, 2
	je store
	paddd mm6, mm1
	pxor mm1, mm1
	punpcklwd mm1, [esi]
	paddd mm7, mm2
	pxor mm2, mm2
	punpcklwd mm2, [edi]
	pshufw mm0, mm1, 4eh
	pmaddwd mm1, mm2
	pmaddwd mm2, mm0
store:
	paddd mm6, mm1
	paddd mm7, mm2
	movq mm0, mm6
	psrlq mm6, 32
	movq mm1, mm7
	psrlq mm7, 32
	psubd mm0, mm6
	paddd mm1, mm7
	punpckldq mm0, mm1
	store_scaled mm0, mm1, mm2, mm3, mm4, movq, leave_2
_sum_products_complex_short_scaled	endp
	align 16

; Sums real times complex products in 32 bits, then scales and clips each component to 16 bits.
; void sum_products_real_complex_short_scaled(const short *a, const complex short *b, int count, complex long *sum, int scale)
; @asm 0x366480
	public _sum_products_real_complex_short_scaled
_sum_products_real_complex_short_scaled	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
scale	textequ <[ebp + 24]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	push ebx
	mov esi, a
	mov edi, b
	mov ecx, count
	pxor mm7, mm7
	pxor mm1, mm1
	sub ecx, 4
	jl rest
	pxor mm0, mm0
	align 16
loop_4:
	pshufw mm2, [esi], 44h
	pshufw mm3, [esi], 0eeh
	add esi, 8
	paddd mm7, mm0
	pshufw mm0, [edi], 0d8h
	pmaddwd mm0, mm2
	paddd mm7, mm1
	pshufw mm1, [edi + 8], 0d8h
	pmaddwd mm1, mm3
	add edi, 16
	sub ecx, 4
	jge loop_4
	paddd mm7, mm0
rest:
	add ecx, 4
	je store
loop_rest:
	movsx eax, word ptr [esi]
	movd mm0, eax
	pshufw mm0, mm0, 44h
	paddd mm7, mm1
	movd mm1, [edi]
	pshufw mm1, mm1, 0d8h
	pmaddwd mm1, mm0
	add esi, 2
	add edi, 4
	dec ecx
	jg loop_rest
store:
	paddd mm7, mm1
	store_scaled mm7, mm0, mm1, mm2, mm3, movq, leave_3
_sum_products_real_complex_short_scaled	endp
	align 16

; Calculates the sum of the products of elements of 16 bits, as a number of 64 bits. It is exact but for two neighbors in the loop whose products
; are both (-32768)^2: pmaddwd makes -2^31 of their sum 2^31. ebx:ecx is the sum, ebp the counter.
; void sum_products_short(const short *a, const short *b, int count, __int64 *sum)
; @asm 0x366590
	public _sum_products_short
_sum_products_short	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	push ebx
	mov esi, a
	mov edi, b
	mov ecx, count
	movd mm7, ebp
	mov ebp, ecx
	xor ecx, ecx
	xor ebx, ebx
loop_align:
	test esi, 7
	je aligned
	add_product esi, edi
	add esi, 2
	add edi, 2
	dec ebp
	jg loop_align
aligned:
	sub ebp, 16
	jl near ptr rest
loop_16:
	movq mm0, [esi]
	pmaddwd mm0, [edi]
	movq mm1, [esi + 8]
	pmaddwd mm1, [edi + 8]
	movq mm2, [esi + 16]
	pmaddwd mm2, [edi + 16]
	movq mm3, [esi + 24]
	pmaddwd mm3, [edi + 24]
	add esi, 32
	add edi, 32
	add_low mm0
	add_high mm0
	add_low mm1
	add_high mm1
	add_low mm2
	add_high mm2
	add_low mm3
	add_high mm3
	sub ebp, 16
	jge loop_16
rest:
	add ebp, 16
	je store
loop_rest:
	add_product esi, edi
	add esi, 2
	add edi, 2
	dec ebp
	jg loop_rest
store:
	movd ebp, mm7
	mov edi, sum
	emms
	mov [edi], ecx
	mov [edi + 4], ebx
	pop ebx
	pop edi
	pop esi
	leave
	ret
_sum_products_short	endp
	align 16

; Calculates the sum of the products of a real and a complex vector, each part as a number of 64 bits: mm5:mm4 is the real part, mm7:mm6 the
; imaginary part.
; void sum_products_real_complex_short(const short *a, const complex short *b, int count, complex __int64 *sum)
; @asm 0x366680
	public _sum_products_real_complex_short
_sum_products_real_complex_short	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	push ebx
	mov esi, a
	mov edi, b
	mov ecx, count
	mov [esp - 4], ebp
	mov ebp, ecx
	pxor mm4, mm4
	pxor mm5, mm5
	pxor mm6, mm6
	pxor mm7, mm7
	sub ebp, 4
	jl rest
	align 16
loop_4:
	pshufw mm2, [esi], 44h
	pshufw mm3, [esi], 0eeh
	add esi, 8
	pshufw mm0, [edi], 0d8h
	pmaddwd mm0, mm2
	pshufw mm1, [edi + 8], 0d8h
	pmaddwd mm1, mm3
	add edi, 16
	load_sum mm4, mm5
	add_low mm0
	add_low mm1
	keep_sum mm4, mm5
	load_sum mm6, mm7
	add_high mm0
	add_high mm1
	keep_sum mm6, mm7
	sub ebp, 4
	jge loop_4
rest:
	add ebp, 4
	je store
loop_rest:
	load_sum mm4, mm5
	add_product esi, edi
	keep_sum mm4, mm5
	load_sum mm6, mm7
	add_product esi, edi + 2
	keep_sum mm6, mm7
	add edi, 4
	add esi, 2
	dec ebp
	jne loop_rest
store:
	store_complex_sum_and_leave
_sum_products_real_complex_short	endp
	align 16

; Sums complex products in 64 bits per component, with possible overflow in 32-bit pairs.
; void sum_products_complex_short(const complex short *a, const complex short *b, int count, complex __int64 *sum)
; @asm 0x366780
	public _sum_products_complex_short
_sum_products_complex_short	proc near
a	textequ <[ebp + 8]>
b	textequ <[ebp + 12]>
count	textequ <[ebp + 16]>
sum	textequ <[ebp + 20]>
	push ebp
	mov ebp, esp
	push esi
	push edi
	push ebx
	mov esi, a
	mov edi, b
	mov ecx, count
	mov [esp - 4], ebp
	mov ebp, ecx
	pxor mm4, mm4
	pxor mm5, mm5
	pxor mm6, mm6
	pxor mm7, mm7
	sub ebp, 2
	jl rest
	align 16
loop_2:
	pshufw mm1, [esi], 0d8h
	add esi, 8
	pshufw mm2, [edi], 0d8h
	add edi, 8
	pshufw mm0, mm1, 4eh
	pmaddwd mm1, mm2
	pmaddwd mm2, mm0
	load_sum mm4, mm5
	add_low mm1
	subtract_high mm1
	keep_sum mm4, mm5
	load_sum mm6, mm7
	add_low mm2
	add_high mm2
	keep_sum mm6, mm7
	sub ebp, 2
	jge loop_2
rest:
	add ebp, 2
	je store
	load_sum mm4, mm5
	add_product esi, edi
	subtract_product esi + 2, edi + 2
	keep_sum mm4, mm5
	load_sum mm6, mm7
	add_product esi, edi + 2
	add_product esi + 2, edi
	keep_sum mm6, mm7
store:
	store_complex_sum_and_leave
_sum_products_complex_short	endp

_TEXT	ends
	end
