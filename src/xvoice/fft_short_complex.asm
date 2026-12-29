; Intel's signal processing library: ippsCopy_16sc copies a vector of 16-bit complex numbers, one of 0x5000 bytes or more page by page (counted
; from the first multiple of 8 in the destination). The Fourier transforms of 1, 2, 4 and 8 complex numbers follow, forward and inverse, plain and
; with a factor on the result (`scaled`); begin with fft_complex_2 and the macro transform_4.
;
; Output of Intel's C compiler, not of VC and not written by hand: every function, also those that keep nothing on the stack, begins with
; `push ebx; mov ebx, esp; and esp, -16` and reads its arguments at [ebx + 8] on; arguments of calls are stored to the bottom of the frame,
; not pushed; x/4096 rounded toward zero is `sar 11; shr 20; add; sar 12`; every way out has its own copy of the epilogue; the filler in front of
; aligned labels and between the functions has the forms of that compiler (`8d742600`, `8db600000000`, `8dbf00000000`); scalar SSE
; code interleaved by a scheduler, with loads from slots stored a few lines before. So it is here as assembly with the compiler's own
; registers and slots.
;
; The transforms take (const float *from, float *to) and, the `scaled` ones, a factor; a number is two floats, real part first. The first step
; of four numbers makes a0 +- a2 and a1 +- a3; the forward transform takes (a0 - a2) - i (a1 - a3) as element 1, the inverse as element 3.
; `to` may be `from`. Without a factor, forward and inverse together multiply by the length.
; In the transforms of eight, even_2_i is the imaginary part of element 2 of the transform of the elements with even index.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _copy_bytes:near
	extern _prefetch_for_one_use:near
	extern _stream_copy_bytes:near	; int (const byte *source, byte *dest, int bytes), `movntq` stores (vector_fill.asm)
	extern _g_minus_root_half:dword	; -sqrt(0.5)
	extern _g_root_half:dword	; sqrt(0.5)
	include ipps_filler.inc

; Makes a function that transforms four numbers. minus_r, minus_i: byte offsets of the element that gets (a0 - a2) - i (a1 - a3); plus_r, plus_i:
; of the one with + i.
; void name(const float *from, float *to)
transform_4	macro name, plus_r, minus_r, minus_i, plus_i
	public name
name	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm4, [eax]
	movss xmm5, [eax + 16]
	movss xmm6, xmm4
	addss xmm6, xmm5
	subss xmm4, xmm5
	movss xmm3, [eax + 8]
	movss xmm1, [eax + 24]
	movss xmm0, xmm3
	addss xmm0, xmm1
	subss xmm3, xmm1
	movss xmm2, xmm6
	addss xmm2, xmm0
	movss [edx], xmm2
	subss xmm6, xmm0
	movss [edx + 16], xmm6
	movss xmm1, [eax + 20]
	movss xmm7, [eax + 4]
	movss xmm0, xmm7
	addss xmm0, xmm1
	subss xmm7, xmm1
	movss xmm2, [eax + 12]
	movss xmm1, [eax + 28]
	movss xmm6, xmm2
	addss xmm6, xmm1
	subss xmm2, xmm1
	movss xmm1, xmm4
	subss xmm1, xmm2
	addss xmm4, xmm2
	movss [edx + plus_r], xmm1
	movss xmm1, xmm7
	subss xmm1, xmm3
	movss [edx + minus_r], xmm4
	addss xmm3, xmm7
	movss [edx + minus_i], xmm1
	movss xmm1, xmm0
	addss xmm1, xmm6
	movss [edx + plus_i], xmm3
	subss xmm0, xmm6
	movss [edx + 4], xmm1
	movss [edx + 20], xmm0
	mov esp, ebx
	pop ebx
	ret
name	endp
	endm

; Makes the same function with a factor, which is applied to the sums and differences of the first step.
; void name(const float *from, float *to, float factor)
transform_norm_4	macro name, plus_r, minus_r, minus_i, plus_i
	public name
name	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov edx, from
	mov eax, to
	movss xmm5, factor
	movss xmm4, [edx]
	movss xmm2, [edx + 16]
	movss xmm6, xmm4
	addss xmm6, xmm2
	mulss xmm6, xmm5
	subss xmm4, xmm2
	mulss xmm4, xmm5
	movss xmm3, [edx + 8]
	movss xmm0, [edx + 24]
	movss xmm1, xmm3
	addss xmm1, xmm0
	mulss xmm1, xmm5
	subss xmm3, xmm0
	mulss xmm3, xmm5
	movss xmm0, xmm6
	addss xmm0, xmm1
	subss xmm6, xmm1
	movss [eax], xmm0
	movss [eax + 16], xmm6
	movss xmm2, [edx + 20]
	movss xmm1, [edx + 4]
	movss xmm0, xmm1
	addss xmm0, xmm2
	mulss xmm0, xmm5
	subss xmm1, xmm2
	mulss xmm1, xmm5
	movss xmm7, [edx + 12]
	movss xmm2, [edx + 28]
	movss xmm6, xmm7
	addss xmm6, xmm2
	mulss xmm6, xmm5
	subss xmm7, xmm2
	mulss xmm7, xmm5
	movss xmm2, xmm0
	addss xmm2, xmm6
	subss xmm0, xmm6
	movss [eax + 4], xmm2
	movss [eax + 20], xmm0
	movss xmm0, xmm4
	subss xmm0, xmm7
	addss xmm4, xmm7
	movss [eax + plus_r], xmm0
	movss xmm0, xmm1
	subss xmm0, xmm3
	movss [eax + minus_r], xmm4
	addss xmm3, xmm1
	movss [eax + minus_i], xmm0
	movss [eax + plus_i], xmm3
	mov esp, ebx
	pop ebx
	ret
name	endp
	endm

; Has `copy` copy the vector (eax to edx, ecx numbers of 4 bytes) and returns 0.
copy_and_return macro copy
	mov [esp], eax
	lea eax, [ecx + ecx]
	add eax, eax
	mov [esp + 4], edx
	mov [esp + 8], eax
	call copy
	xor eax, eax
	mov esp, ebx
	pop ebx
	ret 12
	endm

_TEXT	segment para public 'CODE'

; Copies count elements of 4 bytes, made for complex numbers of two short; the chat codec copies floats with it. The areas must not overlap.
; int __stdcall ippsCopy_16sc(const void *source, void *dest, int count)
; 2048 to 4095 elements go by stores that pass the cache, more by copy_bytes_by_page. Returns 0, or -8 for a null pointer, -6 for a count
; below 1
; @asm 0x352998 intel
	public _ippsCopy_16sc@12
_ippsCopy_16sc@12	proc near
source	textequ <[ebx + 8]>
dest	textequ <[ebx + 12]>
count	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 16
	mov eax, source
	mov edx, dest
	mov ecx, count
	test eax, eax
	je no_vector
	test edx, edx
	je no_vector
	test ecx, ecx
	jle no_count
	cmp ecx, 800h
	jl short_vector
	cmp ecx, 1000h
	jge long_vector
	copy_and_return _stream_copy_bytes
long_vector:
	copy_and_return _copy_bytes_by_page
short_vector:
	copy_and_return _copy_bytes
no_vector:
	mov eax, 0fffffff8h
	mov esp, ebx
	pop ebx
	ret 12
no_count:
	mov eax, 0fffffffah
	mov esp, ebx
	pop ebx
	ret 12
_ippsCopy_16sc@12	endp
	fill 5

; Copies bytes and returns dest, also for a size below 1, when there is nothing to copy. The areas must not overlap.
; void *copy_bytes_by_page(const byte *source, byte *dest, int bytes)
; Single bytes go first, until dest is at a multiple of 8. If at least 0x5000 bytes are left then, the source is read into the cache a page
; of 4096 bytes at a time before it is copied
; @asm 0x352a38 intel
	public _copy_bytes_by_page
_copy_bytes_by_page	proc near
source	textequ <[ebx + 8]>
dest	textequ <[ebx + 12]>
bytes	textequ <[ebx + 16]>
pages	textequ <[esp + 20]>
rest	textequ <[esp + 24]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	push ebp
	sub esp, 36
	mov ebp, source
	mov esi, dest
	mov edi, bytes
	test edi, edi
	jle done
	mov eax, dest
	test al, 7
	je aligned
	fill 12
loop_align:
	mov al, [ebp]
	inc ebp
	mov [esi], al
	inc esi
	dec edi
	je only_head
	test esi, 7
	jne loop_align
aligned:
	cmp edi, 5000h
	jge by_pages
	mov [esp], ebp
	mov [esp + 4], esi
	mov [esp + 8], edi
	call _stream_copy_bytes
	mov eax, dest
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
	; bytes up to the next page of the source, or up to 7 more: the lowest three bits of its address are left out
by_pages:
	mov eax, ebp
	and eax, 0ff8h
	neg eax
	add eax, 1000h
	and eax, 0fffh
	mov rest, eax
	jne to_page
at_page:
	mov edx, edi
	and edx, 0fffh
	sub edi, edx
	mov eax, edi
	sar eax, 11
	shr eax, 20
	add eax, edi
	sar eax, 12
	xor edi, edi
	test eax, eax
	jle last_part
	mov pages, eax
	mov rest, edx
	fill 3
loop_page:
	mov [esp], ebp
	mov dword ptr [esp + 4], 1000h
	call _prefetch_for_one_use
	mov [esp], ebp
	mov [esp + 4], esi
	mov dword ptr [esp + 8], 1000h
	call _stream_copy_bytes
	add ebp, 1000h
	add esi, 1000h
	inc edi
	mov eax, pages
	cmp edi, eax
	jl loop_page
	mov edx, rest
last_part:
	test edx, edx
	je done
	mov [esp], ebp
	mov [esp + 4], esi
	mov [esp + 8], edx
	call _stream_copy_bytes
done:
	mov eax, dest
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
to_page:
	mov [esp], ebp
	mov [esp + 4], esi
	mov [esp + 8], eax
	call _stream_copy_bytes
	mov eax, rest
	add ebp, eax
	add esi, eax
	sub edi, eax
	jmp at_page
only_head:
	mov eax, dest
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
_copy_bytes_by_page	endp
	fill 6

; Copies one number: the transform of length 1.
; void fft_complex_1(const float *from, float *to)
; @asm 0x352b78 intel
	public _fft_complex_1
_fft_complex_1	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov ecx, from
	mov eax, to
	mov edx, [ecx]
	mov [eax], edx
	mov edx, [ecx + 4]
	mov [eax + 4], edx
	mov esp, ebx
	pop ebx
	ret
_fft_complex_1	endp
	fill 6

; Multiplies one number by the factor: the transform of length 1.
; void fft_complex_scaled_1(const float *from, float *to, float factor)
; @asm 0x352b98 intel
	public _fft_complex_scaled_1
_fft_complex_scaled_1	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm0, factor
	movss xmm3, [eax]
	mulss xmm3, xmm0
	movss [edx], xmm3
	movss xmm4, [eax + 4]
	mulss xmm4, xmm0
	movss [edx + 4], xmm4
	mov esp, ebx
	pop ebx
	ret
_fft_complex_scaled_1	endp
	fill 1

; Transforms two numbers: their sum and their difference, the same in both directions.
; void fft_complex_2(const float *from, float *to)
; @asm 0x352bc8 intel
	public _fft_complex_2
_fft_complex_2	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm4, [eax + 8]
	movss xmm0, [eax + 12]
	movss xmm3, [eax]
	subss xmm3, xmm4
	movss [edx + 8], xmm3
	movss xmm5, [eax]
	addss xmm5, xmm4
	movss [edx], xmm5
	movss xmm6, [eax + 4]
	subss xmm6, xmm0
	movss [edx + 12], xmm6
	movss xmm7, [eax + 4]
	addss xmm7, xmm0
	movss [edx + 4], xmm7
	mov esp, ebx
	pop ebx
	ret
_fft_complex_2	endp
	fill 1

; Transforms two numbers and multiplies the result by the factor.
; void fft_complex_scaled_2(const float *from, float *to, float factor)
; @asm 0x352c18 intel
	public _fft_complex_scaled_2
_fft_complex_scaled_2	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm7, factor
	movss xmm4, [eax + 8]
	movss xmm0, [eax + 12]
	movss xmm3, [eax]
	subss xmm3, xmm4
	mulss xmm3, xmm7
	movss [edx + 8], xmm3
	movss xmm5, [eax]
	addss xmm5, xmm4
	mulss xmm5, xmm7
	movss [edx], xmm5
	movss xmm6, [eax + 4]
	subss xmm6, xmm0
	mulss xmm6, xmm7
	movss [edx + 12], xmm6
	movss xmm1, [eax + 4]
	addss xmm1, xmm0
	mulss xmm1, xmm7
	movss [edx + 4], xmm1
	mov esp, ebx
	pop ebx
	ret
_fft_complex_scaled_2	endp
	fill 12

; Transforms four numbers forward.
; @asm 0x352c88 intel
	transform_4 _fft_complex_forward_4, 24, 8, 12, 28
	fill 2

; Transforms four numbers back.
; @asm 0x352d48 intel
	transform_4 _fft_complex_inverse_4, 8, 24, 28, 12
	fill 2

; Transforms four numbers forward and multiplies the result by the factor.
; @asm 0x352e08 intel
	transform_norm_4 _fft_complex_forward_scaled_4, 24, 8, 12, 28
	fill 13

; Transforms four numbers back and multiplies the result by the factor.
; @asm 0x352ef8 intel
	transform_norm_4 _fft_complex_inverse_scaled_4, 8, 24, 28, 12
	fill 13

; Transforms eight numbers forward. First come two transforms of four, over the elements with even and with odd index. Their results 0, 2, 1 and
; 3 go to the places of these elements in `to` for a while, the even ones whole, of the odd ones only the real parts: their imaginary parts stay
; in registers and on the stack. The last step overwrites all this. In it result k of the odd ones is turned by k eighths of a circle, clockwise
; forward and the other way for the inverse; the sum with result k of the even ones is element k, the difference element k + 4.
; The three transforms below are built alike.
; void fft_complex_forward_8(const float *from, float *to)
; @asm 0x352fe8 intel
	public _fft_complex_forward_8
_fft_complex_forward_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
even_2_r	textequ <[esp + 4]>
even_0_i	textequ <[esp + 8]>
even_2_i	textequ <[esp + 12]>
even_1_r	textequ <[esp + 16]>
even_1_i	textequ <[esp + 20]>
even_3_r	textequ <[esp + 24]>
even_3_i	textequ <[esp + 28]>
odd_0_r	textequ <[esp + 32]>
odd_2_r	textequ <[esp + 36]>
odd_2_i	textequ <[esp + 40]>
odd_3_r	textequ <[esp + 44]>
odd_3_i	textequ <[esp + 48]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 64
	mov eax, from
	mov edx, to
	; elements 0, 4, 2, 6
	movss xmm6, [eax]
	movss xmm0, [eax + 32]
	movss xmm2, xmm6
	addss xmm2, xmm0
	subss xmm6, xmm0
	movss xmm4, [eax + 16]
	movss xmm0, [eax + 48]
	movss xmm1, xmm4
	addss xmm1, xmm0
	subss xmm4, xmm0
	movss xmm5, xmm2
	addss xmm5, xmm1
	movss [edx], xmm5
	subss xmm2, xmm1
	movss even_2_r, xmm2
	movss [edx + 16], xmm2
	movss xmm0, [eax + 36]
	movss xmm3, [eax + 4]
	movss xmm2, xmm3
	addss xmm2, xmm0
	subss xmm3, xmm0
	movss xmm1, [eax + 20]
	movss xmm7, [eax + 52]
	movss xmm0, xmm1
	addss xmm0, xmm7
	subss xmm1, xmm7
	movss xmm7, xmm2
	addss xmm7, xmm0
	movss even_0_i, xmm7
	subss xmm2, xmm0
	movss xmm0, xmm6
	movss [edx + 4], xmm7
	addss xmm0, xmm1
	subss xmm6, xmm1
	movss even_2_i, xmm2
	movss [edx + 20], xmm2
	movss even_1_r, xmm0
	movss [edx + 32], xmm0
	movss xmm0, xmm3
	subss xmm0, xmm4
	addss xmm4, xmm3
	movss even_1_i, xmm0
	movss [edx + 36], xmm0
	movss even_3_r, xmm6
	movss [edx + 48], xmm6
	movss even_3_i, xmm4
	movss [edx + 52], xmm4
	; elements 1, 5, 3, 7
	movss xmm6, [eax + 8]
	movss xmm0, [eax + 40]
	movss xmm2, xmm6
	addss xmm2, xmm0
	subss xmm6, xmm0
	movss xmm7, [eax + 24]
	movss xmm0, [eax + 56]
	movss xmm1, xmm7
	addss xmm1, xmm0
	subss xmm7, xmm0
	movss xmm0, xmm2
	addss xmm0, xmm1
	movss odd_0_r, xmm0
	subss xmm2, xmm1
	movss [edx + 8], xmm0
	movss odd_2_r, xmm2
	movss [edx + 24], xmm2
	movss xmm0, [eax + 12]
	movss xmm1, [eax + 44]
	movss xmm4, xmm0
	addss xmm4, xmm1
	subss xmm0, xmm1
	movss xmm1, [eax + 28]
	movss xmm2, [eax + 60]
	movss xmm3, xmm1
	addss xmm3, xmm2
	subss xmm1, xmm2
	movss xmm2, xmm4
	addss xmm2, xmm3
	subss xmm4, xmm3
	movss xmm3, xmm6
	movss odd_2_i, xmm4
	addss xmm3, xmm1
	movss xmm4, xmm0
	movss [edx + 40], xmm3
	subss xmm4, xmm7
	subss xmm6, xmm1
	movss odd_3_r, xmm6
	addss xmm7, xmm0
	movss xmm1, xmm5
	movss [edx + 56], xmm6
	; both together
	movss xmm0, odd_0_r
	addss xmm1, xmm0
	movss odd_3_i, xmm7
	movss xmm6, even_0_i
	movss xmm7, xmm6
	addss xmm7, xmm2
	subss xmm5, xmm0
	subss xmm6, xmm2
	movss xmm0, xmm3
	addss xmm0, xmm4
	mulss xmm0, _g_root_half
	subss xmm4, xmm3
	mulss xmm4, _g_root_half
	movss xmm2, even_1_i
	movss [edx], xmm1
	movss xmm1, even_1_r
	movss xmm3, xmm1
	movss [edx + 4], xmm7
	addss xmm3, xmm0
	movss xmm7, xmm2
	addss xmm7, xmm4
	subss xmm1, xmm0
	subss xmm2, xmm4
	movss [edx + 40], xmm1
	movss xmm4, even_2_r
	movss xmm0, odd_2_i
	movss [edx + 44], xmm2
	movss xmm1, odd_2_r
	movss [edx + 8], xmm3
	movss xmm3, xmm4
	addss xmm3, xmm0
	movss [edx + 12], xmm7
	subss xmm4, xmm0
	movss [edx + 32], xmm5
	movss xmm5, even_2_i
	movss xmm2, xmm5
	movss [edx + 36], xmm6
	subss xmm2, xmm1
	addss xmm5, xmm1
	movss xmm6, odd_3_r
	movss xmm0, xmm6
	movss xmm1, odd_3_i
	subss xmm0, xmm1
	mulss xmm0, _g_minus_root_half
	addss xmm1, xmm6
	mulss xmm1, _g_minus_root_half
	movss [edx + 16], xmm3
	movss [edx + 20], xmm2
	movss xmm2, even_3_r
	movss xmm6, xmm2
	addss xmm6, xmm0
	movss xmm3, even_3_i
	movss xmm7, xmm3
	addss xmm7, xmm1
	subss xmm2, xmm0
	subss xmm3, xmm1
	movss [edx + 56], xmm2
	movss [edx + 60], xmm3
	movss [edx + 24], xmm6
	movss [edx + 28], xmm7
	movss [edx + 48], xmm4
	movss [edx + 52], xmm5
	mov esp, ebx
	pop ebx
	ret
_fft_complex_forward_8	endp
	fill 12

; Transforms eight numbers back.
; void fft_complex_inverse_8(const float *from, float *to)
; @asm 0x3532c8 intel
	public _fft_complex_inverse_8
_fft_complex_inverse_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
even_2_r	textequ <[esp + 4]>
even_0_i	textequ <[esp + 8]>
even_2_i	textequ <[esp + 12]>
even_3_r	textequ <[esp + 16]>
even_3_i	textequ <[esp + 20]>
even_1_r	textequ <[esp + 24]>
even_1_i	textequ <[esp + 28]>
odd_0_r	textequ <[esp + 32]>
odd_2_r	textequ <[esp + 36]>
odd_2_i	textequ <[esp + 40]>
odd_3_r	textequ <[esp + 44]>
odd_3_i	textequ <[esp + 48]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 64
	mov eax, from
	mov edx, to
	; elements 0, 4, 2, 6
	movss xmm6, [eax]
	movss xmm0, [eax + 32]
	movss xmm2, xmm6
	addss xmm2, xmm0
	subss xmm6, xmm0
	movss xmm4, [eax + 16]
	movss xmm0, [eax + 48]
	movss xmm1, xmm4
	addss xmm1, xmm0
	subss xmm4, xmm0
	movss xmm5, xmm2
	addss xmm5, xmm1
	movss [edx], xmm5
	subss xmm2, xmm1
	movss even_2_r, xmm2
	movss [edx + 16], xmm2
	movss xmm0, [eax + 36]
	movss xmm3, [eax + 4]
	movss xmm2, xmm3
	addss xmm2, xmm0
	subss xmm3, xmm0
	movss xmm1, [eax + 20]
	movss xmm7, [eax + 52]
	movss xmm0, xmm1
	addss xmm0, xmm7
	subss xmm1, xmm7
	movss xmm7, xmm2
	addss xmm7, xmm0
	movss even_0_i, xmm7
	subss xmm2, xmm0
	movss xmm0, xmm6
	movss [edx + 4], xmm7
	addss xmm0, xmm1
	subss xmm6, xmm1
	movss even_2_i, xmm2
	movss [edx + 20], xmm2
	movss even_3_r, xmm0
	movss [edx + 48], xmm0
	movss xmm0, xmm3
	subss xmm0, xmm4
	addss xmm4, xmm3
	movss even_3_i, xmm0
	movss [edx + 52], xmm0
	movss even_1_r, xmm6
	movss [edx + 32], xmm6
	movss even_1_i, xmm4
	movss [edx + 36], xmm4
	; elements 1, 5, 3, 7
	movss xmm6, [eax + 8]
	movss xmm0, [eax + 40]
	movss xmm3, xmm6
	addss xmm3, xmm0
	subss xmm6, xmm0
	movss xmm0, [eax + 24]
	movss xmm1, [eax + 56]
	movss xmm2, xmm0
	addss xmm2, xmm1
	subss xmm0, xmm1
	movss xmm1, xmm3
	addss xmm1, xmm2
	movss odd_0_r, xmm1
	subss xmm3, xmm2
	movss [edx + 8], xmm1
	movss odd_2_r, xmm3
	movss [edx + 24], xmm3
	movss xmm7, [eax + 12]
	movss xmm1, [eax + 44]
	movss xmm4, xmm7
	addss xmm4, xmm1
	subss xmm7, xmm1
	movss xmm1, [eax + 28]
	movss xmm2, [eax + 60]
	movss xmm3, xmm1
	addss xmm3, xmm2
	subss xmm1, xmm2
	movss xmm2, xmm4
	addss xmm2, xmm3
	subss xmm4, xmm3
	movss xmm3, xmm6
	movss odd_2_i, xmm4
	subss xmm3, xmm1
	movss xmm4, xmm0
	movss [edx + 40], xmm3
	addss xmm4, xmm7
	addss xmm6, xmm1
	movss odd_3_r, xmm6
	subss xmm7, xmm0
	movss xmm1, xmm5
	movss [edx + 56], xmm6
	; both together
	movss xmm0, odd_0_r
	addss xmm1, xmm0
	movss odd_3_i, xmm7
	movss xmm6, even_0_i
	movss xmm7, xmm6
	addss xmm7, xmm2
	subss xmm5, xmm0
	subss xmm6, xmm2
	movss xmm0, xmm3
	subss xmm0, xmm4
	mulss xmm0, _g_root_half
	addss xmm4, xmm3
	mulss xmm4, _g_root_half
	movss xmm2, even_1_i
	movss [edx], xmm1
	movss xmm1, even_1_r
	movss xmm3, xmm1
	movss [edx + 4], xmm7
	addss xmm3, xmm0
	movss xmm7, xmm2
	addss xmm7, xmm4
	subss xmm1, xmm0
	subss xmm2, xmm4
	movss [edx + 40], xmm1
	movss xmm4, even_2_r
	movss xmm0, odd_2_i
	movss [edx + 44], xmm2
	movss xmm1, odd_2_r
	movss [edx + 8], xmm3
	movss xmm3, xmm4
	subss xmm3, xmm0
	movss [edx + 12], xmm7
	addss xmm4, xmm0
	movss [edx + 32], xmm5
	movss xmm5, even_2_i
	movss xmm2, xmm5
	movss [edx + 36], xmm6
	addss xmm2, xmm1
	subss xmm5, xmm1
	movss xmm6, odd_3_r
	movss xmm0, xmm6
	movss xmm1, odd_3_i
	addss xmm0, xmm1
	mulss xmm0, _g_minus_root_half
	subss xmm1, xmm6
	mulss xmm1, _g_minus_root_half
	movss [edx + 16], xmm3
	movss [edx + 20], xmm2
	movss xmm2, even_3_r
	movss xmm6, xmm2
	addss xmm6, xmm0
	movss xmm3, even_3_i
	movss xmm7, xmm3
	addss xmm7, xmm1
	subss xmm2, xmm0
	subss xmm3, xmm1
	movss [edx + 56], xmm2
	movss [edx + 60], xmm3
	movss [edx + 24], xmm6
	movss [edx + 28], xmm7
	movss [edx + 48], xmm4
	movss [edx + 52], xmm5
	mov esp, ebx
	pop ebx
	ret
_fft_complex_inverse_8	endp
	fill 12

; Transforms eight numbers forward, with the factor on the sums and differences of the first step.
; void fft_complex_forward_scaled_8(const float *from, float *to, float factor)
; @asm 0x3535a8 intel
	public _fft_complex_forward_scaled_8
_fft_complex_forward_scaled_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
even_2_r	textequ <[esp + 4]>
even_0_i	textequ <[esp + 8]>
even_2_i	textequ <[esp + 12]>
even_3_r	textequ <[esp + 16]>
even_3_i	textequ <[esp + 20]>
even_1_r	textequ <[esp + 24]>
even_1_i	textequ <[esp + 28]>
odd_0_r	textequ <[esp + 32]>
odd_2_r	textequ <[esp + 36]>
odd_2_i	textequ <[esp + 40]>
odd_3_r	textequ <[esp + 44]>
odd_3_i	textequ <[esp + 48]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 64
	mov eax, from
	mov edx, to
	; elements 0, 4, 2, 6
	movss xmm6, [eax]
	movss xmm0, [eax + 32]
	movss xmm2, xmm6
	addss xmm2, xmm0
	mulss xmm2, factor
	subss xmm6, xmm0
	mulss xmm6, factor
	movss xmm5, [eax + 16]
	movss xmm0, [eax + 48]
	movss xmm1, xmm5
	addss xmm1, xmm0
	mulss xmm1, factor
	subss xmm5, xmm0
	mulss xmm5, factor
	movss xmm0, xmm2
	addss xmm0, xmm1
	subss xmm2, xmm1
	movss [edx], xmm0
	movss even_2_r, xmm2
	movss [edx + 16], xmm2
	movss xmm1, [eax + 36]
	movss xmm4, [eax + 4]
	movss xmm3, xmm4
	addss xmm3, xmm1
	mulss xmm3, factor
	subss xmm4, xmm1
	mulss xmm4, factor
	movss xmm2, [eax + 20]
	movss xmm7, [eax + 52]
	movss xmm1, xmm2
	addss xmm1, xmm7
	mulss xmm1, factor
	subss xmm2, xmm7
	mulss xmm2, factor
	movss xmm7, xmm3
	addss xmm7, xmm1
	subss xmm3, xmm1
	movss even_0_i, xmm7
	movss xmm1, xmm6
	subss xmm1, xmm2
	movss [edx + 4], xmm7
	addss xmm6, xmm2
	movss even_2_i, xmm3
	movss [edx + 20], xmm3
	movss even_3_r, xmm1
	movss [edx + 48], xmm1
	movss xmm1, xmm5
	addss xmm1, xmm4
	subss xmm4, xmm5
	movss even_3_i, xmm1
	movss [edx + 52], xmm1
	movss even_1_r, xmm6
	movss [edx + 32], xmm6
	movss even_1_i, xmm4
	movss [edx + 36], xmm4
	; elements 1, 5, 3, 7
	movss xmm7, [eax + 8]
	movss xmm1, [eax + 40]
	movss xmm3, xmm7
	addss xmm3, xmm1
	mulss xmm3, factor
	subss xmm7, xmm1
	mulss xmm7, factor
	movss xmm5, [eax + 24]
	movss xmm1, [eax + 56]
	movss xmm2, xmm5
	addss xmm2, xmm1
	mulss xmm2, factor
	subss xmm5, xmm1
	mulss xmm5, factor
	movss xmm1, xmm3
	addss xmm1, xmm2
	subss xmm3, xmm2
	movss odd_0_r, xmm1
	movss [edx + 8], xmm1
	movss odd_2_r, xmm3
	movss [edx + 24], xmm3
	movss xmm1, [eax + 12]
	movss xmm2, [eax + 44]
	movss xmm4, xmm1
	addss xmm4, xmm2
	mulss xmm4, factor
	subss xmm1, xmm2
	mulss xmm1, factor
	movss xmm2, [eax + 28]
	movss xmm6, [eax + 60]
	movss xmm3, xmm2
	addss xmm3, xmm6
	mulss xmm3, factor
	subss xmm2, xmm6
	mulss xmm2, factor
	movss xmm6, xmm4
	addss xmm6, xmm3
	subss xmm4, xmm3
	movss xmm3, xmm7
	movss odd_2_i, xmm4
	subss xmm3, xmm2
	addss xmm7, xmm2
	movss odd_3_r, xmm3
	; both together
	movss xmm2, odd_0_r
	movss xmm4, even_0_i
	movss [edx + 56], xmm3
	movss xmm3, xmm5
	addss xmm3, xmm1
	movss odd_3_i, xmm3
	subss xmm1, xmm5
	movss xmm3, xmm0
	movss [edx + 40], xmm7
	addss xmm3, xmm2
	movss xmm5, xmm4
	addss xmm5, xmm6
	subss xmm0, xmm2
	subss xmm4, xmm6
	movss xmm2, xmm7
	addss xmm2, xmm1
	mulss xmm2, _g_root_half
	subss xmm1, xmm7
	mulss xmm1, _g_root_half
	movss [edx], xmm3
	movss xmm3, even_1_r
	movss xmm6, xmm3
	movss [edx + 4], xmm5
	addss xmm6, xmm2
	movss xmm5, even_1_i
	movss xmm7, xmm5
	addss xmm7, xmm1
	subss xmm3, xmm2
	movss [edx + 40], xmm3
	subss xmm5, xmm1
	movss xmm2, odd_2_i
	movss [edx + 44], xmm5
	movss xmm1, even_2_i
	movss xmm5, xmm1
	movss [edx + 8], xmm6
	movss xmm3, odd_2_r
	subss xmm5, xmm3
	movss [edx + 12], xmm7
	addss xmm1, xmm3
	movss xmm6, odd_3_r
	movss [edx + 32], xmm0
	movss xmm0, even_2_r
	movss xmm3, odd_3_i
	movss [edx + 36], xmm4
	movss xmm4, xmm0
	addss xmm4, xmm2
	subss xmm0, xmm2
	movss xmm2, xmm6
	subss xmm2, xmm3
	mulss xmm2, _g_minus_root_half
	addss xmm3, xmm6
	mulss xmm3, _g_minus_root_half
	movss [edx + 16], xmm4
	movss xmm4, even_3_r
	movss xmm6, xmm4
	movss [edx + 20], xmm5
	addss xmm6, xmm2
	movss xmm5, even_3_i
	movss xmm7, xmm5
	addss xmm7, xmm3
	subss xmm4, xmm2
	movss [edx + 56], xmm4
	subss xmm5, xmm3
	movss [edx + 60], xmm5
	movss [edx + 24], xmm6
	movss [edx + 28], xmm7
	movss [edx + 48], xmm0
	movss [edx + 52], xmm1
	mov esp, ebx
	pop ebx
	ret
_fft_complex_forward_scaled_8	endp
	fill 12

; Transforms eight numbers back, with the factor on the sums and differences of the first step.
; void fft_complex_inverse_scaled_8(const float *from, float *to, float factor)
; @asm 0x3538d8 intel
	public _fft_complex_inverse_scaled_8
_fft_complex_inverse_scaled_8	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
even_2_r	textequ <[esp + 4]>
even_0_i	textequ <[esp + 8]>
even_2_i	textequ <[esp + 12]>
even_3_r	textequ <[esp + 16]>
even_3_i	textequ <[esp + 20]>
even_1_r	textequ <[esp + 24]>
even_1_i	textequ <[esp + 28]>
odd_0_r	textequ <[esp + 32]>
odd_2_r	textequ <[esp + 36]>
odd_2_i	textequ <[esp + 40]>
odd_3_r	textequ <[esp + 44]>
odd_3_i	textequ <[esp + 48]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 64
	mov eax, from
	mov edx, to
	; elements 0, 4, 2, 6
	movss xmm6, [eax]
	movss xmm0, [eax + 32]
	movss xmm2, xmm6
	addss xmm2, xmm0
	mulss xmm2, factor
	subss xmm6, xmm0
	mulss xmm6, factor
	movss xmm5, [eax + 16]
	movss xmm0, [eax + 48]
	movss xmm1, xmm5
	addss xmm1, xmm0
	mulss xmm1, factor
	subss xmm5, xmm0
	mulss xmm5, factor
	movss xmm0, xmm2
	addss xmm0, xmm1
	subss xmm2, xmm1
	movss [edx], xmm0
	movss even_2_r, xmm2
	movss [edx + 16], xmm2
	movss xmm1, [eax + 36]
	movss xmm4, [eax + 4]
	movss xmm3, xmm4
	addss xmm3, xmm1
	mulss xmm3, factor
	subss xmm4, xmm1
	mulss xmm4, factor
	movss xmm2, [eax + 20]
	movss xmm7, [eax + 52]
	movss xmm1, xmm2
	addss xmm1, xmm7
	mulss xmm1, factor
	subss xmm2, xmm7
	mulss xmm2, factor
	movss xmm7, xmm3
	addss xmm7, xmm1
	subss xmm3, xmm1
	movss even_0_i, xmm7
	movss xmm1, xmm6
	addss xmm1, xmm2
	movss [edx + 4], xmm7
	subss xmm6, xmm2
	movss even_2_i, xmm3
	movss [edx + 20], xmm3
	movss even_3_r, xmm1
	movss [edx + 48], xmm1
	movss xmm1, xmm4
	subss xmm1, xmm5
	addss xmm5, xmm4
	movss even_3_i, xmm1
	movss [edx + 52], xmm1
	movss even_1_r, xmm6
	movss [edx + 32], xmm6
	movss even_1_i, xmm5
	movss [edx + 36], xmm5
	; elements 1, 5, 3, 7
	movss xmm7, [eax + 8]
	movss xmm1, [eax + 40]
	movss xmm4, xmm7
	addss xmm4, xmm1
	mulss xmm4, factor
	subss xmm7, xmm1
	mulss xmm7, factor
	movss xmm1, [eax + 24]
	movss xmm2, [eax + 56]
	movss xmm3, xmm1
	addss xmm3, xmm2
	mulss xmm3, factor
	subss xmm1, xmm2
	mulss xmm1, factor
	movss xmm2, xmm4
	addss xmm2, xmm3
	subss xmm4, xmm3
	movss odd_0_r, xmm2
	movss [edx + 8], xmm2
	movss odd_2_r, xmm4
	movss [edx + 24], xmm4
	movss xmm4, [eax + 12]
	movss xmm2, [eax + 44]
	movss xmm5, xmm4
	addss xmm5, xmm2
	mulss xmm5, factor
	subss xmm4, xmm2
	mulss xmm4, factor
	movss xmm2, [eax + 28]
	movss xmm6, [eax + 60]
	movss xmm3, xmm2
	addss xmm3, xmm6
	mulss xmm3, factor
	subss xmm2, xmm6
	mulss xmm2, factor
	movss xmm6, xmm5
	addss xmm6, xmm3
	subss xmm5, xmm3
	movss xmm3, xmm7
	movss odd_2_i, xmm5
	addss xmm3, xmm2
	subss xmm7, xmm2
	movss odd_3_r, xmm3
	; both together
	movss xmm2, odd_0_r
	movss [edx + 56], xmm3
	movss xmm3, xmm4
	subss xmm3, xmm1
	movss odd_3_i, xmm3
	addss xmm1, xmm4
	movss xmm3, xmm0
	movss [edx + 40], xmm7
	addss xmm3, xmm2
	movss xmm4, even_0_i
	movss xmm5, xmm4
	addss xmm5, xmm6
	subss xmm0, xmm2
	subss xmm4, xmm6
	movss xmm2, xmm7
	subss xmm2, xmm1
	mulss xmm2, _g_root_half
	addss xmm1, xmm7
	mulss xmm1, _g_root_half
	movss [edx], xmm3
	movss xmm3, even_1_r
	movss xmm6, xmm3
	movss [edx + 4], xmm5
	addss xmm6, xmm2
	movss xmm5, even_1_i
	movss xmm7, xmm5
	addss xmm7, xmm1
	subss xmm3, xmm2
	movss [edx + 40], xmm3
	subss xmm5, xmm1
	movss xmm2, odd_2_i
	movss [edx + 44], xmm5
	movss xmm1, even_2_i
	movss xmm5, xmm1
	movss [edx + 8], xmm6
	movss xmm3, odd_2_r
	addss xmm5, xmm3
	movss [edx + 12], xmm7
	subss xmm1, xmm3
	movss xmm6, odd_3_r
	movss [edx + 32], xmm0
	movss xmm0, even_2_r
	movss xmm3, odd_3_i
	movss [edx + 36], xmm4
	movss xmm4, xmm0
	subss xmm4, xmm2
	addss xmm0, xmm2
	movss xmm2, xmm6
	addss xmm2, xmm3
	mulss xmm2, _g_minus_root_half
	subss xmm3, xmm6
	mulss xmm3, _g_minus_root_half
	movss [edx + 16], xmm4
	movss xmm4, even_3_r
	movss xmm6, xmm4
	movss [edx + 20], xmm5
	addss xmm6, xmm2
	movss xmm5, even_3_i
	movss xmm7, xmm5
	addss xmm7, xmm3
	subss xmm4, xmm2
	movss [edx + 56], xmm4
	subss xmm5, xmm3
	movss [edx + 60], xmm5
	movss [edx + 24], xmm6
	movss [edx + 28], xmm7
	movss [edx + 48], xmm0
	movss [edx + 52], xmm1
	mov esp, ebx
	pop ebx
	ret
_fft_complex_inverse_scaled_8	endp

_TEXT	ends
	end
