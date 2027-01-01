; Intel's signal processing library: Fourier transforms of real numbers, the functions that are called from outside. ippsFFTInitAlloc_R_32f
; makes the description of a transform and ippsFFTFree_R_32f releases it; ippsFFTFwd_RToCCS_32f goes forward, ippsFFTInv_CCSToR_32f back;
; ippsFFTGetBufSize_R_32f tells the size of the work space.
;
; Output of Intel's C compiler, not of VC and not written by hand: every function aligns the stack to 16 through ebx (`push ebx; mov ebx, esp;
; and esp, -16`) and reads its arguments at [ebx + 8] on; arguments of functions that take them off are pushed, all others are stored to the bottom of
; the frame. A word built from a byte with shifts clears the small structure in 19 stores. Some paths share an epilogue.
; The filler in front of loops has the forms of that compiler. So it is here as assembly with the compiler's own registers and slots.
;
; spec, the description of a transform, 4ch bytes:
;   0  6: a transform of real numbers         4  order, the length is n = 2^order, up to 2^30
;   8  the forward result is multiplied by the factor at 16; 12: the inverse result
;  16  factor: 1/n or 1/sqrt(n), 0 if neither has one     20  hint of the caller, not used here
;  24  bytes needed for the work space, 0 for lengths up to 8
;  28  order of the elements (fft_make_swap_table, fft_make_order_table)      32  factors of the radix-4 passes
;  44  factors of the step from n/2 complex numbers to the spectrum of n real ones (fft_recombine_real), 48: of the step back
;  36 to 72: also the tables for long transforms, see fft_tables.asm
; The spectrum has n/2 + 1 complex numbers, each as two floats, real part first; Intel's names call this order CCS. The first and the last
; number are real: their real parts are floats 0 and n. The forward transform writes 0 as their imaginary parts, the inverse one does not look
; at these. For n = 1 there is a single number.
; Results: 0, -8 null pointer, -9 no memory, -15 bad order, -16 bad flag, -17 no such description.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _fft_make_swap_table:near
	extern _fft_make_order_table:near
	extern _fft_make_sine_table:near
	extern _fft_make_long_tables:near
	extern _fft_forward_long:near
	extern _fft_inverse_long:near
	extern _fft_make_pass_factors:near
	extern _ippsMalloc_8u@4:near
	extern _ippsFree@4:near
	extern _fft_make_real_factors:near
	extern _fft_make_spectrum_factors:near
	extern _swap_order_complex:near
	extern _copy_order_complex:near
	extern _fft_radix4_forward_to:near
	extern _fft_radix4_forward:near
	extern _fft_radix4_inverse_to:near
	extern _fft_radix4_inverse:near
	extern _scale_floats:near
	extern _fft_recombine_real:near
	extern _fft_recombine_real_to:near	; void (const float *from, float *to, int count, int direction, const float *factors)
	extern _g_short_forward_scaled:dword	; for n = 1, 2, 4, 8, with a factor (n = 1 here, the others in fft_short.asm)
	extern _g_short_forward:dword	; without
	extern _g_short_inverse_scaled:dword	; the same back
	extern _g_short_inverse:dword
	extern _g_fft_one:dword	; 1
	include ipps_filler.inc

; Frees the table whose address the spec (edi) has at offset `at`, if there is one.
release_table macro at
	local none
	mov eax, [edi + at]
	test eax, eax
	je none
	push eax
	call _ippsFree@4
none:
	endm

; Puts the caller's work space, from the next multiple of 16 on, in esi. Goes to have_work if the transform needs none, and to make_work, with
; the size in edx, if the caller gave none. spec_register holds the spec.
align_work macro spec_register
	mov edx, [spec_register + 24]
	test edx, edx
	jle have_work
	mov eax, work
	test eax, eax
	je make_work
	mov edx, work
	mov esi, edx
	and esi, 0fh
	neg esi
	and esi, 0fh
	add esi, edx
	endm

; The two ends of a transform that are out of the way: make_work, where align_work goes, allocates the work space in esi and goes back to
; have_work, or returns -9; null_pointer returns -8.
allocate_work_or_fail macro
make_work:
	push edx
	call _ippsMalloc_8u@4
	mov esi, eax
	test esi, esi
	jne have_work
	mov eax, 0fffffff7h
	add esp, 52
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
null_pointer:
	mov eax, 0fffffff8h
	add esp, 52
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
	endm

; Makes edi, the order, the length n, and multiplies the forward result by the factor of the spec (ebp) if its flag says so; without that it goes
; to recombine.
scale_forward_result macro
	mov eax, 1
	mov ecx, edi
	mov edi, eax
	shl edi, cl
	mov edx, [ebp + 8]
	test edx, edx
	je recombine
	mov edx, [ebp + 16]
	mov ecx, to
	mov [esp], edx
	mov [esp + 4], ecx
	mov [esp + 8], edi
	call _scale_floats
	endm

; Ends a transform with the result 0.
return_success macro
	xor eax, eax
	add esp, 52
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
	endm

; Frees the work space in esi, unless the caller gave it (`work`), and ends the transform with the result 0.
release_work_and_return macro
	local finished
	test esi, esi
	je finished
	mov edx, work
	test edx, edx
	jne finished
	push esi
	call _ippsFree@4
finished:
	return_success
	endm

_TEXT	segment para public 'CODE'

; Makes the tables of a complex transform of length 2^order and works out how many bytes of work space it needs.
; int fft_make_complex_tables(spec *spec, int order, const float *sine, int sine_order)
; sine: table of sines; if it is 0, one is made here and released again. Up to order 10 the work space holds the whole vector, above it 1024
; elements and the buffer for the columns. Either way it has 16 bytes more, to reach a multiple of 16. Returns 0, or -9 without memory; what
; was made by then stays in the spec.
; @asm 0x3552d8 intel
	public _fft_make_complex_tables
_fft_make_complex_tables	proc near
spec	textequ <[ebx + 8]>
order	textequ <[ebx + 12]>
sine	textequ <[ebx + 16]>
sine_order	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	push ebp
	sub esp, 20
	mov edx, spec
	mov esi, order
	mov ebp, sine
	mov edi, sine_order
	cmp esi, 9                        ; The order selects a table of input positions or a list of swaps.
	mov dword ptr [edx + 28], 0
	jg long_order
	mov [esp], esi
	call _fft_make_order_table
	mov edx, spec
	mov [edx + 28], eax
	jmp have_order
long_order:
	mov [esp], esi
	call _fft_make_swap_table
	mov edx, spec
	mov [edx + 28], eax
have_order:                           ; Reuse the caller's sine table if there is one.
	test eax, eax
	je no_memory
	mov edx, sine
	test edx, edx
	je make_sine
have_sine:                            ; Long transforms also need tables for joining blocks.
	cmp esi, 10
	jle short_factors
	mov edx, spec
	mov dword ptr [edx + 24], 0
	mov [esp], edx
	mov [esp + 4], esi
	mov [esp + 8], ebp
	mov [esp + 12], edi
	call _fft_make_long_tables
	mov esi, eax
	test esi, esi
	jne release_sine
	mov ecx, spec
	mov edx, [ecx + 24]
	add edx, 2010h
	mov [ecx + 24], edx
	xor esi, esi
	jmp release_sine
short_factors:                        ; For a single transform, reserve room for the entire vector plus alignment.
	mov [esp], esi
	mov [esp + 4], ebp
	mov [esp + 8], edi
	call _fft_make_pass_factors
	mov edx, spec
	test eax, eax
	mov [edx + 32], eax
	je no_factors
	mov edx, 1
	mov ecx, esi
	shl edx, cl
	lea esi, [edx*8 + 16]
	mov edi, spec
	mov [edi + 24], esi
	xor esi, esi
release_sine:                         ; Only the temporary sine table made here belongs to this call.
	mov edx, sine
	cmp ebp, edx
	je done
	push ebp
	call _ippsFree@4
done:
	mov eax, esi
	add esp, 20
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
no_factors:
	mov esi, 0fffffff7h
	jmp release_sine
make_sine:
	mov [esp], esi
	call _fft_make_sine_table
	mov ebp, eax
	test ebp, ebp
	je no_memory
	mov edi, esi
	jmp have_sine
no_memory:
	mov eax, 0fffffff7h
	add esp, 20
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
_fft_make_complex_tables	endp
	fill 9

; Releases the tables and the description of a transform.
; void fft_delete_spec(spec *spec)
; @asm 0x3553e8 intel
	public _fft_delete_spec
_fft_delete_spec	proc near
spec	textequ <[ebx + 8]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	sub esp, 12
	mov edi, spec
	test edi, edi
	je done
	release_table 28
	release_table 32
	release_table 36
	release_table 40
	release_table 44
	release_table 48
	release_table 52
	release_table 56
	release_table 60
	release_table 64
	release_table 68
	release_table 72
	mov dword ptr [edi], 0
	push edi
	call _ippsFree@4
done:
	add esp, 12
	pop edi
	mov esp, ebx
	pop ebx
	ret
_fft_delete_spec	endp
	fill 11

; Makes the description of a transform of 2^order real numbers, order 0 to 30. Returns 0, or a number below 0 for wrong arguments or without
; memory; *result is written only if all went well. `flag` says where to divide by n: 1 forward, 2 inverse, 4 both by its root, 8 nowhere.
; int __stdcall ippsFFTInitAlloc_R_32f(spec **result, int order, int flag, int hint)
; @asm 0x3554b8 intel
	public _ippsFFTInitAlloc_R_32f@16
_ippsFFTInitAlloc_R_32f@16	proc near
result	textequ <[ebx + 8]>
order	textequ <[ebx + 12]>
flag	textequ <[ebx + 16]>
hint	textequ <[ebx + 20]>
sine	textequ <[esp + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	push ebp
	sub esp, 36
	mov eax, result
	mov ebp, order
	mov edi, flag
	test eax, eax
	je null_pointer
	test ebp, ebp
	jl bad_order
	cmp ebp, 30
	jle good_order
bad_order:
	mov eax, 0fffffff1h
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
good_order:                           ; Start with empty table pointers so a later failure can free a partial description.
	push 76
	call _ippsMalloc_8u@4
	mov esi, eax
	test esi, esi
	je no_memory
	xor edx, edx
	and edx, 0ffh
	mov eax, edx
	shl eax, 8
	or edx, eax
	mov eax, edx
	shl eax, 16
	or edx, eax
	mov [esi], edx
	mov [esi + 4], edx
	mov [esi + 8], edx
	mov [esi + 12], edx
	mov [esi + 16], edx
	mov [esi + 20], edx
	mov [esi + 24], edx
	mov [esi + 28], edx
	mov [esi + 32], edx
	mov [esi + 36], edx
	mov [esi + 40], edx
	mov [esi + 44], edx
	mov [esi + 48], edx
	mov [esi + 52], edx
	mov [esi + 56], edx
	mov [esi + 60], edx
	mov [esi + 64], edx
	mov [esi + 68], edx
	mov [esi + 72], edx
	mov dword ptr [esi], 6
	mov edx, hint
	mov ecx, ebp
	mov [esi + 4], ebp
	mov [esi + 20], edx
	mov edx, 1
	shl edx, cl
	cmp edi, 8                        ; The flag chooses which direction to scale, or whether to share the scale between both.
	je divide_none
	cmp edi, 4
	je divide_both
	cmp edi, 1
	je divide_forward
	cmp edi, 2
	je divide_inverse
	mov edi, 0fffffff0h
fail:                                 ; A bad flag or a failed table allocation discards the description.
	mov [esp], esi
	call _fft_delete_spec
	mov eax, edi
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
divide_inverse:
	mov dword ptr [esi + 8], 0
	movss xmm0, _g_fft_one
	mov dword ptr [esi + 12], 1
	cvtsi2ss xmm1, edx
	divss xmm0, xmm1
	movss [esi + 16], xmm0
have_factor:                          ; Short transforms need neither tables nor a work buffer.
	cmp ebp, 3
	jg long
	mov dword ptr [esi + 24], 0
	mov edx, result
	xor eax, eax
	mov [edx], esi
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
long:                                 ; One temporary sine table supplies all the factors.
	mov [esp], ebp
	call _fft_make_sine_table
	mov sine, eax
	mov edx, eax
	test edx, edx
	jne have_sine
	mov edi, 0fffffff7h
	jmp fail
have_sine:                            ; Treat adjacent real samples as one complex sample for the half-length transform.
	mov [esp], esi
	lea edx, [ebp - 1]
	mov edi, eax
	mov [esp + 4], edx
	mov [esp + 8], edi
	mov [esp + 12], ebp
	call _fft_make_complex_tables
	mov edi, eax
	test edi, edi
	jne fail_with_sine
	mov [esp], ebp
	mov edx, sine
	mov [esp + 4], edx
	call _fft_make_real_factors       ; Build the forward conversion from complex results to the real spectrum.
	mov [esi + 44], eax
	test eax, eax
	jne have_real_factors
	mov edi, 0fffffff7h
	jmp fail_with_sine
have_real_factors:                    ; The reverse conversion needs a second set of factors.
	mov [esp], ebp
	mov edx, sine
	mov [esp + 4], edx
	call _fft_make_spectrum_factors
	mov [esi + 48], eax
	test eax, eax
	jne success
	mov edi, 0fffffff7h
fail_with_sine:
	mov edx, sine
	push edx
	call _ippsFree@4
	jmp fail
success:                              ; Release the temporary table before returning the finished description.
	mov edx, sine
	push edx
	call _ippsFree@4
	mov edx, result
	xor eax, eax
	mov [edx], esi
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
divide_forward:
	mov dword ptr [esi + 8], 1
	movss xmm0, _g_fft_one
	mov dword ptr [esi + 12], 0
	cvtsi2ss xmm1, edx
	divss xmm0, xmm1
	movss [esi + 16], xmm0
	jmp have_factor
divide_both:
	mov edi, 1
	movss xmm1, _g_fft_one
	mov [esi + 8], edi
	mov [esi + 12], edi
	cvtsi2ss xmm0, edx
	sqrtss xmm2, xmm0
	divss xmm1, xmm2
	movss [esi + 16], xmm1
	jmp have_factor
divide_none:
	xor edx, edx
	mov [esi + 8], edx
	mov [esi + 12], edx
	jmp have_factor
null_pointer:
	mov eax, 0fffffff8h
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
no_memory:
	mov eax, 0fffffff7h
	add esp, 36
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
_ippsFFTInitAlloc_R_32f@16	endp
	fill 7

; Transforms n real numbers to their spectrum, n/2 + 1 complex numbers.
;
; int __stdcall ippsFFTFwd_RToCCS_32f(const float *from, float *to, const spec *spec, byte *work)
;
; Element k is the sum of from[i] * exp(-2*pi*j*i*k/n), times the factor if the spec has the flag for this direction. `to` may be `from`,
; with room for n + 2 floats (for n = 1 only 2). work: ippsFFTGetBufSize_R_32f bytes at any address, or 0, then it is allocated here; up
; to n = 8 it is not used. Returns 0, or -8, -9 or -17 (see the head of the file).
;
; The steps for a longer vector: each even number and the odd one after it count as one complex number, and these n/2 numbers are
; transformed. Up to 512 of them are read through the order table; more are put in order first, then 1024 go through
; fft_radix4_forward and longer vectors through fft_forward_long. Then (recombine) the first element gives both real ends of the
; spectrum, fft_recombine_real makes all between them, and the last end moves from to[1] to its place. As in the original
; ippsFFTFwd_RToCCS_32f asks after the steps for a longer vector once more whether n is 1 (one_long), though n is 16 at least there,
; so that this jump is never taken. If the work space was allocated here, it is freed at the end.
;
; edi: order, later n; esi: the work space at a multiple of 16.
; @asm 0x355708 intel
	public _ippsFFTFwd_RToCCS_32f@16
_ippsFFTFwd_RToCCS_32f@16	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
spec	textequ <[ebx + 16]>
work	textequ <[ebx + 20]>
half_length	textequ <[esp + 36]>
half_order	textequ <[esp + 40]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	push ebp
	sub esp, 52
	mov ebp, spec
	xor esi, esi
	test ebp, ebp
	je null_pointer
	cmp dword ptr [ebp], 6
	je good_spec
	mov eax, 0ffffffefh
	add esp, 52
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
good_spec:
	mov edx, from
	test edx, edx
	je null_pointer
	mov edx, to
	test edx, edx
	je null_pointer
	mov edi, [ebp + 4]
	cmp edi, 3
	jg long
	mov eax, [ebp + 8]                ; The short routine depends on the order and whether the forward result needs scaling.
	test eax, eax
	je no_factor
	mov eax, from
	mov edx, to
	mov ebp, [ebp + 16]
	mov [esp], eax
	mov [esp + 4], edx
	mov [esp + 8], ebp
	call _g_short_forward_scaled[edi*4]
	jmp unpack_short
no_factor:
	mov eax, from
	mov edx, to
	mov [esp], eax
	mov [esp + 4], edx
	call _g_short_forward[edi*4]
unpack_short:                         ; Move the last real frequency out of the first pair and supply the missing imaginary zeros.
	mov eax, 1
	mov ecx, edi
	shl eax, cl
	cmp eax, 1
	je one_short
	mov ecx, to
	mov edx, [ecx + 4]
	mov [ecx + eax*4], edx
	mov dword ptr [ecx + eax*4 + 4], 0
	mov dword ptr [ecx + 4], 0
success:
	return_success
long:
	align_work ebp
have_work:                            ; Treat each pair of real samples as one complex input.
	lea ecx, [edi - 1]
	mov edx, 1
	mov half_order, ecx
	shl edx, cl
	cmp ecx, 9
	mov half_length, edx
	jle medium
	mov edx, from                     ; Put the pairs in transform order while copying, or swap them in place below.
	mov eax, to
	cmp edx, eax
	je in_place
	mov edx, from
	mov [esp], edx
	mov edx, to
	mov [esp + 4], edx
	mov edx, half_length
	mov [esp + 8], edx
	mov edx, [ebp + 28]
	mov [esp + 12], edx
	call _copy_order_complex
reordered:                            ; Reordered pairs can go through one radix-4 transform or a series of blocks.
	mov edx, half_order
	cmp edx, 10
	jg by_blocks
	mov edx, to
	mov [esp], edx
	mov edx, half_length
	mov [esp + 4], edx
	mov edx, [ebp + 32]
	mov [esp + 8], edx
	mov [esp + 12], esi
	mov dword ptr [esp + 16], 1	; interleaved: the result is in pairs
	call _fft_radix4_forward
	scale_forward_result
	jmp recombine
by_blocks:
	mov [esp], ebp
	mov edx, to
	mov [esp + 4], edx
	mov edx, half_order
	mov [esp + 8], edx
	mov [esp + 12], esi
	call _fft_forward_long
	mov eax, 1
	mov ecx, edi
	mov edi, eax
	shl edi, cl
	jmp recombine
medium:                               ; Smaller orders fold the permutation into the first pass.
	mov edx, from
	mov [esp], edx
	mov edx, to
	mov [esp + 4], edx
	mov edx, half_length
	mov [esp + 8], edx
	mov edx, [ebp + 32]
	mov [esp + 12], edx
	mov edx, [ebp + 28]
	mov [esp + 16], edx
	mov [esp + 20], esi
	call _fft_radix4_forward_to
	scale_forward_result
recombine:                            ; Split the first complex result into the two real endpoints before joining the other pairs.
	mov edx, to
	movss xmm4, [edx + 4]
	movss xmm6, [edx]
	movss xmm5, xmm4
	addss xmm5, xmm6
	subss xmm6, xmm4
	movss [edx], xmm5
	mov ecx, half_length
	movss [edx + 4], xmm6
	mov ebp, [ebp + 44]
	mov [esp], edx
	mov [esp + 4], ecx
	mov dword ptr [esp + 8], 1
	mov [esp + 12], ebp
	call _fft_recombine_real
	cmp edi, 1
	je one_long
	mov ecx, to                       ; Restore the separate slots for the endpoints in the caller's spectrum.
	mov edx, [ecx + 4]
	mov [ecx + edi*4], edx
	mov dword ptr [ecx + edi*4 + 4], 0
	mov dword ptr [ecx + 4], 0
release_work:
	release_work_and_return
one_short:
	mov eax, to
	mov dword ptr [eax + 4], 0
	jmp success
in_place:
	mov edx, to
	mov [esp], edx
	mov edx, half_length
	mov [esp + 4], edx
	mov edx, [ebp + 28]
	mov [esp + 8], edx
	call _swap_order_complex
	jmp reordered
one_long:
	mov edx, to
	mov dword ptr [edx + 4], 0
	jmp release_work
	allocate_work_or_fail
_ippsFFTFwd_RToCCS_32f@16	endp
	fill 6

; Transforms a spectrum of n/2 + 1 complex numbers back to n real ones.
;
; int __stdcall ippsFFTInv_CCSToR_32f(const float *from, float *to, const spec *spec, byte *work)
;
; Without a factor in either direction they come back n times as large. `to` may be `from`. The imaginary parts of the first and the
; last number are not read. work and the results are those of the forward transform.
;
; Up to n = 8 the spectrum is packed into the result first: the real part of number n/2 goes to place 1 (for n = 1 there is none), and the
; transform works in place. As in the original ippsFFTInv_CCSToR_32f has a quick loop for this packing, copy_8, that is never used: it begins
; at n = 16, but the packing is only for n up to 8.
;
; The steps for a longer vector are those of the forward transform in reverse: both real ends give the first of n/2 complex
; numbers, fft_recombine_real_to makes the others, and the complex inverse transform leaves the real numbers one after the other.
;
; ebp: order, later n.
; @asm 0x3559f8 intel
	public _ippsFFTInv_CCSToR_32f@16
_ippsFFTInv_CCSToR_32f@16	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
spec	textequ <[ebx + 16]>
work	textequ <[ebx + 20]>
order	textequ <[esp + 36]>
half_order	textequ <[esp + 40]>
half_length	textequ <[esp + 44]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	push ebp
	sub esp, 52
	mov edi, spec
	xor esi, esi
	test edi, edi
	je null_pointer
	cmp dword ptr [edi], 6
	je good_spec
	mov eax, 0ffffffefh
	add esp, 52
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret 16
good_spec:
	mov edx, from
	test edx, edx
	je null_pointer
	mov edx, to
	test edx, edx
	je null_pointer
	mov ebp, [edi + 4]
	cmp ebp, 3
	jg long
	mov eax, from                     ; Pack the two real endpoints together for the short inverse transform.
	mov edx, [eax]
	mov esi, to
	mov [esi], edx
	mov esi, 1
	mov ecx, ebp
	shl esi, cl
	cmp esi, 1
	jle packed
	mov eax, from
	mov edx, [eax + esi*4]
	mov eax, to
	mov [eax + 4], edx
	mov eax, 2
	lea edx, [esi - 2]
	cmp edx, 2
	jl packed
	lea ecx, [esi - 4]
	cmp ecx, 10
	jl copy_rest
	add esi, -12
	mov ecx, to
	mov order, ebp
	mov ebp, from
	fill 1
copy_8:
	mov edi, [ebp + eax*4]
	mov [ecx + eax*4], edi
	mov edi, [ebp + eax*4 + 4]
	mov [ecx + eax*4 + 4], edi
	mov edi, [ebp + eax*4 + 8]
	mov [ecx + eax*4 + 8], edi
	mov edi, [ebp + eax*4 + 12]
	mov [ecx + eax*4 + 12], edi
	mov edi, [ebp + eax*4 + 16]
	mov [ecx + eax*4 + 16], edi
	mov edi, [ebp + eax*4 + 20]
	mov [ecx + eax*4 + 20], edi
	mov edi, [ebp + eax*4 + 24]
	mov [ecx + eax*4 + 24], edi
	mov edi, [ebp + eax*4 + 28]
	mov [ecx + eax*4 + 28], edi
	add eax, 8
	cmp eax, esi
	jle copy_8
	mov ebp, order
	mov edi, spec
copy_rest:                            ; Finish the interior frequencies one complex pair at a time.
	mov esi, to
	mov edi, from
copy_2:
	mov ecx, [edi + eax*4]
	mov [esi + eax*4], ecx
	mov ecx, [edi + eax*4 + 4]
	mov [esi + eax*4 + 4], ecx
	add eax, 2
	cmp eax, edx
	jle copy_2
	mov edi, spec
packed:                               ; Choose the short routine by order and whether the inverse result needs scaling.
	mov eax, [edi + 12]
	test eax, eax
	je no_factor
	mov eax, to
	mov edx, [edi + 16]
	mov [esp], eax
	mov [esp + 4], eax
	mov [esp + 8], edx
	call _g_short_inverse_scaled[ebp*4]
	jmp success
no_factor:
	mov eax, to
	mov [esp], eax
	mov [esp + 4], eax
	call _g_short_inverse[ebp*4]
success:
	return_success
long:
	align_work edi
have_work:                            ; Combine the endpoints first. Their sum and difference make the first complex sample.
	lea ecx, [ebp - 1]
	mov edx, 1
	mov half_order, ecx
	mov eax, from
	shl edx, cl
	movss xmm5, [eax]
	mov eax, 1
	mov half_length, edx
	mov ecx, ebp
	mov ebp, eax
	shl ebp, cl
	mov ecx, from
	movss xmm3, [ecx + ebp*4]
	movss xmm4, xmm5
	addss xmm4, xmm3
	subss xmm5, xmm3
	mov eax, to
	movss [eax], xmm4
	movss [eax + 4], xmm5
	mov [esp], ecx                    ; Rebuild the remaining pairs from opposite ends of the spectrum.
	mov [esp + 4], eax
	mov [esp + 8], edx
	mov dword ptr [esp + 12], 0ffffffffh
	mov edx, [edi + 48]
	mov [esp + 16], edx
	call _fft_recombine_real_to
	mov edx, half_order               ; Smaller orders can read the inputs in transform order during the first pass.
	cmp edx, 9
	jg long_order
	mov edx, to
	mov ecx, half_length
	mov [esp], edx
	mov [esp + 4], edx
	mov [esp + 8], ecx
	mov edx, [edi + 32]
	mov [esp + 12], edx
	mov edx, [edi + 28]
	mov [esp + 16], edx
	mov [esp + 20], esi
	call _fft_radix4_inverse_to
	mov edx, [edi + 12]
	test edx, edx
	je release_work
	mov edx, [edi + 16]
	mov ecx, to
	mov [esp], edx
	mov [esp + 4], ecx
	mov [esp + 8], ebp
	call _scale_floats
	jmp release_work
long_order:                           ; Larger orders need a separate permutation before the in-place transform.
	mov edx, to
	mov ecx, half_length
	mov [esp], edx
	mov edx, [edi + 28]
	mov [esp + 4], ecx
	mov [esp + 8], edx
	call _swap_order_complex
	mov edx, half_order
	cmp edx, 10
	jg by_blocks
	mov edx, to
	mov ecx, half_length
	mov [esp], edx
	mov edx, [edi + 32]
	mov [esp + 4], ecx
	mov [esp + 8], edx
	mov [esp + 12], esi
	mov dword ptr [esp + 16], 1	; interleaved: the result is in pairs
	call _fft_radix4_inverse
	mov edx, [edi + 12]
	test edx, edx
	je release_work
	mov edx, [edi + 16]
	mov ecx, to
	mov [esp], edx
	mov [esp + 4], ecx
	mov [esp + 8], ebp
	call _scale_floats
	jmp release_work
by_blocks:                            ; The longest transforms split the work into blocks.
	mov [esp], edi
	mov edx, to
	mov ecx, half_order
	mov [esp + 4], edx
	mov [esp + 8], ecx
	mov [esp + 12], esi
	call _fft_inverse_long
release_work:                         ; Free the work buffer only if this call supplied it.
	release_work_and_return
	allocate_work_or_fail
_ippsFFTInv_CCSToR_32f@16	endp
	fill 5

; Tells how many bytes of work space a transform needs, 0 up to n = 8. Returns 0, or -8 for a null pointer and -17 for a wrong description,
; and then writes nothing.
; int __stdcall ippsFFTGetBufSize_R_32f(const spec *spec, int *bytes)
; @asm 0x355cf8 intel
	public _ippsFFTGetBufSize_R_32f@8
_ippsFFTGetBufSize_R_32f@8	proc near
spec	textequ <[ebx + 8]>
bytes	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, spec
	mov ecx, bytes
	test ecx, ecx
	je null_pointer
	test eax, eax
	je null_pointer
	cmp dword ptr [eax], 6
	je good
	mov eax, 0ffffffefh
	mov esp, ebx
	pop ebx
	ret 8
null_pointer:
	mov eax, 0fffffff8h
	mov esp, ebx
	pop ebx
	ret 8
good:
	mov edx, [eax + 24]
	xor eax, eax
	mov [ecx], edx
	mov esp, ebx
	pop ebx
	ret 8
_ippsFFTGetBufSize_R_32f@8	endp
	fill 4

; Releases a description that ippsFFTInitAlloc_R_32f has made, with its tables. Returns 0, or -8 for a null pointer, or -17 if the
; first number of the description is not 6.
; int __stdcall ippsFFTFree_R_32f(spec *spec)
; @asm 0x355d38 intel
	public _ippsFFTFree_R_32f@4
_ippsFFTFree_R_32f@4	proc near
spec	textequ <[ebx + 8]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 16
	mov eax, spec
	test eax, eax
	je null_pointer
	cmp dword ptr [eax], 6
	je good
	mov eax, 0ffffffefh
	mov esp, ebx
	pop ebx
	ret 4
good:
	mov [esp], eax
	call _fft_delete_spec
	xor eax, eax
	mov esp, ebx
	pop ebx
	ret 4
null_pointer:
	mov eax, 0fffffff8h
	mov esp, ebx
	pop ebx
	ret 4
_ippsFFTFree_R_32f@4	endp
	fill 5

; Multiplies one number by the factor: the transform of length 1, for both directions.
; void fft_real_scaled_1(const float *from, float *to, float factor)
; @asm 0x355d78 intel
	public _fft_real_scaled_1
_fft_real_scaled_1	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
factor	textequ <[ebx + 16]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov edx, to
	movss xmm0, [eax]
	mulss xmm0, factor
	movss [edx], xmm0
	mov esp, ebx
	pop ebx
	ret
_fft_real_scaled_1	endp
	fill 3

; Copies one number: the transform of length 1.
; void fft_real_1(const float *from, float *to)
; @asm 0x355d98 intel
	public _fft_real_1
_fft_real_1	proc near
from	textequ <[ebx + 8]>
to	textequ <[ebx + 12]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	mov eax, from
	mov ecx, to
	mov edx, [eax]
	mov [ecx], edx
	mov esp, ebx
	pop ebx
	ret
_fft_real_1	endp

_TEXT	ends
	end
