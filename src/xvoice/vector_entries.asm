; Intel's signal processing library: two entries that work on vectors and check their arguments, both for the chat codec. ippsCopy_16sc
; can copy by pages (copy_bytes_by_page). ippsDotProd_32f calls sum_products_float for the dot product (vector_sum_products.asm).
;
; Output of Intel's C compiler, not of VC and not written by hand: every function begins with `push ebx; mov ebx, esp; and esp, -16` and reads its
; arguments at [ebx + 8] on; arguments of calls are stored to the bottom of the frame, not pushed; x/4096 rounded toward zero is
; `sar 11; shr 20; add; sar 12`. The two entries have separate epilogues for success and errors. So it is here as assembly with the
; compiler's own registers and slots.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _sum_products_float:near
	extern _copy_bytes:near
	extern _prefetch_for_one_use:near
	extern _stream_copy_bytes:near	; int (const byte *source, byte *dest, int bytes), `movntq` stores (vector_fill.asm)
	include ipps_filler.inc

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
loop_align:                           ; Copy single bytes up to an aligned destination or the end of the input.
	mov al, [ebp]
	inc ebp
	mov [esi], al
	inc esi
	dec edi
	je only_head
	test esi, 7
	jne loop_align
aligned:                              ; Short copies can go straight to the streaming routine.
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
	; First the rest of the page of the source. The lowest three bits of its address do not count here: a source in the first 8 bytes of a page
	; counts as its start, and any other goes on up to the same distance from the start of the next page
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
loop_page:                            ; Bring each full page into cache just before copying it.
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
last_part:                            ; The last partial page needs no separate prefetch.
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

; Calculates the sum of the products a[i] * b[i]. Returns 0, or -8 for a null pointer and -6 for a count below 1.
; int __stdcall ippsDotProd_32f(const float *a, const float *b, int count, float *result)
; @asm 0x355db8 intel
	public _ippsDotProd_32f@16
_ippsDotProd_32f@16	proc near
a	textequ <[ebx + 8]>
b	textequ <[ebx + 12]>
count	textequ <[ebx + 16]>
result	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push ebp
	sub esp, 28
	mov eax, a
	mov edx, b
	mov ecx, count
	mov ebp, result
	test eax, eax
	je null_pointer
	test edx, edx
	je null_pointer
	test ebp, ebp
	je null_pointer
	test ecx, ecx
	jle bad_count
	mov [esp], eax
	mov [esp + 4], edx
	mov [esp + 8], ecx
	mov [esp + 12], ebp
	call _sum_products_float
	xor eax, eax
	add esp, 28
	pop ebp
	mov esp, ebx
	pop ebx
	ret 16
null_pointer:
	mov eax, 0fffffff8h
	add esp, 28
	pop ebp
	mov esp, ebx
	pop ebx
	ret 16
bad_count:
	mov eax, 0fffffffah
	add esp, 28
	pop ebp
	mov esp, ebx
	pop ebx
	ret 16
_ippsDotProd_32f@16	endp

_TEXT	ends
	end
