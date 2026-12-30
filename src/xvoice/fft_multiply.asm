; Intel's signal processing library: two products of vectors for the Fourier transform. scale_floats multiplies a vector by a number,
; multiply_complex two complex vectors with each other.
; Hand-written assembly: MASM's filler in front of the loops, loops that run backward with ecx as counter and index, no saved frame.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

; Loads four complex numbers from index ecx of a vector on: their real parts to re, their imaginary parts to im. t is lost.
load_complex_4 macro vector, re, im, t
	movlps re, qword ptr [vector + ecx*8]
	movhps re, qword ptr [vector + ecx*8 + 8]
	movaps im, re
	movlps t, qword ptr [vector + ecx*8 + 16]
	movhps t, qword ptr [vector + ecx*8 + 24]
	shufps re, t, 88h
	shufps im, t, 0ddh
	endm

; Multiplies four complex numbers of a (edx) and b (ebx), from index ecx on, and writes them to the same places at eax. In memory each
; number has its real part first; for the multiplication the real parts are separate from the imaginary parts.
; ahead: how many bytes ahead a cache line is fetched, 0 for none; store_4: how the result is written.
multiply_4 macro ahead, store_4
	if ahead
	prefetcht0 byte ptr [ebx + ecx*8 - ahead]
	prefetcht0 byte ptr [edx + ecx*8 - ahead]
	endif
	load_complex_4 ebx, xmm0, xmm1, xmm2
	movaps xmm2, xmm0
	load_complex_4 edx, xmm3, xmm4, xmm5
	mulps xmm0, xmm3
	mulps xmm3, xmm1
	mulps xmm1, xmm4
	mulps xmm2, xmm4
	subps xmm0, xmm1
	addps xmm2, xmm3
	movaps xmm1, xmm0
	unpcklps xmm0, xmm2
	store_4 xmm0, 0
	unpckhps xmm1, xmm2
	store_4 xmm1, 16
	endm

store_halves macro x, at
	movlps qword ptr [eax + ecx*8 + at], x
	movhps qword ptr [eax + ecx*8 + at + 8], x
	endm

store_around_cache macro x, at
	movntps [eax + ecx*8 + at], x
	endm

_TEXT	segment para public 'CODE'

; Multiplies a vector by a number, from its end to its beginning. Single elements come first, until the end of the rest is at a multiple of
; 16, then 8 at a time. A count of 0 changes nothing.
; void scale_floats(float factor, float *vector, int count)
; @asm 0x365700
	public _scale_floats
_scale_floats	proc near
factor	textequ <[esp + 4]>
vector	textequ <[esp + 8]>
count	textequ <[esp + 12]>
	mov eax, vector
	mov ecx, count
	movss xmm7, factor
	shufps xmm7, xmm7, 0
	lea edx, [eax + ecx*4]
	test edx, 0fh
	jne next_one
aligned:
	sub ecx, 8
	jl rest
	cmp ecx, 1000h
	jge loop_long
	align 16
loop_8:
	movaps xmm0, [eax + ecx*4]
	mulps xmm0, xmm7
	movaps xmm1, [eax + ecx*4 + 16]
	mulps xmm1, xmm7
	movaps [eax + ecx*4], xmm0
	movaps [eax + ecx*4 + 16], xmm1
	sub ecx, 8
	jge loop_8
	jmp rest
	align 16
loop_long:			; from 4104 floats on with unaligned moves, though the address is aligned, as in the original
	movups xmm0, [eax + ecx*4]
	mulps xmm0, xmm7
	movups xmm1, [eax + ecx*4 + 16]
	mulps xmm1, xmm7
	movups [eax + ecx*4], xmm0
	movups [eax + ecx*4 + 16], xmm1
	sub ecx, 8
	jge loop_long
rest:
	add ecx, 7
	jl done
one:
	movss xmm0, dword ptr [eax + ecx*4]
	mulss xmm0, xmm7
	lea edx, [eax + ecx*4]
	movss dword ptr [eax + ecx*4], xmm0
	test edx, 0fh
	je aligned
next_one:
	dec ecx
	jge one
done:
	ret
_scale_floats	endp

	align 16
; Multiplies two vectors of complex numbers element by element, from the end to the beginning; `dest` may be `a` or `b`. Fewer than 516
; elements go plainly, 516 and more with prefetch. These go around the cache if the end of `dest` is at a multiple of 16 and `dest` is not `b`; whether
; it is `a` is not asked, which only costs time. Nothing calls it.
;
; void multiply_complex(const complex *a, const complex *b, complex *dest, int count)
; @asm 0x365790
	public _multiply_complex
_multiply_complex	proc near
a	textequ <[esp + 8]>
b	textequ <[esp + 12]>
dest	textequ <[esp + 16]>
count	textequ <[esp + 20]>
	push ebx
	mov edx, a
	mov ebx, b
	mov eax, dest
	mov ecx, count
	sub ecx, 4
	jl rest
	cmp ecx, 200h
	jl loop_short
	cmp eax, ebx
	je loop_long
	lea eax, [eax + ecx*8]
	test eax, 0fh
	mov eax, dest
	jne loop_long
	jmp loop_streaming
	align 16
loop_short:
	multiply_4 0, store_halves
	sub ecx, 4
	jge loop_short
	jmp rest
	align 16
loop_long:
	multiply_4 64, store_halves
	sub ecx, 4
	jge loop_long
	jmp rest
	align 16
loop_streaming:
	multiply_4 32, store_around_cache
	sub ecx, 4
	jge loop_streaming
	sfence
rest:
	add ecx, 3
	jl done
one:
	movss xmm0, dword ptr [ebx + ecx*8]
	movss xmm1, dword ptr [edx + ecx*8]
	mulss xmm0, xmm1
	movss xmm2, dword ptr [ebx + ecx*8 + 4]
	mulss xmm1, xmm2
	movss xmm3, dword ptr [edx + ecx*8 + 4]
	mulss xmm2, xmm3
	mulss xmm3, dword ptr [ebx + ecx*8]
	subss xmm0, xmm2
	addss xmm1, xmm3
	movss dword ptr [eax + ecx*8], xmm0
	movss dword ptr [eax + ecx*8 + 4], xmm1
	dec ecx
	jge one
done:
	pop ebx
	ret
_multiply_complex	endp

_TEXT	ends
	end
