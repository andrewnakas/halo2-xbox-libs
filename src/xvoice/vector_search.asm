; Intel's signal processing library: the smallest or largest element of a vector, and the index of an element of known value. Three macros
; make the first ones: extreme_16s (MMX) and extreme_32f (SSE) for whole blocks (.._of_blocks), index_of_extreme (.._x87, with `fcomi`) for
; value and index.
; Hand-written assembly: `nop`s after `align` shift the loops, an MMX comparison loop without an end condition, x87 values kept on the
; stack over a jump into the middle of the loop.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _g_first_set_bits:dword	; index of the lowest bit that is set, for 4 bits

; int name(const short *vector, int count): count is a multiple of 16 and not 0; take: pminsw or pmaxsw. Both halves of the result hold the
; element
extreme_16s	macro name, take
	public name
name	proc near
vector	textequ <[esp + depth + 4]>
count	textequ <[esp + depth + 8]>
depth = 0
	mov eax, vector
	mov ecx, count
	movq mm0, [eax]
	movq mm1, [eax + 8]
	movq mm2, [eax + 16]
	movq mm3, [eax + 24]
	add eax, 32
	sub ecx, 16
	je last
loop_16:
	movq mm4, [eax]
	movq mm5, [eax + 8]
	movq mm6, [eax + 16]
	movq mm7, [eax + 24]
	prefetchnta byte ptr [eax + 64]
	take mm0, mm4
	add eax, 32
	sub ecx, 16
	take mm1, mm5
	take mm2, mm6
	take mm3, mm7
	jne loop_16
	;; the least or largest of the four in every place, by three turns
last:
	take mm0, mm1
	take mm2, mm3
	take mm0, mm2
	movq mm2, mm0
	pshufw mm2, mm2, 93h
	take mm0, mm2
	pshufw mm2, mm2, 93h
	take mm0, mm2
	pshufw mm2, mm2, 93h
	take mm0, mm2
	movd eax, mm0
	emms
	ret
name	endp
	endm

; float name(const float *vector, int count): count is a multiple of 8 and not 0, vector at a multiple of 16 bytes; take: minps or maxps
extreme_32f	macro name, take
	public name
name	proc near
vector	textequ <[esp + depth + 4]>
count	textequ <[esp + depth + 8]>
result	textequ <[esp + depth - 4]>
	sub esp, 4
depth = 4
	mov eax, vector
	mov ecx, count
	movaps xmm0, [eax]
	movaps xmm1, [eax + 16]
	add eax, 32
	sub ecx, 8
	je last
loop_8:
	movaps xmm2, [eax]
	movaps xmm3, [eax + 16]
	prefetchnta byte ptr [eax + 64]
	take xmm0, xmm2
	add eax, 32
	sub ecx, 8
	take xmm1, xmm3
	jne loop_8
last:
	take xmm0, xmm1
	movaps xmm1, xmm0
	shufps xmm1, xmm1, 93h
	take xmm0, xmm1
	shufps xmm1, xmm1, 93h
	take xmm0, xmm1
	shufps xmm1, xmm1, 93h
	take xmm0, xmm1
	movss result, xmm0
	fld dword ptr result
	add esp, 4
	ret
name	endp
	endm

; kind name(const kind *vector, int count, int *index): returns the smallest (better_if: jb) or largest (ja) element, which stays on the x87
; stack; index gets the place of the first one. count is at least 1
index_of_extreme	macro name, better_if, kind, bytes, shift
	public name
name	proc near
vector	textequ <[esp + depth + 4]>
count	textequ <[esp + depth + 8]>
index	textequ <[esp + depth + 12]>
depth = 0
	mov edx, count
	mov ecx, vector
	shl edx, shift
	add ecx, edx
	neg edx
	mov eax, edx
	fld kind ptr [ecx + edx]
	add edx, bytes
	je last
	jmp loop_1
	align 16
	nop
	nop
	nop
better:
	mov eax, edx
	add edx, bytes
	fstp st(0)
	fld kind ptr [ecx + eax]
	je last
loop_1:
	fld kind ptr [ecx + edx]
	fcomip st, st(1)
	better_if better
	add edx, bytes
	jne loop_1
	;; eax: offset of the best element from the end of the vector
last:
	mov edx, count
	neg eax
	sar eax, shift
	sub edx, eax
	mov ecx, index
	mov [ecx], edx
	ret
name	endp
	endm

_TEXT	segment para public 'CODE'
	nop
	nop

; the smallest
; @asm 0x366ba2
	extreme_16s _smallest_short_of_blocks, pminsw
	align 16
	nop
	nop

; the largest
; @asm 0x366c12
	extreme_16s _largest_short_of_blocks, pmaxsw
	align 16
	nop
	nop
	nop

; int find_short(const short *vector, short value): index of the first element equal to value, which must be there: the search
; has no other end, and 16 elements are read at a time
; @asm 0x366c83
	public _find_short
_find_short	proc near
vector	textequ <[esp + depth + 4]>
value	textequ <[esp + depth + 8]>
depth = 0
	mov eax, vector
	movd mm0, value
	xor ecx, ecx
	pshufw mm0, mm0, 0
loop_16:
	movq mm1, [eax + ecx*2]
	movq mm2, [eax + ecx*2 + 8]
	pcmpeqw mm1, mm0
	pcmpeqw mm2, mm0
	movq mm3, [eax + ecx*2 + 16]
	movq mm4, [eax + ecx*2 + 24]
	por mm1, mm2
	pcmpeqw mm3, mm0
	pcmpeqw mm4, mm0
	por mm3, mm4
	por mm1, mm3
	pmovmskb edx, mm1
	test edx, edx
	jne found
	add ecx, 16
	jmp loop_16
	; which 8 bytes?
found:
	movq mm1, [eax + ecx*2]
	movq mm2, [eax + ecx*2 + 8]
	pcmpeqw mm1, mm0
	pcmpeqw mm2, mm0
	movq mm3, [eax + ecx*2 + 16]
	movq mm4, [eax + ecx*2 + 24]
	pcmpeqw mm3, mm0
	pmovmskb edx, mm1
	pcmpeqw mm4, mm0
	test edx, edx
	jne in_first
	pmovmskb edx, mm2
	test edx, edx
	jne in_second
	pmovmskb edx, mm3
	test edx, edx
	jne in_third
	pmovmskb edx, mm4
	movq mm7, mm4
	add ecx, 12
	jmp in_four
in_first:
	movq mm7, mm1
	jmp in_four
in_second:
	movq mm7, mm2
	add ecx, 4
	jmp in_four
in_third:
	movq mm7, mm3
	add ecx, 8
	; mm7: all bits set in the elements that are equal
in_four:
	packsswb mm7, mm7
	psrlq mm7, 32
	lea eax, _g_first_set_bits
	pmovmskb edx, mm7
	psrld mm0, 16
	movzx edx, byte ptr [eax + edx]
	add ecx, edx
	mov eax, ecx
	emms
	ret
_find_short	endp
	align 16
	nop
	nop

; the smallest
; @asm 0x366d42
	extreme_32f _smallest_float_of_blocks, minps
	align 16
	nop

; the largest
; @asm 0x366da1
	extreme_32f _largest_float_of_blocks, maxps
	align 16
	nop
	nop
	nop

; int find_dword(const long *vector, long value): index of the first element of 4 bytes equal to value, which must be there, as for find_short;
; 8 elements are read at a time. Also for float vectors, since it compares the bits
; @asm 0x366e03
	public _find_dword
_find_dword	proc near
vector	textequ <[esp + depth + 4]>
value	textequ <[esp + depth + 8]>
depth = 0
	mov eax, vector
	movd mm0, value
	xor ecx, ecx
	punpckldq mm0, mm0
loop_8:
	movq mm1, [eax + ecx*4]
	movq mm2, [eax + ecx*4 + 8]
	pcmpeqd mm1, mm0
	pcmpeqd mm2, mm0
	movq mm3, [eax + ecx*4 + 16]
	movq mm4, [eax + ecx*4 + 24]
	por mm1, mm2
	pcmpeqd mm3, mm0
	pcmpeqd mm4, mm0
	por mm3, mm4
	por mm1, mm3
	pmovmskb edx, mm1
	test edx, edx
	jne found
	add ecx, 8
	jmp loop_8
	; which 8 bytes?
found:
	movq mm1, [eax + ecx*4]
	movq mm2, [eax + ecx*4 + 8]
	pcmpeqd mm1, mm0
	pcmpeqd mm2, mm0
	movq mm3, [eax + ecx*4 + 16]
	movq mm4, [eax + ecx*4 + 24]
	pcmpeqd mm3, mm0
	pmovmskb edx, mm1
	pcmpeqd mm4, mm0
	test edx, edx
	jne in_first
	pmovmskb edx, mm2
	test edx, edx
	jne in_second
	pmovmskb edx, mm3
	test edx, edx
	jne in_third
	pmovmskb edx, mm4
	movq mm7, mm4
	add ecx, 6
	jmp in_two
in_first:
	movq mm7, mm1
	jmp in_two
in_second:
	movq mm7, mm2
	add ecx, 2
	jmp in_two
in_third:
	movq mm7, mm3
	add ecx, 4
in_two:
	packssdw mm7, mm7
	packsswb mm7, mm7
	lea eax, _g_first_set_bits
	pmovmskb edx, mm7
	and edx, 3
	movzx edx, byte ptr [eax + edx]
	add ecx, edx
	mov eax, ecx
	emms
	ret
_find_dword	endp

; the smallest float
; @asm 0x366eb4
	index_of_extreme _find_smallest_float_x87, jb, dword, 4, 2

; the largest float
; @asm 0x366efd
	index_of_extreme _find_largest_float_x87, ja, dword, 4, 2

; the smallest double
; @asm 0x366f4d
	index_of_extreme _find_smallest_double_x87, jb, qword, 8, 3

; the largest double
; @asm 0x366f9d
	index_of_extreme _find_largest_double_x87, ja, qword, 8, 3

_TEXT	ends
	end
