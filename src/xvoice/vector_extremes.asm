; Intel's signal processing library: the smallest or the largest element of a vector, for processors with SSE; the result goes through a
; pointer. Three macros, for float, double and short, make the six functions at the end.
; The count must be at least 1. For 0 the float and short functions read the first element anyway; those for double read nothing and
; give 0.
; Hand-written assembly: double compared as pairs of integers with the rare cases (equal high halves) as blocks after the `ret`, `test`
; written as `and r, r`, epilogue in the middle, MASM's own filler.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

; Makes a function that stores the smallest or largest float in *result. take_1 (minss or maxss) compares one element, take_4 four at once.
; void name(const float *vector, int count, float *result)
extreme_32f	macro name, take_1, take_4
	public name
name	proc near
vector	textequ <[esp + depth + 4]>
count	textequ <[esp + depth + 8]>
result	textequ <[esp + depth + 12]>
	push esi
	push edi
depth = 8
	mov esi, vector
	mov eax, count
	mov edi, result
	movss xmm0, [esi]
	shufps xmm0, xmm0, 0
	test esi, 3
	jne unaligned
	test esi, 0ch
	je at_16
loop_1:                               ;; Compare single elements until the next aligned group or the end of the vector.
	take_1 xmm0, [esi]
	add esi, 4
	dec eax
	jle store
	test esi, 0ch
	jne loop_1
at_16:
	test esi, 10h
	je by_16
	cmp eax, 4
	jl near ptr loop_last
	take_4 xmm0, [esi]
	add esi, 16
	sub eax, 4
	jle reduce
by_16:
	sub eax, 16
	jl last_15
	movaps xmm1, xmm0
	movaps xmm2, xmm0
	movaps xmm3, xmm0
	jmp loop_16
	align 16
loop_16:                              ;; Keep four running sets of extremes, one for each load.
	take_4 xmm0, [esi]
	take_4 xmm1, [esi + 16]
	prefetcht0 byte ptr [esi + 80h]
	take_4 xmm2, [esi + 32]
	take_4 xmm3, [esi + 48]
	prefetcht0 byte ptr [esi + 0a0h]
	add esi, 64
	sub eax, 16
	jge loop_16
	take_4 xmm0, xmm2
	take_4 xmm1, xmm3
	take_4 xmm0, xmm1
last_15:                              ;; Process any complete groups of four before the final single elements.
	add eax, 12			; 16 too many were taken off: now it is the number of elements left, less 4
	jl last_3
loop_4:
	take_4 xmm0, [esi]
	add esi, 16
	sub eax, 4
	jge loop_4
last_3:
	add eax, 4
	;; the four partial results become one; the flags are still those of the number of elements left
reduce:
	movaps xmm1, xmm0
	shufps xmm0, xmm0, 0eeh
	take_4 xmm1, xmm0
	movss xmm0, xmm1
	shufps xmm1, xmm1, 55h
	take_1 xmm0, xmm1
	jle store
loop_last:
	take_1 xmm0, [esi]
	add esi, 4
	dec eax
	jg loop_last
store:
	movss [edi], xmm0
	pop edi
	pop esi
	ret
	;; not at a multiple of 4, so no single elements would bring it to one of 16: groups of 4 with unaligned loads
unaligned:
	sub eax, 4
	jl last_3
loop_4_unaligned:
	movups xmm1, [esi]
	add esi, 16
	take_4 xmm0, xmm1
	sub eax, 4
	jge loop_4_unaligned
	jmp last_3
name	endp
	endm

; Of two doubles with equal high halves: the one at esi + at takes the place of the best low half (edi), unless `keeps_best` jumps. Goes on at next.
compare_low_half macro half, at, keeps_best, next
	mov half, [esi + at]
	cmp edi, half
	keeps_best next
	mov edi, half
	jmp next
	endm

; Makes a function that stores the smallest or largest double in *result.
; void name(const double *vector, int count, double *result)
; It compares the two 32-bit halves as integers, high half first. It treats -0 as smaller than +0.
; A negative sign wins for the minimum and a positive sign for the maximum. Until that sign appears, the smaller magnitude wins. The minimum
; uses a signed comparison of the high halves (jl) so a negative candidate beats any positive one. The maximum uses an unsigned comparison (jb)
; so a positive candidate beats any negative one.
; Once the best value has the winning sign, if_winning_sign selects the loop that keeps the larger magnitude. This loop uses unsigned
; comparisons for the minimum (ja) and signed comparisons for the maximum (jg).
; if_worse and if_worse_2 skip a worse candidate in the first and second loops. If the high halves are equal, both loops compare the low ones as
; unsigned integers.
extreme_64f	macro name, if_winning_sign, if_worse, if_worse_2
	public name
name	proc near
vector	textequ <[esp + depth + 4]>
count	textequ <[esp + depth + 8]>
result	textequ <[esp + depth + 12]>
	push ebx
	push ecx
	push edx
	push esi
	push edi
	push ebp
	xor edx, edx
	xor edi, edi
depth = 24
	mov esi, vector
	mov eax, count
	mov ebp, result
	add esi, 8
	dec eax
	jl store
	;; edx:edi is the best element so far, esi is 8 bytes ahead
	mov edi, [esi - 8]
	mov edx, [esi - 4]
	je store
	and edx, edx
	if_winning_sign winning
	sub eax, 4
	jl rest
	jmp loop_4
	align 16
loop_4:
	mov ebx, [esi + 4]
	cmp edx, ebx
	if_worse one_1
	je equal_1
	mov edi, [esi]
	mov edx, ebx
one_1:
	mov ecx, [esi + 12]
	cmp edx, ecx
	if_worse one_2
	je equal_2
	mov edi, [esi + 8]
	mov edx, ecx
one_2:
	mov ebx, [esi + 20]
	cmp edx, ebx
	if_worse one_3
	je equal_3
	mov edi, [esi + 16]
	mov edx, ebx
one_3:
	mov ecx, [esi + 28]
	cmp edx, ecx
	if_worse one_4
	je equal_4
	mov edi, [esi + 24]
	mov edx, ecx
	;; if the best element has the winning sign now, the same four are looked at once more in the other loop, since with that sign the larger
	;; magnitude wins
one_4:
	and edx, edx
	if_winning_sign winning_loop_4
	add esi, 32
	sub eax, 4
	jge loop_4
rest:
	add eax, 4
	jle store
loop_1:
	mov ecx, [esi]
	mov ebx, [esi + 4]
	and ebx, ebx
	if_winning_sign near ptr winning_loop_1
	cmp edx, ebx
	if_worse one_5
	je equal_5
	mov edi, ecx
	mov edx, ebx
one_5:
	add esi, 8
	dec eax
	jg loop_1
	jmp near ptr store
	;; an element of the sign that wins was found: only such elements can be better, and they are when their bits are the larger number
winning:
	sub eax, 4
	jl winning_rest
	jmp winning_loop_4
	align 16
winning_loop_4:
	mov ebx, [esi + 4]
	cmp edx, ebx
	if_worse_2 winning_1
	je winning_equal_1
	mov edi, [esi]
	mov edx, ebx
winning_1:
	mov ecx, [esi + 12]
	cmp edx, ecx
	if_worse_2 winning_2
	je winning_equal_2
	mov edi, [esi + 8]
	mov edx, ecx
winning_2:
	mov ebx, [esi + 20]
	cmp edx, ebx
	if_worse_2 winning_3
	je winning_equal_3
	mov edi, [esi + 16]
	mov edx, ebx
winning_3:
	mov ecx, [esi + 28]
	cmp edx, ecx
	if_worse_2 winning_4
	je winning_equal_4
	mov edi, [esi + 24]
	mov edx, ecx
winning_4:
	add esi, 32
	sub eax, 4
	jge winning_loop_4
winning_rest:
	add eax, 4
	jle store
winning_loop_1:
	mov ecx, [esi]
	mov ebx, [esi + 4]
	cmp edx, ebx
	if_worse_2 winning_5
	je winning_equal_5
	mov edi, ecx
	mov edx, ebx
winning_5:
	add esi, 8
	dec eax
	jg winning_loop_1
store:
	mov [ebp], edi
	mov [ebp + 4], edx
	pop ebp
	pop edi
	pop esi
	pop edx
	pop ecx
	pop ebx
	ret
	;; the high halves are equal, the low ones decide
equal_1:
	compare_low_half ebx, 0, jbe, one_1
equal_2:
	compare_low_half ecx, 8, jbe, one_2
equal_3:
	compare_low_half ebx, 16, jbe, one_3
equal_4:
	compare_low_half ecx, 24, jbe, one_4
equal_5:
	cmp edi, ecx
	jbe one_5
	mov edi, ecx
	jmp one_5
winning_equal_1:
	compare_low_half ebx, 0, jae, winning_1
winning_equal_2:
	compare_low_half ecx, 8, jae, winning_2
winning_equal_3:
	compare_low_half ebx, 16, jae, winning_3
winning_equal_4:
	compare_low_half ecx, 24, jae, winning_4
winning_equal_5:
	cmp edi, ecx
	jae winning_5
	mov edi, ecx
	jmp winning_5
name	endp
	endm

; Makes a function that stores the smallest or largest short in *result. take (pminsw or pmaxsw) compares four elements at once.
; void name(const short *vector, int count, short *result)
extreme_16s	macro name, take
	public name
name	proc near
vector	textequ <[esp + depth + 4]>
count	textequ <[esp + depth + 8]>
result	textequ <[esp + depth + 12]>
	push esi
	push edi
depth = 8
	mov esi, vector
	mov eax, count
	mov edi, result
	;; four results in one register, all of them the first element at the beginning. Single elements up to a multiple of 8
	pinsrw mm0, [esi], 0
	pshufw mm0, mm0, 0
	test esi, 2
	je at_2
	add esi, 2
	dec eax
	jle reduce
at_2:
	movq mm1, mm0
loop_1:
	test esi, 6
	je aligned
	pinsrw mm1, [esi], 0
	add esi, 2
	take mm0, mm1
	dec eax
	jle reduce
	jmp loop_1
aligned:
	;; 16 elements at a time, with four such registers, which become one after the loop
	sub eax, 16
	jl last_15
	movq mm1, mm0
	movq mm2, mm0
	movq mm3, mm0
	jmp loop_16
	align 16
loop_16:
	take mm0, [esi]
	take mm1, [esi + 8]
	take mm2, [esi + 16]
	take mm3, [esi + 24]
	add esi, 32
	sub eax, 16
	prefetcht0 byte ptr [esi + 64]
	jge loop_16
	take mm0, mm2
	take mm1, mm3
	take mm0, mm1
last_15:
	add eax, 16
	jle reduce
	sub eax, 4
	jl last_3
loop_4:
	take mm0, [esi]
	add esi, 8
	sub eax, 4
	jge loop_4
last_3:
	add eax, 4
	jle reduce
	movq mm1, mm0
loop_last:
	pinsrw mm1, [esi], 0
	add esi, 2
	take mm0, mm1
	dec eax
	jg loop_last
reduce:
	;; the four results become one: the upper two against the lower two, then these against each other
	movq mm1, mm0
	punpckhdq mm0, mm0
	take mm1, mm0
	movq mm0, mm1
	psrld mm1, 16
	take mm0, mm1
	movd eax, mm0
	emms
	mov [edi], ax
	pop edi
	pop esi
	ret
name	endp
	endm

_TEXT	segment para public 'CODE'

; Stores the smallest float in *result. The vector must contain at least one element.
; @asm 0x36bcb0
	extreme_32f _vector_smallest_float, minss, minps
	align 16

; Stores the smallest of the vector's doubles in *result. An empty vector gives zero.
; @asm 0x36bda0
	extreme_64f _vector_smallest_double, jl, jl, ja

_TEXT	ends

; In the original this is another object file.
_TEXT$2	segment para public 'CODE'

; Stores the smallest short in *result. The vector must contain at least one element.
; @asm 0x36bfa0
	extreme_16s _vector_smallest_short, pminsw

_TEXT$2	ends

; In the original this is another object file.
_TEXT$3	segment para public 'CODE'

; Stores the largest float in *result. The vector must contain at least one element.
; @asm 0x36c070
	extreme_32f _vector_largest_float, maxss, maxps
	align 16

; Stores the largest of the vector's doubles in *result. An empty vector gives zero.
; @asm 0x36c160
	extreme_64f _vector_largest_double, jge, jb, jg
	align 16

; Stores the largest short in *result. The vector must contain at least one element.
; @asm 0x36c360
	extreme_16s _vector_largest_short, pmaxsw

_TEXT$3	ends
	end
