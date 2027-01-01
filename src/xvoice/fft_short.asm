; Intel's signal processing library: the Fourier transforms of 1, 2, 4 and 8 numbers, written out. fft_split_..: complex numbers, real and
; imaginary parts in two arrays; begin with fft_split_forward_4. fft_real_..: 2, 4 or 8 real numbers and the packed half of their spectrum;
; begin with fft_real_forward_4 (a single number: fft_real.asm).
; scaled: the result is multiplied by a factor; without one, forward and inverse together multiply by the length. Each may work in place.
;
; Output of Intel's C compiler, not of VC and not written by hand: every function aligns the stack to 16 through ebx (`push ebx; mov ebx, esp;
; and esp, -16`), also those that keep nothing there, and reads its arguments at [ebx + 8] on; `sub esp, 12` after one saved register only keeps the
; alignment. The code copies values between registers with `movss` and interleaves the stores with the sums.
; So it is here as assembly with the compiler's own registers.
;
; A transform of four begins with a0 +- a2 and a1 +- a3; forward, element 1 is (a0 - a2) - i (a1 - a3), inverse with + i.
; A transform of eight does this twice. fft_split_.. keeps the results in the destination: that of elements 0, 2, 4, 6 as results 0, 2, 1, 3 at
; places 0, 2, 4, 6, and that of elements 1, 3, 5, 7 in the same order at places 1, 3, 5, 7. Then result k of the odd ones is turned by k
; eighths of a circle, clockwise forward and the other way for the inverse; for k = 1 and 3 that is the sum and the difference of its real and
; its imaginary part, times sqrt(0.5) or -sqrt(0.5). The sum with result k of the even ones is element k, the difference element k + 4.
; The spectrum of real numbers is packed as re 0, re n/2, re 1, im 1, re 2, im 2, ..

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _g_minus_root_half:dword	; -sqrt(0.5)
	extern _g_root_half:dword	; sqrt(0.5)
	extern _g_minus_root_two:dword	; -sqrt(2)
	extern _g_root_two:dword	; sqrt(2)
	include ipps_filler.inc

_TEXT	segment para public 'CODE'

; Copies one number: the transform of length 1.
; void fft_split_1(const float *from_re, const float *from_im, float *to_re, float *to_im)
; @asm 0x353c08 intel
	public _fft_split_1
_fft_split_1	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov ecx, from_re
	mov eax, to_re
	mov edx, to_im
	mov ecx, [ecx]
	mov [eax], ecx
	mov eax, from_im
	mov eax, [eax]
	mov [edx], eax
	mov esp, ebx
	pop ebx
	ret
_fft_split_1	endp
	fill 2

; Multiplies one number by the factor: the transform of length 1.
; void fft_split_scaled_1(const float *from_re, const float *from_im, float *to_re, float *to_im, float factor)
; @asm 0x353c28 intel
	public _fft_split_scaled_1
_fft_split_scaled_1	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
factor	textequ <[ebx + 24]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov edx, from_re
	mov ecx, to_re
	mov eax, to_im
	movss xmm1, factor
	movss xmm0, [edx]
	mulss xmm0, xmm1
	mov edx, from_im
	movss [ecx], xmm0
	movss xmm2, [edx]
	mulss xmm2, xmm1
	movss [eax], xmm2
	mov esp, ebx
	pop ebx
	ret
_fft_split_scaled_1	endp
	fill 13

; Transforms two numbers: their sum and their difference, the same in both directions.
; void fft_split_2(const float *from_re, const float *from_im, float *to_re, float *to_im)
; @asm 0x353c68 intel
	public _fft_split_2
_fft_split_2	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov edx, from_re
	mov eax, from_im
	movss xmm3, [edx + 4]
	movss xmm6, [eax + 4]
	movss xmm0, [edx]
	subss xmm0, xmm3
	mov ecx, to_re
	movss [ecx + 4], xmm0
	movss xmm4, [edx]
	addss xmm4, xmm3
	movss [ecx], xmm4
	movss xmm5, [eax]
	subss xmm5, xmm6
	mov edx, to_im
	movss [edx + 4], xmm5
	movss xmm7, [eax]
	addss xmm7, xmm6
	movss [edx], xmm7
	mov esp, ebx
	pop ebx
	ret
_fft_split_2	endp
	fill 14

; Scales the sum and difference of two complex inputs stored as separate real and imaginary arrays.
; void fft_split_scaled_2(const float *from_re, const float *from_im, float *to_re, float *to_im, float factor)
; @asm 0x353cc8 intel
	public _fft_split_scaled_2
_fft_split_scaled_2	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
factor	textequ <[ebx + 24]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov edx, from_re
	mov eax, from_im
	movss xmm7, factor
	movss xmm3, [edx + 4]
	movss xmm6, [eax + 4]
	movss xmm0, [edx]
	subss xmm0, xmm3
	mulss xmm0, xmm7
	mov ecx, to_re
	movss [ecx + 4], xmm0
	movss xmm4, [edx]
	addss xmm4, xmm3
	mulss xmm4, xmm7
	movss [ecx], xmm4
	movss xmm5, [eax]
	subss xmm5, xmm6
	mulss xmm5, xmm7
	mov edx, to_im
	movss [edx + 4], xmm5
	movss xmm1, [eax]
	addss xmm1, xmm6
	mulss xmm1, xmm7
	movss [edx], xmm1
	mov esp, ebx
	pop ebx
	ret
_fft_split_scaled_2	endp
	fill 9

; Computes a forward FFT of four complex numbers in separate real and imaginary arrays.
; void fft_split_forward_4(const float *from_re, const float *from_im, float *to_re, float *to_im)
; @asm 0x353d38 intel
	public _fft_split_forward_4
_fft_split_forward_4	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov ecx, from_re
	mov eax, to_re
	mov edx, to_im
	movss xmm1, [ecx]
	movss xmm6, [ecx + 8]
	movss xmm4, xmm1
	addss xmm4, xmm6
	subss xmm1, xmm6
	movss xmm0, [ecx + 4]
	movss xmm7, [ecx + 12]
	movss xmm3, xmm0
	addss xmm3, xmm7
	subss xmm0, xmm7
	movss xmm2, xmm4
	addss xmm2, xmm3
	subss xmm4, xmm3
	mov ecx, from_im
	movss [eax], xmm2
	movss [eax + 8], xmm4
	movss xmm5, [ecx]
	movss xmm2, [ecx + 8]
	movss xmm4, xmm5
	addss xmm4, xmm2
	subss xmm5, xmm2
	movss xmm3, [ecx + 4]
	movss xmm2, [ecx + 12]
	movss xmm6, xmm3
	addss xmm6, xmm2
	subss xmm3, xmm2
	movss xmm2, xmm4
	addss xmm2, xmm6
	movss [edx], xmm2
	subss xmm4, xmm6
	movss xmm2, xmm1
	movss [edx + 8], xmm4
	addss xmm2, xmm3
	subss xmm1, xmm3
	movss [eax + 4], xmm2
	movss [eax + 12], xmm1
	movss xmm1, xmm5
	subss xmm1, xmm0
	addss xmm0, xmm5
	movss [edx + 4], xmm1
	movss [edx + 12], xmm0
	mov esp, ebx
	pop ebx
	ret
_fft_split_forward_4	endp
	fill 14

; Computes an unscaled inverse FFT of four complex numbers in separate real and imaginary arrays.
; void fft_split_inverse_4(const float *from_re, const float *from_im, float *to_re, float *to_im)
; @asm 0x353e08 intel
	public _fft_split_inverse_4
_fft_split_inverse_4	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov ecx, from_re
	mov eax, to_re
	mov edx, to_im
	movss xmm1, [ecx]
	movss xmm6, [ecx + 8]
	movss xmm4, xmm1
	addss xmm4, xmm6
	subss xmm1, xmm6
	movss xmm0, [ecx + 4]
	movss xmm7, [ecx + 12]
	movss xmm3, xmm0
	addss xmm3, xmm7
	subss xmm0, xmm7
	movss xmm2, xmm4
	addss xmm2, xmm3
	subss xmm4, xmm3
	mov ecx, from_im
	movss [eax], xmm2
	movss [eax + 8], xmm4
	movss xmm5, [ecx]
	movss xmm2, [ecx + 8]
	movss xmm4, xmm5
	addss xmm4, xmm2
	subss xmm5, xmm2
	movss xmm3, [ecx + 4]
	movss xmm2, [ecx + 12]
	movss xmm6, xmm3
	addss xmm6, xmm2
	subss xmm3, xmm2
	movss xmm2, xmm4
	addss xmm2, xmm6
	movss [edx], xmm2
	subss xmm4, xmm6
	movss xmm2, xmm1
	movss [edx + 8], xmm4
	subss xmm2, xmm3
	addss xmm1, xmm3
	movss [eax + 4], xmm2
	movss [eax + 12], xmm1
	movss xmm1, xmm0
	addss xmm1, xmm5
	subss xmm5, xmm0
	movss [edx + 4], xmm1
	movss [edx + 12], xmm5
	mov esp, ebx
	pop ebx
	ret
_fft_split_inverse_4	endp
	fill 14

; Computes a scaled forward FFT of four complex numbers in separate real and imaginary arrays.
; void fft_split_forward_scaled_4(const float *from_re, const float *from_im, float *to_re, float *to_im, float factor)
; @asm 0x353ed8 intel
	public _fft_split_forward_scaled_4
_fft_split_forward_scaled_4	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
factor	textequ <[ebx + 24]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov ecx, from_re
	mov eax, to_re
	mov edx, to_im
	movss xmm7, factor
	movss xmm1, [ecx]
	movss xmm2, [ecx + 8]
	movss xmm4, xmm1
	addss xmm4, xmm2
	mulss xmm4, xmm7
	subss xmm1, xmm2
	mulss xmm1, xmm7
	movss xmm0, [ecx + 4]
	movss xmm2, [ecx + 12]
	movss xmm3, xmm0
	addss xmm3, xmm2
	mulss xmm3, xmm7
	subss xmm0, xmm2
	mulss xmm0, xmm7
	movss xmm2, xmm4
	addss xmm2, xmm3
	movss [eax], xmm2
	subss xmm4, xmm3
	mov ecx, from_im
	movss [eax + 8], xmm4
	movss xmm6, [ecx]
	movss xmm2, [ecx + 8]
	movss xmm5, xmm6
	addss xmm5, xmm2
	mulss xmm5, xmm7
	subss xmm6, xmm2
	mulss xmm6, xmm7
	movss xmm4, [ecx + 4]
	movss xmm2, [ecx + 12]
	movss xmm3, xmm4
	addss xmm3, xmm2
	mulss xmm3, xmm7
	subss xmm4, xmm2
	mulss xmm4, xmm7
	movss xmm2, xmm5
	addss xmm2, xmm3
	subss xmm5, xmm3
	movss [edx], xmm2
	movss xmm2, xmm1
	addss xmm2, xmm4
	movss [edx + 8], xmm5
	subss xmm1, xmm4
	movss [eax + 4], xmm2
	movss [eax + 12], xmm1
	movss xmm1, xmm6
	subss xmm1, xmm0
	addss xmm0, xmm6
	movss [edx + 4], xmm1
	movss [edx + 12], xmm0
	mov esp, ebx
	pop ebx
	ret
_fft_split_forward_scaled_4	endp
	fill 9

; Computes a scaled inverse FFT of four complex numbers in separate real and imaginary arrays.
; void fft_split_inverse_scaled_4(const float *from_re, const float *from_im, float *to_re, float *to_im, float factor)
; @asm 0x353fc8 intel
	public _fft_split_inverse_scaled_4
_fft_split_inverse_scaled_4	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
factor	textequ <[ebx + 24]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov ecx, from_re
	mov eax, to_re
	mov edx, to_im
	movss xmm7, factor
	movss xmm1, [ecx]
	movss xmm2, [ecx + 8]
	movss xmm4, xmm1
	addss xmm4, xmm2
	mulss xmm4, xmm7
	subss xmm1, xmm2
	mulss xmm1, xmm7
	movss xmm0, [ecx + 4]
	movss xmm2, [ecx + 12]
	movss xmm3, xmm0
	addss xmm3, xmm2
	mulss xmm3, xmm7
	subss xmm0, xmm2
	mulss xmm0, xmm7
	movss xmm2, xmm4
	addss xmm2, xmm3
	movss [eax], xmm2
	subss xmm4, xmm3
	mov ecx, from_im
	movss [eax + 8], xmm4
	movss xmm6, [ecx]
	movss xmm2, [ecx + 8]
	movss xmm5, xmm6
	addss xmm5, xmm2
	mulss xmm5, xmm7
	subss xmm6, xmm2
	mulss xmm6, xmm7
	movss xmm4, [ecx + 4]
	movss xmm2, [ecx + 12]
	movss xmm3, xmm4
	addss xmm3, xmm2
	mulss xmm3, xmm7
	subss xmm4, xmm2
	mulss xmm4, xmm7
	movss xmm2, xmm5
	addss xmm2, xmm3
	subss xmm5, xmm3
	movss [edx], xmm2
	movss xmm2, xmm1
	subss xmm2, xmm4
	movss [edx + 8], xmm5
	addss xmm1, xmm4
	movss [eax + 4], xmm2
	movss [eax + 12], xmm1
	movss xmm1, xmm0
	addss xmm1, xmm6
	subss xmm6, xmm0
	movss [edx + 4], xmm1
	movss [edx + 12], xmm6
	mov esp, ebx
	pop ebx
	ret
_fft_split_inverse_scaled_4	endp
	fill 9

; Computes a forward FFT of eight complex numbers in separate real and imaginary arrays.
; void fft_split_forward_8(const float *from_re, const float *from_im, float *to_re, float *to_im)
; @asm 0x3540b8 intel
	public _fft_split_forward_8
_fft_split_forward_8	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	sub esp, 12
	mov ecx, from_re                  ; Transform the even inputs first, leaving the odd inputs in place for the next pass.
	mov eax, to_re
	movss xmm4, [ecx]
	movss xmm0, [ecx + 16]
	movss xmm2, xmm4
	addss xmm2, xmm0
	subss xmm4, xmm0
	movss xmm3, [ecx + 8]
	movss xmm0, [ecx + 24]
	movss xmm1, xmm3
	addss xmm1, xmm0
	subss xmm3, xmm0
	movss xmm0, xmm2
	addss xmm0, xmm1
	subss xmm2, xmm1
	mov edx, from_im
	movss [eax], xmm0
	mov edi, to_im
	movss [eax + 8], xmm2
	movss xmm2, [edx]
	movss xmm0, [edx + 16]
	movss xmm1, xmm2
	addss xmm1, xmm0
	subss xmm2, xmm0
	movss xmm0, [edx + 8]
	movss xmm5, [edx + 24]
	movss xmm6, xmm0
	addss xmm6, xmm5
	subss xmm0, xmm5
	movss xmm5, xmm1
	addss xmm5, xmm6
	subss xmm1, xmm6
	movss [edi], xmm5
	movss [edi + 8], xmm1
	movss xmm1, xmm4
	addss xmm1, xmm0
	subss xmm4, xmm0
	movss [eax + 16], xmm1
	movss xmm0, xmm2
	subss xmm0, xmm3
	movss [eax + 24], xmm4
	addss xmm3, xmm2
	movss [edi + 16], xmm0
	movss [edi + 24], xmm3
	; the elements with odd index
	movss xmm3, [ecx + 4]
	movss xmm0, [ecx + 20]
	movss xmm2, xmm3
	addss xmm2, xmm0
	subss xmm3, xmm0
	movss xmm4, [ecx + 12]
	movss xmm0, [ecx + 28]
	movss xmm1, xmm4
	addss xmm1, xmm0
	subss xmm4, xmm0
	movss xmm0, xmm2
	addss xmm0, xmm1
	movss [eax + 4], xmm0
	subss xmm2, xmm1
	movss [eax + 12], xmm2
	movss xmm2, [edx + 4]
	movss xmm0, [edx + 20]
	movss xmm1, xmm2
	addss xmm1, xmm0
	subss xmm2, xmm0
	movss xmm0, [edx + 12]
	movss xmm5, [edx + 28]
	movss xmm6, xmm0
	addss xmm6, xmm5
	subss xmm0, xmm5
	movss xmm5, xmm1
	addss xmm5, xmm6
	subss xmm1, xmm6
	movss [edi + 4], xmm5
	movss [edi + 12], xmm1
	movss xmm1, xmm3
	addss xmm1, xmm0
	subss xmm3, xmm0
	movss [eax + 20], xmm1
	movss [eax + 28], xmm3
	movss xmm3, xmm2
	subss xmm3, xmm4
	addss xmm4, xmm2
	movss [edi + 20], xmm3
	; the odd results are turned and joined with the even ones
	movss xmm2, [edi]
	movss xmm6, [edi + 4]
	movss [edi + 28], xmm4
	movss xmm1, [eax]
	movss xmm4, [eax + 4]
	movss xmm0, xmm1
	addss xmm0, xmm4
	movss xmm5, xmm2
	addss xmm5, xmm6
	subss xmm1, xmm4
	subss xmm2, xmm6
	movss xmm6, [eax + 20]
	movss xmm7, _g_root_half          ; An eighth turn clockwise gives the odd contribution to outputs 1 and 5.
	movss xmm4, xmm6
	addss xmm4, xmm3
	mulss xmm4, xmm7
	subss xmm3, xmm6
	mulss xmm3, xmm7
	movss [eax], xmm0
	movss [edi], xmm5
	movss xmm0, [eax + 16]
	movss xmm5, xmm0
	addss xmm5, xmm4
	movss xmm6, [edi + 16]
	addss xmm6, xmm3
	subss xmm0, xmm4
	movss [eax + 20], xmm0
	movss xmm0, [edi + 16]
	subss xmm0, xmm3
	movss [edi + 20], xmm0
	movss [eax + 4], xmm5
	movss [edi + 4], xmm6
	movss [eax + 16], xmm1
	movss [edi + 16], xmm2
	movss xmm2, [eax + 8]
	movss xmm4, [edi + 12]
	movss xmm1, xmm2
	addss xmm1, xmm4
	movss xmm5, [edi + 8]
	movss xmm3, [eax + 12]
	movss xmm0, xmm5
	subss xmm0, xmm3
	subss xmm2, xmm4
	addss xmm3, xmm5
	movss xmm7, [eax + 28]
	movss xmm4, [edi + 28]
	movss xmm5, _g_minus_root_half    ; Three eighths of a turn give the contribution to outputs 3 and 7.
	movss xmm6, xmm7
	subss xmm6, xmm4
	mulss xmm6, xmm5
	addss xmm7, xmm4
	mulss xmm7, xmm5
	movss [eax + 8], xmm1
	movss [edi + 8], xmm0
	movss xmm0, [eax + 24]
	movss xmm1, xmm0
	addss xmm1, xmm6
	movss xmm4, [edi + 24]
	addss xmm4, xmm7
	subss xmm0, xmm6
	movss [eax + 28], xmm0
	movss xmm0, [edi + 24]
	subss xmm0, xmm7
	movss [edi + 28], xmm0
	movss [eax + 12], xmm1
	movss [edi + 12], xmm4
	movss [eax + 24], xmm2
	movss [edi + 24], xmm3
	add esp, 12
	pop edi
	mov esp, ebx
	pop ebx
	ret
_fft_split_forward_8	endp
	fill 5

; Computes an unscaled inverse FFT of eight complex numbers in separate real and imaginary arrays.
; void fft_split_inverse_8(const float *from_re, const float *from_im, float *to_re, float *to_im)
; @asm 0x354368 intel
	public _fft_split_inverse_8
_fft_split_inverse_8	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	sub esp, 12
	mov eax, from_re                  ; Transform the even inputs first, leaving the odd inputs in place for the next pass.
	mov ecx, to_re
	movss xmm4, [eax]
	movss xmm0, [eax + 16]
	movss xmm2, xmm4
	addss xmm2, xmm0
	subss xmm4, xmm0
	movss xmm3, [eax + 8]
	movss xmm0, [eax + 24]
	movss xmm1, xmm3
	addss xmm1, xmm0
	subss xmm3, xmm0
	movss xmm0, xmm2
	addss xmm0, xmm1
	subss xmm2, xmm1
	mov edx, from_im
	movss [ecx], xmm0
	mov edi, to_im
	movss [ecx + 8], xmm2
	movss xmm2, [edx]
	movss xmm0, [edx + 16]
	movss xmm1, xmm2
	addss xmm1, xmm0
	subss xmm2, xmm0
	movss xmm0, [edx + 8]
	movss xmm5, [edx + 24]
	movss xmm6, xmm0
	addss xmm6, xmm5
	subss xmm0, xmm5
	movss xmm5, xmm1
	addss xmm5, xmm6
	subss xmm1, xmm6
	movss [edi], xmm5
	movss [edi + 8], xmm1
	movss xmm1, xmm4
	subss xmm1, xmm0
	addss xmm4, xmm0
	movss [ecx + 16], xmm1
	movss xmm0, xmm3
	addss xmm0, xmm2
	movss [ecx + 24], xmm4
	subss xmm2, xmm3
	movss [edi + 16], xmm0
	movss [edi + 24], xmm2
	; the elements with odd index
	movss xmm3, [eax + 4]
	movss xmm0, [eax + 20]
	movss xmm2, xmm3
	addss xmm2, xmm0
	subss xmm3, xmm0
	movss xmm4, [eax + 12]
	movss xmm0, [eax + 28]
	movss xmm1, xmm4
	addss xmm1, xmm0
	subss xmm4, xmm0
	movss xmm0, xmm2
	addss xmm0, xmm1
	movss [ecx + 4], xmm0
	subss xmm2, xmm1
	movss [ecx + 12], xmm2
	movss xmm2, [edx + 4]
	movss xmm0, [edx + 20]
	movss xmm1, xmm2
	addss xmm1, xmm0
	subss xmm2, xmm0
	movss xmm0, [edx + 12]
	movss xmm5, [edx + 28]
	movss xmm6, xmm0
	addss xmm6, xmm5
	subss xmm0, xmm5
	movss xmm5, xmm1
	addss xmm5, xmm6
	subss xmm1, xmm6
	movss xmm6, xmm4
	movss [edi + 4], xmm5
	addss xmm6, xmm2
	subss xmm2, xmm4
	movss [edi + 12], xmm1
	movss xmm1, xmm3
	subss xmm1, xmm0
	movss [ecx + 20], xmm1
	addss xmm3, xmm0
	movss [ecx + 28], xmm3
	; the odd results are turned and joined with the even ones
	movss xmm1, [edi]
	movss xmm5, [edi + 4]
	movss [edi + 20], xmm6
	movss xmm3, xmm1
	addss xmm3, xmm5
	movss [edi + 28], xmm2
	movss xmm4, [ecx]
	movss xmm0, [ecx + 4]
	movss xmm2, xmm4
	addss xmm2, xmm0
	subss xmm4, xmm0
	subss xmm1, xmm5
	movss xmm0, [ecx + 20]
	movss xmm7, _g_root_half          ; An eighth turn counterclockwise gives the odd contribution to outputs 1 and 5.
	movss xmm5, xmm0
	subss xmm5, xmm6
	mulss xmm5, xmm7
	addss xmm0, xmm6
	mulss xmm0, xmm7
	movss [ecx], xmm2
	movss xmm6, [edi + 16]
	addss xmm6, xmm0
	movss [edi], xmm3
	movss xmm2, [ecx + 16]
	movss xmm3, xmm2
	addss xmm3, xmm5
	subss xmm2, xmm5
	movss [ecx + 20], xmm2
	movss xmm2, [edi + 16]
	subss xmm2, xmm0
	movss [edi + 20], xmm2
	movss [ecx + 4], xmm3
	movss [edi + 4], xmm6
	movss [ecx + 16], xmm4
	movss [edi + 16], xmm1
	movss xmm3, [ecx + 8]
	movss xmm0, [edi + 12]
	movss xmm2, xmm3
	subss xmm2, xmm0
	movss xmm4, [edi + 8]
	movss xmm5, [ecx + 12]
	movss xmm1, xmm5
	addss xmm1, xmm4
	addss xmm3, xmm0
	subss xmm4, xmm5
	movss xmm5, [ecx + 28]
	movss xmm0, [edi + 28]
	movss xmm6, _g_minus_root_half    ; Three eighths of a turn give the contribution to outputs 3 and 7.
	movss xmm7, xmm5
	addss xmm7, xmm0
	mulss xmm7, xmm6
	subss xmm0, xmm5
	mulss xmm0, xmm6
	movss [ecx + 8], xmm2
	movss [edi + 8], xmm1
	movss xmm1, [ecx + 24]
	movss xmm2, xmm1
	addss xmm2, xmm7
	movss xmm5, [edi + 24]
	addss xmm5, xmm0
	subss xmm1, xmm7
	movss [ecx + 28], xmm1
	movss xmm1, [edi + 24]
	subss xmm1, xmm0
	movss [edi + 28], xmm1
	movss [ecx + 12], xmm2
	movss [edi + 12], xmm5
	movss [ecx + 24], xmm3
	movss [edi + 24], xmm4
	add esp, 12
	pop edi
	mov esp, ebx
	pop ebx
	ret
_fft_split_inverse_8	endp
	fill 5

; Computes a scaled forward FFT of eight complex numbers in separate real and imaginary arrays.
; void fft_split_forward_scaled_8(const float *from_re, const float *from_im, float *to_re, float *to_im, float factor)
; @asm 0x354618 intel
	public _fft_split_forward_scaled_8
_fft_split_forward_scaled_8	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
factor	textequ <[ebx + 24]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	sub esp, 12
	mov eax, from_re                  ; Scale the sums and differences of even inputs as the first transform takes shape.
	mov edx, to_re
	movss xmm6, factor
	movss xmm5, [eax]
	movss xmm0, [eax + 16]
	movss xmm2, xmm5
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm5, xmm0
	mulss xmm5, xmm6
	movss xmm4, [eax + 8]
	movss xmm0, [eax + 24]
	movss xmm1, xmm4
	addss xmm1, xmm0
	mulss xmm1, xmm6
	subss xmm4, xmm0
	mulss xmm4, xmm6
	movss xmm0, xmm2
	addss xmm0, xmm1
	movss [edx], xmm0
	subss xmm2, xmm1
	mov ecx, from_im
	movss [edx + 8], xmm2
	movss xmm3, [ecx]
	movss xmm0, [ecx + 16]
	movss xmm2, xmm3
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm3, xmm0
	mulss xmm3, xmm6
	movss xmm1, [ecx + 8]
	movss xmm7, [ecx + 24]
	movss xmm0, xmm1
	addss xmm0, xmm7
	mulss xmm0, xmm6
	subss xmm1, xmm7
	mulss xmm1, xmm6
	movss xmm7, xmm2
	addss xmm7, xmm0
	mov edi, to_im
	movss [edi], xmm7
	subss xmm2, xmm0
	movss xmm0, xmm5
	movss [edi + 8], xmm2
	addss xmm0, xmm1
	subss xmm5, xmm1
	movss [edx + 16], xmm0
	movss xmm0, xmm3
	subss xmm0, xmm4
	movss [edx + 24], xmm5
	addss xmm4, xmm3
	movss [edi + 16], xmm0
	movss [edi + 24], xmm4
	; the elements with odd index
	movss xmm4, [eax + 4]
	movss xmm0, [eax + 20]
	movss xmm2, xmm4
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm4, xmm0
	mulss xmm4, xmm6
	movss xmm5, [eax + 12]
	movss xmm0, [eax + 28]
	movss xmm1, xmm5
	addss xmm1, xmm0
	mulss xmm1, xmm6
	subss xmm5, xmm0
	mulss xmm5, xmm6
	movss xmm0, xmm2
	addss xmm0, xmm1
	subss xmm2, xmm1
	movss [edx + 4], xmm0
	movss [edx + 12], xmm2
	movss xmm3, [ecx + 4]
	movss xmm0, [ecx + 20]
	movss xmm2, xmm3
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm3, xmm0
	mulss xmm3, xmm6
	movss xmm1, [ecx + 12]
	movss xmm7, [ecx + 28]
	movss xmm0, xmm1
	addss xmm0, xmm7
	mulss xmm0, xmm6
	subss xmm1, xmm7
	mulss xmm1, xmm6
	movss xmm6, xmm2
	addss xmm6, xmm0
	subss xmm2, xmm0
	movss xmm0, xmm4
	movss [edi + 4], xmm6
	addss xmm0, xmm1
	subss xmm4, xmm1
	movss [edi + 12], xmm2
	movss [edx + 20], xmm0
	movss [edx + 28], xmm4
	movss xmm4, xmm3
	subss xmm4, xmm5
	movss [edi + 20], xmm4
	addss xmm5, xmm3
	; the odd results are turned and joined with the even ones
	movss xmm3, [edi]
	movss [edi + 28], xmm5
	movss xmm2, [edx]
	movss xmm5, [edx + 4]
	movss xmm1, xmm2
	addss xmm1, xmm5
	movss xmm6, [edi + 4]
	movss xmm0, xmm3
	addss xmm0, xmm6
	subss xmm2, xmm5
	subss xmm3, xmm6
	movss xmm6, [edx + 20]
	movss xmm7, _g_root_half          ; Rotate the first odd result after the constant term clockwise by an eighth turn.
	movss xmm5, xmm6
	addss xmm5, xmm4
	mulss xmm5, xmm7
	subss xmm4, xmm6
	mulss xmm4, xmm7
	movss [edx], xmm1
	movss xmm6, [edi + 16]
	addss xmm6, xmm4
	movss [edi], xmm0
	movss xmm0, [edx + 16]
	movss xmm1, xmm0
	addss xmm1, xmm5
	subss xmm0, xmm5
	movss [edx + 20], xmm0
	movss xmm0, [edi + 16]
	subss xmm0, xmm4
	movss [edi + 20], xmm0
	movss [edx + 4], xmm1
	movss [edi + 4], xmm6
	movss [edx + 16], xmm2
	movss [edi + 16], xmm3
	movss xmm3, [edx + 8]
	movss xmm0, [edi + 12]
	movss xmm2, xmm3
	addss xmm2, xmm0
	movss xmm5, [edi + 8]
	movss xmm4, [edx + 12]
	movss xmm1, xmm5
	subss xmm1, xmm4
	subss xmm3, xmm0
	addss xmm4, xmm5
	movss xmm0, [edx + 28]
	movss xmm5, [edi + 28]
	movss xmm6, _g_minus_root_half    ; The last odd result needs three eighths of a turn.
	movss xmm7, xmm0
	subss xmm7, xmm5
	mulss xmm7, xmm6
	addss xmm0, xmm5
	mulss xmm0, xmm6
	movss [edx + 8], xmm2
	movss [edi + 8], xmm1
	movss xmm1, [edx + 24]
	movss xmm2, xmm1
	addss xmm2, xmm7
	movss xmm5, [edi + 24]
	addss xmm5, xmm0
	subss xmm1, xmm7
	movss [edx + 28], xmm1
	movss xmm1, [edi + 24]
	subss xmm1, xmm0
	movss [edi + 28], xmm1
	movss [edx + 12], xmm2
	movss [edi + 12], xmm5
	movss [edx + 24], xmm3
	movss [edi + 24], xmm4
	add esp, 12
	pop edi
	mov esp, ebx
	pop ebx
	ret
_fft_split_forward_scaled_8	endp

; Computes a scaled inverse FFT of eight complex numbers in separate real and imaginary arrays.
; void fft_split_inverse_scaled_8(const float *from_re, const float *from_im, float *to_re, float *to_im, float factor)
; @asm 0x354908 intel
	public _fft_split_inverse_scaled_8
_fft_split_inverse_scaled_8	proc near
from_re	textequ <[ebx + 8]>
from_im	textequ <[ebx + 12]>
to_re	textequ <[ebx + 16]>
to_im	textequ <[ebx + 20]>
factor	textequ <[ebx + 24]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	sub esp, 12
	mov edx, from_re                  ; Scale the sums and differences of even inputs as the first transform takes shape.
	mov ecx, to_re
	movss xmm6, factor
	movss xmm5, [edx]
	movss xmm0, [edx + 16]
	movss xmm2, xmm5
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm5, xmm0
	mulss xmm5, xmm6
	movss xmm4, [edx + 8]
	movss xmm0, [edx + 24]
	movss xmm1, xmm4
	addss xmm1, xmm0
	mulss xmm1, xmm6
	subss xmm4, xmm0
	mulss xmm4, xmm6
	movss xmm0, xmm2
	addss xmm0, xmm1
	movss [ecx], xmm0
	subss xmm2, xmm1
	mov eax, from_im
	movss [ecx + 8], xmm2
	movss xmm3, [eax]
	movss xmm0, [eax + 16]
	movss xmm2, xmm3
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm3, xmm0
	mulss xmm3, xmm6
	movss xmm1, [eax + 8]
	movss xmm7, [eax + 24]
	movss xmm0, xmm1
	addss xmm0, xmm7
	mulss xmm0, xmm6
	subss xmm1, xmm7
	mulss xmm1, xmm6
	movss xmm7, xmm2
	addss xmm7, xmm0
	mov edi, to_im
	movss [edi], xmm7
	subss xmm2, xmm0
	movss xmm0, xmm5
	movss [edi + 8], xmm2
	subss xmm0, xmm1
	addss xmm5, xmm1
	movss [ecx + 16], xmm0
	movss xmm0, xmm4
	addss xmm0, xmm3
	movss [ecx + 24], xmm5
	subss xmm3, xmm4
	movss [edi + 16], xmm0
	movss [edi + 24], xmm3
	; the elements with odd index
	movss xmm5, [edx + 4]
	movss xmm0, [edx + 20]
	movss xmm2, xmm5
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm5, xmm0
	mulss xmm5, xmm6
	movss xmm4, [edx + 12]
	movss xmm0, [edx + 28]
	movss xmm1, xmm4
	addss xmm1, xmm0
	mulss xmm1, xmm6
	subss xmm4, xmm0
	mulss xmm4, xmm6
	movss xmm0, xmm2
	addss xmm0, xmm1
	subss xmm2, xmm1
	movss [ecx + 4], xmm0
	movss [ecx + 12], xmm2
	movss xmm3, [eax + 4]
	movss xmm0, [eax + 20]
	movss xmm2, xmm3
	addss xmm2, xmm0
	mulss xmm2, xmm6
	subss xmm3, xmm0
	mulss xmm3, xmm6
	movss xmm1, [eax + 12]
	movss xmm7, [eax + 28]
	movss xmm0, xmm1
	addss xmm0, xmm7
	mulss xmm0, xmm6
	subss xmm1, xmm7
	mulss xmm1, xmm6
	movss xmm6, xmm2
	addss xmm6, xmm0
	subss xmm2, xmm0
	movss xmm0, xmm5
	movss [edi + 4], xmm6
	subss xmm0, xmm1
	addss xmm5, xmm1
	movss [edi + 12], xmm2
	movss xmm7, xmm4
	addss xmm7, xmm3
	movss [ecx + 20], xmm0
	subss xmm3, xmm4
	movss [ecx + 28], xmm5
	; the odd results are turned and joined with the even ones
	movss xmm2, [edi]
	movss xmm1, [edi + 4]
	movss [edi + 20], xmm7
	movss xmm4, xmm2
	addss xmm4, xmm1
	movss [edi + 28], xmm3
	movss xmm5, [ecx]
	movss xmm0, [ecx + 4]
	movss xmm3, xmm5
	addss xmm3, xmm0
	subss xmm5, xmm0
	subss xmm2, xmm1
	movss xmm1, [ecx + 20]
	movss xmm6, _g_root_half          ; Rotate the first odd result after the constant term counterclockwise by an eighth turn.
	movss xmm0, xmm1
	subss xmm0, xmm7
	mulss xmm0, xmm6
	addss xmm1, xmm7
	mulss xmm1, xmm6
	movss [ecx], xmm3
	movss xmm6, [edi + 16]
	addss xmm6, xmm1
	movss [edi], xmm4
	movss xmm3, [ecx + 16]
	movss xmm4, xmm3
	addss xmm4, xmm0
	subss xmm3, xmm0
	movss [ecx + 20], xmm3
	movss xmm0, [edi + 16]
	subss xmm0, xmm1
	movss [edi + 20], xmm0
	movss [ecx + 4], xmm4
	movss [edi + 4], xmm6
	movss [ecx + 16], xmm5
	movss [edi + 16], xmm2
	movss xmm4, [ecx + 8]
	movss xmm0, [edi + 12]
	movss xmm3, xmm4
	subss xmm3, xmm0
	movss xmm5, [edi + 8]
	movss xmm1, [ecx + 12]
	movss xmm2, xmm1
	addss xmm2, xmm5
	addss xmm4, xmm0
	subss xmm5, xmm1
	movss xmm6, [ecx + 28]
	movss xmm1, [edi + 28]
	movss xmm7, _g_minus_root_half    ; The last odd result needs three eighths of a turn.
	movss xmm0, xmm6
	addss xmm0, xmm1
	mulss xmm0, xmm7
	subss xmm1, xmm6
	mulss xmm1, xmm7
	movss [ecx + 8], xmm3
	movss [edi + 8], xmm2
	movss xmm2, [ecx + 24]
	movss xmm3, xmm2
	addss xmm3, xmm0
	movss xmm6, [edi + 24]
	addss xmm6, xmm1
	subss xmm2, xmm0
	movss [ecx + 28], xmm2
	movss xmm0, [edi + 24]
	subss xmm0, xmm1
	movss [edi + 28], xmm0
	movss [ecx + 12], xmm3
	movss [edi + 12], xmm6
	movss [ecx + 24], xmm4
	movss [edi + 24], xmm5
	add esp, 12
	pop edi
	mov esp, ebx
	pop ebx
	ret
_fft_split_inverse_scaled_8	endp

; Transforms two real numbers: their sum and their difference.
; void fft_real_2(const float *from, float *to)
; @asm 0x354bf8 intel
	public _fft_real_2
_fft_real_2	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm3, [eax]
	movss xmm0, [eax + 4]
	movss xmm4, xmm3
	subss xmm4, xmm0
	addss xmm3, xmm0
	movss [edx], xmm3
	movss [edx + 4], xmm4
	mov esp, ebx
	pop ebx
	ret
_fft_real_2	endp
	fill 2

; Writes the sum and difference of two real inputs, both multiplied by the scale factor.
; void fft_real_scaled_2(const float *from, float *to, float factor)
; @asm 0x354c28 intel
	public _fft_real_scaled_2
_fft_real_scaled_2	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm3, factor
	movss xmm4, [eax]
	movss xmm0, [eax + 4]
	movss xmm5, xmm4
	subss xmm5, xmm0
	mulss xmm5, xmm3
	addss xmm4, xmm0
	mulss xmm4, xmm3
	movss [edx], xmm4
	movss [edx + 4], xmm5
	mov esp, ebx
	pop ebx
	ret
_fft_real_scaled_2	endp
	fill 5

; Transforms four real numbers to re 0, re 2, re 1, im 1.
; void fft_real_forward_4(const float *from, float *to)
; @asm 0x354c68 intel
	public _fft_real_forward_4
_fft_real_forward_4	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm7, [eax]
	movss xmm3, [eax + 8]
	movss xmm6, xmm7
	addss xmm6, xmm3
	subss xmm7, xmm3
	movss xmm1, [eax + 12]
	movss xmm0, [eax + 4]
	movss xmm5, xmm1
	addss xmm5, xmm0
	subss xmm1, xmm0
	movss xmm4, xmm6
	subss xmm4, xmm5
	movss [edx + 4], xmm4
	addss xmm6, xmm5
	movss [edx], xmm6
	movss [edx + 8], xmm7
	movss [edx + 12], xmm1
	mov esp, ebx
	pop ebx
	ret
_fft_real_forward_4	endp
	fill 6

; Transforms back to four real numbers. Frequency 1, floats 2 and 3, counts twice: for itself and for frequency 3, which the spectrum leaves out.
; void fft_real_inverse_4(const float *from, float *to)
; @asm 0x354cc8 intel
	public _fft_real_inverse_4
_fft_real_inverse_4	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm1, [eax]
	movss xmm3, [eax + 4]
	movss xmm5, xmm1
	addss xmm5, xmm3
	subss xmm1, xmm3
	movss xmm4, [eax + 8]
	addss xmm4, xmm4
	movss xmm7, [eax + 12]
	addss xmm7, xmm7
	movss xmm0, xmm5
	subss xmm0, xmm4
	addss xmm5, xmm4
	movss [edx + 8], xmm0
	movss xmm6, xmm1
	subss xmm6, xmm7
	movss [edx], xmm5
	addss xmm1, xmm7
	movss [edx + 4], xmm6
	movss [edx + 12], xmm1
	mov esp, ebx
	pop ebx
	ret
_fft_real_inverse_4	endp
	fill 14

; Computes a scaled 4-point real FFT, packing the real values at frequencies 0 and 2 ahead of the complex pairs.
; void fft_real_forward_scaled_4(const float *from, float *to, float factor)
; @asm 0x354d38 intel
	public _fft_real_forward_scaled_4
_fft_real_forward_scaled_4	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm4, factor
	movss xmm1, [eax]
	movss xmm3, [eax + 8]
	movss xmm7, xmm1
	addss xmm7, xmm3
	mulss xmm7, xmm4
	subss xmm1, xmm3
	mulss xmm1, xmm4
	movss xmm2, [eax + 12]
	movss xmm0, [eax + 4]
	movss xmm6, xmm2
	addss xmm6, xmm0
	mulss xmm6, xmm4
	subss xmm2, xmm0
	mulss xmm2, xmm4
	movss xmm5, xmm7
	subss xmm5, xmm6
	addss xmm7, xmm6
	movss [edx + 4], xmm5
	movss [edx], xmm7
	movss [edx + 8], xmm1
	movss [edx + 12], xmm2
	mov esp, ebx
	pop ebx
	ret
_fft_real_forward_scaled_4	endp
	fill 1

; Reconstructs 4 scaled real samples from a spectrum with frequencies 0 and 2 packed into the first two floats.
; void fft_real_inverse_scaled_4(const float *from, float *to, float factor)
; @asm 0x354da8 intel
	public _fft_real_inverse_scaled_4
_fft_real_inverse_scaled_4	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm0, factor
	movss xmm2, [eax]
	movss xmm3, [eax + 4]
	movss xmm6, xmm2
	addss xmm6, xmm3
	mulss xmm6, xmm0
	subss xmm2, xmm3
	mulss xmm2, xmm0
	movss xmm5, [eax + 8]
	addss xmm5, xmm5
	mulss xmm5, xmm0
	movss xmm1, [eax + 12]
	addss xmm1, xmm1
	mulss xmm1, xmm0
	movss xmm4, xmm6
	addss xmm4, xmm5
	subss xmm6, xmm5
	movss xmm7, xmm2
	movss [edx], xmm4
	subss xmm7, xmm1
	addss xmm2, xmm1
	movss [edx + 8], xmm6
	movss [edx + 4], xmm7
	movss [edx + 12], xmm2
	mov esp, ebx
	pop ebx
	ret
_fft_real_inverse_scaled_4	endp
	fill 9

; Transforms eight real numbers to re 0, re 4, re 1, im 1, re 2, im 2, re 3, im 3.
; void fft_real_forward_8(const float *from, float *to)
; @asm 0x354e28 intel
	public _fft_real_forward_8
_fft_real_forward_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov edx, from
	mov eax, to
	movss xmm5, [edx]
	movss xmm2, [edx + 16]
	movss xmm4, xmm5
	addss xmm4, xmm2
	subss xmm5, xmm2
	movss xmm3, [edx + 8]
	movss xmm0, [edx + 24]
	movss xmm1, xmm3
	addss xmm1, xmm0
	subss xmm3, xmm0
	movss xmm0, xmm4
	subss xmm0, xmm1
	movss [eax + 16], xmm0
	addss xmm4, xmm1
	movss [eax], xmm4
	movss [eax + 8], xmm5
	movss [eax + 24], xmm3
	movss xmm1, [edx + 4]
	movss xmm2, [edx + 20]
	movss xmm0, xmm1
	addss xmm0, xmm2
	subss xmm1, xmm2
	movss xmm7, [edx + 12]
	movss xmm2, [edx + 28]
	movss xmm6, xmm7
	addss xmm6, xmm2
	subss xmm7, xmm2
	movss xmm2, xmm6
	subss xmm2, xmm0
	addss xmm0, xmm6
	movss [eax + 20], xmm2
	movss xmm2, xmm4
	addss xmm2, xmm0
	movss [eax + 12], xmm1
	subss xmm4, xmm0
	movss xmm0, xmm1
	movss [eax + 28], xmm7
	subss xmm0, xmm7
	addss xmm1, xmm7
	movss [eax], xmm2
	movss xmm2, xmm5
	movss [eax + 4], xmm4
	mulss xmm0, _g_root_half
	mulss xmm1, _g_minus_root_half
	addss xmm2, xmm0
	subss xmm5, xmm0
	movss xmm0, xmm1
	subss xmm0, xmm3
	addss xmm3, xmm1
	movss [eax + 8], xmm2
	movss [eax + 24], xmm5
	movss [eax + 12], xmm0
	movss [eax + 28], xmm3
	mov esp, ebx
	pop ebx
	ret
_fft_real_forward_8	endp
	fill 2

; Transforms back to eight real numbers. The frequencies 0, 2 and 4 give four values that repeat in the second half; even_3 is the last of them,
; for numbers 3 and 7. The frequencies 1 and 3 give values whose sign changes in the second half. 1, 2 and 3 count twice, also for 7, 6 and 5,
; which the spectrum leaves out. For the odd numbers 1 and 3 are turned by an eighth of a circle, too, and twice sqrt(0.5) is sqrt(2).
; void fft_real_inverse_8(const float *from, float *to)
; @asm 0x354f28 intel
	public _fft_real_inverse_8
_fft_real_inverse_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
even_3	textequ <[esp + 4]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 16
	mov eax, from
	mov edx, to
	movss xmm3, [eax]                 ; Combine the two real endpoints with frequency 2 to recover the even frequencies' contribution.
	movss xmm0, [eax + 4]
	movss xmm6, xmm3
	addss xmm6, xmm0
	subss xmm3, xmm0
	movss xmm0, [eax + 16]
	addss xmm0, xmm0
	movss xmm2, [eax + 20]
	addss xmm2, xmm2
	movss xmm1, xmm6
	addss xmm1, xmm0
	subss xmm6, xmm0
	movss [edx], xmm1
	movss xmm0, xmm3
	subss xmm0, xmm2
	movss [edx + 4], xmm6
	addss xmm3, xmm2
	movss [edx + 16], xmm0
	movss even_3, xmm3
	movss [edx + 20], xmm3
	movss xmm7, [eax + 8]             ; Frequencies 1 and 3 supply the other half of the calculation.
	movss xmm3, [eax + 24]
	movss xmm2, xmm7
	addss xmm2, xmm3
	subss xmm7, xmm3
	movss xmm4, [eax + 12]
	movss xmm5, [eax + 28]
	movss xmm3, xmm4
	subss xmm3, xmm5
	addss xmm4, xmm5
	addss xmm2, xmm2
	movss [edx + 8], xmm2
	addss xmm3, xmm3
	movss xmm5, xmm7
	movss [edx + 12], xmm3
	subss xmm5, xmm4
	mulss xmm5, _g_root_two
	addss xmm7, xmm4
	mulss xmm7, _g_minus_root_two
	movss xmm4, xmm0                  ; Sums and differences give pairs of samples four places apart.
	addss xmm4, xmm5
	subss xmm0, xmm5
	movss xmm5, xmm1
	subss xmm5, xmm2
	addss xmm1, xmm2
	movss xmm2, even_3
	movss [edx + 16], xmm5
	movss [edx], xmm1
	movss xmm1, xmm6
	addss xmm1, xmm3
	subss xmm6, xmm3
	movss [edx + 24], xmm1
	movss xmm1, xmm2
	addss xmm1, xmm7
	movss [edx + 8], xmm6
	subss xmm2, xmm7
	movss [edx + 12], xmm1
	movss [edx + 28], xmm2
	movss [edx + 4], xmm4
	movss [edx + 20], xmm0
	mov esp, ebx
	pop ebx
	ret
_fft_real_inverse_8	endp
	fill 14

; Computes a scaled 8-point real FFT, packing the real values at frequencies 0 and 4 ahead of the complex pairs.
; void fft_real_forward_scaled_8(const float *from, float *to, float factor)
; @asm 0x355058 intel
	public _fft_real_forward_scaled_8
_fft_real_forward_scaled_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov edx, from
	mov eax, to
	movss xmm5, [edx]                 ; Scale pairs of even samples four places apart before combining them.
	movss xmm2, [edx + 16]
	movss xmm4, xmm5
	addss xmm4, xmm2
	mulss xmm4, factor
	subss xmm5, xmm2
	mulss xmm5, factor
	movss xmm3, [edx + 8]
	movss xmm0, [edx + 24]
	movss xmm1, xmm3
	addss xmm1, xmm0
	mulss xmm1, factor
	subss xmm3, xmm0
	mulss xmm3, factor
	movss xmm0, xmm4
	subss xmm0, xmm1
	addss xmm4, xmm1
	movss [eax + 16], xmm0
	movss [eax], xmm4
	movss [eax + 8], xmm5
	movss [eax + 24], xmm3
	movss xmm1, [edx + 4]             ; Repeat for odd samples while the even results wait in the destination.
	movss xmm2, [edx + 20]
	movss xmm0, xmm1
	addss xmm0, xmm2
	mulss xmm0, factor
	subss xmm1, xmm2
	mulss xmm1, factor
	movss xmm7, [edx + 12]
	movss xmm2, [edx + 28]
	movss xmm6, xmm7
	addss xmm6, xmm2
	mulss xmm6, factor
	subss xmm7, xmm2
	mulss xmm7, factor
	movss xmm2, xmm6
	subss xmm2, xmm0
	addss xmm0, xmm6
	movss [eax + 20], xmm2
	movss xmm2, xmm4                  ; Pack the two real endpoints together before finishing the complex pairs.
	addss xmm2, xmm0
	movss [eax + 12], xmm1
	subss xmm4, xmm0
	movss xmm0, xmm1
	movss [eax + 28], xmm7
	subss xmm0, xmm7
	addss xmm1, xmm7
	movss [eax], xmm2
	movss xmm2, xmm5
	movss [eax + 4], xmm4
	mulss xmm0, _g_root_half
	mulss xmm1, _g_minus_root_half
	addss xmm2, xmm0
	subss xmm5, xmm0
	movss xmm0, xmm1
	subss xmm0, xmm3
	addss xmm3, xmm1
	movss [eax + 8], xmm2
	movss [eax + 24], xmm5
	movss [eax + 12], xmm0
	movss [eax + 28], xmm3
	mov esp, ebx
	pop ebx
	ret
_fft_real_forward_scaled_8	endp
	fill 10

; Reconstructs 8 scaled real samples from a spectrum with frequencies 0 and 4 packed into the first two floats.
; void fft_real_inverse_scaled_8(const float *from, float *to, float factor)
; @asm 0x355188 intel
	public _fft_real_inverse_scaled_8
_fft_real_inverse_scaled_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
even_3	textequ <[esp + 4]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 16
	mov eax, from
	mov edx, to
	movss xmm3, [eax]                 ; Scale the sum and difference of the two real endpoints before adding frequency 2.
	movss xmm0, [eax + 4]
	movss xmm1, xmm3
	addss xmm1, xmm0
	mulss xmm1, factor
	subss xmm3, xmm0
	mulss xmm3, factor
	movss xmm0, [eax + 16]
	addss xmm0, xmm0
	mulss xmm0, factor
	movss xmm2, [eax + 20]
	addss xmm2, xmm2
	mulss xmm2, factor
	movss xmm6, xmm1
	subss xmm6, xmm0
	movss [edx + 4], xmm6
	addss xmm1, xmm0
	movss xmm0, xmm3
	movss [edx], xmm1
	subss xmm0, xmm2
	addss xmm3, xmm2
	movss [edx + 16], xmm0
	movss even_3, xmm3
	movss [edx + 20], xmm3
	movss xmm7, [eax + 8]             ; Combine frequencies 1 and 3 to recover the contribution from odd frequencies.
	movss xmm3, [eax + 24]
	movss xmm2, xmm7
	addss xmm2, xmm3
	mulss xmm2, factor
	subss xmm7, xmm3
	mulss xmm7, factor
	movss xmm4, [eax + 12]
	movss xmm5, [eax + 28]
	movss xmm3, xmm4
	subss xmm3, xmm5
	mulss xmm3, factor
	addss xmm4, xmm5
	mulss xmm4, factor
	addss xmm2, xmm2
	addss xmm3, xmm3
	movss xmm5, xmm7
	movss [edx + 8], xmm2
	subss xmm5, xmm4
	addss xmm7, xmm4
	movss [edx + 12], xmm3
	mulss xmm5, _g_root_two
	mulss xmm7, _g_minus_root_two
	movss xmm4, xmm0                  ; Add and subtract the two contributions to recover samples four places apart.
	addss xmm4, xmm5
	subss xmm0, xmm5
	movss xmm5, xmm1
	subss xmm5, xmm2
	addss xmm1, xmm2
	movss [edx + 16], xmm5
	movss xmm2, even_3
	movss [edx], xmm1
	movss xmm1, xmm6
	addss xmm1, xmm3
	movss [edx + 24], xmm1
	subss xmm6, xmm3
	movss xmm1, xmm2
	movss [edx + 8], xmm6
	addss xmm1, xmm7
	subss xmm2, xmm7
	movss [edx + 12], xmm1
	movss [edx + 28], xmm2
	movss [edx + 4], xmm4
	movss [edx + 20], xmm0
	mov esp, ebx
	pop ebx
	ret
_fft_real_inverse_scaled_8	endp

_TEXT	ends
	end
