; Intel's signal processing library: copies, clears and fills vectors, and reads them ahead into the cache. Two sets: MMX with plain stores,
; and one for long vectors with `movntq`, which writes around the cache (Katmai instructions; names with `stream_`). Begin with fill_bytes
; and copy_bytes; the macros set_64s, set_64sc and prefetch_vector make the functions for 8 and 16 bytes and for reading ahead.
; Any address will do; a count of 0 writes nothing. The fills return dest, the copies the number of bytes.
; `test ecx, 0ffffffc0h` asks whether at least 64 bytes are left, a round of the main loops.
;
; Hand-written assembly: `nop`s after `align` shift single loops by hand, the tails are ladders of blocks that no compiler lays out like
; this, and MASM's own long filler (`lea esp, [esp + 0]`, `add eax, 0`) is between them. `near ptr`: the original has the long form of a
; jump that would reach short.
;
; The tail of a fill: blocks of 32, 16, 8 and 4 bytes, each at most once, then the rest. ecx is the number of bytes left, less the size just
; tried. If the block fitted and something is left, control goes to did_N, which moves the pointer on and tries the next size; if it did not
; fit, to no_N, which leaves the pointer and adds the difference to the next size (no_32 adds 16).

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

; Fills 64 bytes at a time with mm0 while that many are left; ecx is their number, less 64.
fill_by_64 macro store
	local loop_64
loop_64:
	store [eax], mm0
	store [eax + 8], mm0
	store [eax + 16], mm0
	store [eax + 24], mm0
	store [eax + 32], mm0
	store [eax + 40], mm0
	store [eax + 48], mm0
	store [eax + 56], mm0
	add eax, 64
	sub ecx, 64
	jge loop_64
	endm

; Brings the destination of a copy (edx) to a multiple of 16: copies the first 16 bytes and goes on, source (eax) and count (ecx) too, at the next
; such place. The flags then say whether 64 bytes are left. If it is at one already, control goes to to_aligned.
align_copy_destination macro
	test edx, 0fh
	je to_aligned
	;; the first 16 bytes; then on from the next multiple of 16 of the destination
	movups xmm0, [eax]
	mov ebx, edx
	and ebx, 0fh
	movups [edx], xmm0
	sub ebx, 16
	sub eax, ebx
	sub edx, ebx
	add ecx, ebx
	test ecx, 0ffffffc0h
	endm

; Makes a function that fills with 8-byte values. store: the instruction that writes; fence: `sfence` for `movntq`.
; void *name(__int64 value, __int64 *dest, int count)
set_64s	macro name, store, fence
	public name
name	proc near
value	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 12]>
count	textequ <[esp + depth + 16]>
depth = 0
	movq mm0, value
	mov ecx, count
	mov eax, dest
	shl ecx, 3
	test eax, 7
	jne odd
whole:                                ;; Fill entire blocks of repeated values before handling the short remainder.
	cmp ecx, 64
	jl tail
	sub ecx, 64
	fill_by_64 store
	add ecx, 64
	je done
	jmp tail
	align 16
did_16:
	add eax, 16
	store [eax], mm0
	jmp done
	align 16
no_16:
	add ecx, 8
	jl done
	store [eax], mm0
	jmp done
	align 8
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	store [eax], mm0
	store [eax + 8], mm0
	jne did_16
	jmp done
	align 16
no_32:
	add ecx, 16
	jl no_16
	store [eax], mm0
	store [eax + 8], mm0
	jne did_16
	jmp done
tail:                                 ;; Use the largest remaining store that fits, down to a single value.
	sub ecx, 32
	jl no_32
	store [eax], mm0
	store [eax + 8], mm0
	store [eax + 16], mm0
	store [eax + 24], mm0
	jne did_32
	jmp done
	;; no multiple of 8: the first and the last value are written alone. Between them the pointer goes on to a multiple of 8, and the value is
	;; turned by as many bytes, so that the stores there repeat the bytes that they share with both ends
odd:
	sub ecx, 8
	movq mm1, mm0
	jl done
	movq [eax], mm0
	mov edx, eax
	movq [eax + ecx], mm0
	je done
	and edx, 7
	sub edx, 8
	neg edx
	add eax, edx
	shl edx, 3
	movd mm7, edx
	sub edx, 64
	psrlq mm0, mm7
	neg edx
	movd mm7, edx
	psllq mm1, mm7
	por mm0, mm1
	jmp whole
done:
	fence
	emms
	mov eax, dest
	ret
name	endp
	endm

; Makes the same function for pairs of 8-byte values.
; void *name(__int64 value_re, __int64 value_im, void *dest, int count)
set_64sc	macro name, store, fence
	public name
name	proc near
value_re	textequ <[esp + depth + 4]>
value_im	textequ <[esp + depth + 12]>
dest	textequ <[esp + depth + 20]>
count	textequ <[esp + depth + 24]>
depth = 0
	movq mm0, value_re
	movq mm1, value_im
	mov ecx, count
	mov eax, dest
	shl ecx, 4
	test eax, 7
	jne odd
whole:
	cmp ecx, 64
	jl tail
	sub ecx, 64
loop_64:                              ;; Repeat the real and imaginary parts in alternating stores for each full block.
	store [eax], mm0
	store [eax + 8], mm1
	store [eax + 16], mm0
	store [eax + 24], mm1
	store [eax + 32], mm0
	store [eax + 40], mm1
	store [eax + 48], mm0
	store [eax + 56], mm1
	add eax, 64
	sub ecx, 64
	jge loop_64
	add ecx, 64
	je done
	jmp tail
	align 16
did_32:
	add eax, 32
	sub ecx, 16
	jl near ptr done
	store [eax], mm0
	store [eax + 8], mm1
	jmp done
	align 8
no_32:
	add ecx, 16
	jl done
	store [eax], mm0
	store [eax + 8], mm1
	jmp done
	align 8
tail:                                 ;; Finish with the pairs left over after the larger stores.
	sub ecx, 32
	jl no_32
	store [eax], mm0
	store [eax + 8], mm1
	store [eax + 16], mm0
	store [eax + 24], mm1
	jne did_32
	jmp done
	;; no multiple of 8: the same with the pair, which is turned on the stack: two copies of it are there, and 16 bytes are read from between
	;; them
odd:
	sub ecx, 16
	jl done
	movq [eax], mm0
	movq [eax + 8], mm1
	movq [eax + ecx], mm0
	movq [eax + ecx + 8], mm1
	je done
	sub esp, 32
	mov edx, eax
	movq [esp], mm0
	movq [esp + 8], mm1
	and edx, 0fh
	sub edx, 16
	movq [esp + 16], mm0
	neg edx
	movq [esp + 24], mm1
	movq mm0, [edx + esp]
	movq mm1, [edx + esp + 8]
	add esp, 32
	add eax, edx
	jmp whole
done:
	fence
	emms
	mov eax, dest
	ret
name	endp
	endm

; Makes a function that reads a vector ahead into the cache, 4096 bytes at a time from `address` on. The first and the last byte of each such
; piece are loaded, so that the translation of the pages that it touches is known.
; void name(const byte *address, int bytes)
prefetch_vector	macro name, ahead
	public name
name	proc near
address	textequ <[esp + depth + 4]>
bytes	textequ <[esp + depth + 8]>
depth = 0
	mov eax, address
	mov ecx, bytes
	test ecx, ecx
	je done
loop_page:
	sub ecx, 1000h
	jle last_page
	mov dl, [eax]
	mov dl, [eax + 0fffh]
	mov edx, 80h	; lines of 32 bytes in 4096
loop_line:
	ahead byte ptr [eax]
	add eax, 32
	dec edx
	jne loop_line
	jmp loop_page
last_page:
	add ecx, 1000h
	mov dl, [eax]
	mov dl, [eax + ecx - 1]
loop_last:
	ahead byte ptr [eax]
	add eax, 32
	sub ecx, 32
	jg loop_last
done:
	ret
name	endp
	endm

; Copies the last 0 to 63 bytes, ecx of them, from eax to eax + edx, and goes to `done` as soon as nothing is left. edx comes as the address of
; the destination.
copy_tail macro
	local loop_tail, last_15, last_7, last_3, last_1
	sub edx, eax
	sub ecx, 16
	jl last_15
loop_tail:
	movq mm0, [eax]
	movq [eax + edx], mm0
	movq mm1, [eax + 8]
	movq [eax + edx + 8], mm1
	add eax, 16
	sub ecx, 16
	jge loop_tail
last_15:
	add ecx, 16
	test ecx, ecx
	je done
	test ecx, 8
	je last_7
	movq mm0, [eax]
	sub ecx, 8
	movq [eax + edx], mm0
	add eax, 8
last_7:
	test ecx, 4
	je last_3
	movd mm0, [eax]
	sub ecx, 4
	movd [eax + edx], mm0
	add eax, 4
last_3:
	test ecx, ecx
	je done
	test ecx, 2
	je last_1
	mov bx, [eax]
	sub ecx, 2
	mov [eax + edx], bx
	add eax, 2
last_1:
	test ecx, ecx
	je done
	mov bl, [eax]
	mov [eax + edx], bl
	endm

; Fills ecx bytes at eax with the byte that mm0 holds eight times, and returns `dest`. load_byte: the instruction that puts it in dl for the
; last bytes, which are written one by one.
set_bytes macro load_byte
	cmp ecx, 64
	jl tail
	test eax, 7
	je aligned
	; the first 8 bytes; then on from the next multiple of 8
	movq [eax], mm0
	mov edx, eax
	and edx, 7
	sub edx, 8
	sub eax, edx
	add ecx, edx
	cmp ecx, 64
	jl tail
aligned:
	sub ecx, 64
	fill_by_64 movq
	add ecx, 64
	je done
	jmp tail
	align 16
did_4:
	add eax, 4
	load_byte
loop_did_4:
	dec ecx
	jl done
	mov [eax], dl
	inc eax
	jmp loop_did_4
	align 8
no_4:
	add ecx, 4
	load_byte
loop_no_4:
	dec ecx
	jl done
	mov [eax], dl
	inc eax
	jmp loop_no_4
	align 16
did_8:
	add eax, 8
	sub ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp near ptr done
	align 8
no_8:
	add ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp done
	align 8
did_16:
	add eax, 16
	sub ecx, 8
	jl no_8
	movq [eax], mm0
	jne did_8
	jmp done
	align 8
no_16:
	add ecx, 8
	jl no_8
	movq [eax], mm0
	jne did_8
	jmp done
	align 8
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	movq [eax], mm0
	movq [eax + 8], mm0
	jne did_16
	jmp done
	align 16
no_32:
	add ecx, 16
	jl no_16
	movq [eax], mm0
	movq [eax + 8], mm0
	jne did_16
	jmp done
tail:
	sub ecx, 32
	jl no_32
	movq [eax], mm0
	movq [eax + 8], mm0
	movq [eax + 16], mm0
	movq [eax + 24], mm0
	jne did_32
done:
	emms
	mov eax, dest
	ret
	endm

; Fills with 4-byte values at an address that is no multiple of 4: writes the first and the last value alone, turns the value in mm0 by the
; bytes that the pointer goes on, and goes to `whole` for what is between them, or to `done`.
align_dword_fill macro
	sub ecx, 4
	movq mm1, mm0
	jl done
	movd [eax], mm0
	mov edx, eax
	movd [eax + ecx], mm0
	je done
	and edx, 3
	sub edx, 4
	neg edx
	add eax, edx
	shl edx, 3
	movd mm7, edx
	sub edx, 64
	psrlq mm0, mm7
	neg edx
	movd mm7, edx
	psllq mm1, mm7
	por mm0, mm1
	jmp whole
	endm

_TEXT	segment para public 'CODE'

; Copies bytes; the areas must not overlap. Returns `bytes`, not `dest`. From 64 bytes on the destination is brought to a multiple of 16; the
; loop then depends on how the source lies to it.
; int copy_bytes(const byte *source, byte *dest, int bytes)
; @asm 0x35bb50
	public _copy_bytes
_copy_bytes	proc near
source	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
bytes	textequ <[esp + depth + 12]>
	push ebx
depth = 4
	mov eax, source
	mov ecx, bytes
	mov edx, dest
	test ecx, 0ffffffc0h
	je tail
	align_copy_destination
	je tail
to_aligned:
	test eax, 3
	jne source_odd
	test eax, 4
	jne by_4
	test eax, 8
	jne by_8
	; both at multiples of 16
	sub ecx, 64
	align 16
	nop
	nop
loop_16_16:
	add eax, 64
	add edx, 64
	movaps xmm0, [eax - 64]
	movaps [edx - 64], xmm0
	movaps xmm0, [eax - 48]
	movaps [edx - 48], xmm0
	movaps xmm0, [eax - 32]
	movaps xmm1, [eax - 16]
	movaps [edx - 32], xmm0
	movaps [edx - 16], xmm1
	sub ecx, 64
	jge loop_16_16
	add ecx, 64
	je done
	jmp tail
	align 16
	nop
	nop
	nop
	; the source is at no multiple of 4: 8 bytes, then on from its next multiple of 8
source_odd:
	movq mm0, [eax]
	mov ebx, eax
	and ebx, 7
	movq [edx], mm0
	sub ebx, 8
	sub eax, ebx
	sub edx, ebx
	add ecx, ebx
	test ecx, 0ffffffc0h
	je tail
	; the source at a multiple of 8; the destination at one of 16, or anywhere after source_odd
by_8:
	sub ecx, 64
loop_source_at_8:
	movq mm0, [eax]
	movq [edx], mm0
	add eax, 64
	add edx, 64
	movq mm0, [eax - 56]
	movq [edx - 56], mm0
	movq mm0, [eax - 48]
	movq [edx - 48], mm0
	movq mm0, [eax - 40]
	movq [edx - 40], mm0
	movq mm0, [eax - 32]
	movq [edx - 32], mm0
	movq mm0, [eax - 24]
	movq [edx - 24], mm0
	movq mm0, [eax - 16]
	movq [edx - 16], mm0
	movq mm0, [eax - 8]
	movq [edx - 8], mm0
	sub ecx, 64
	jge loop_source_at_8
	add ecx, 64
	je done
	jmp near ptr tail
	align 16
	nop
	nop
	; the source at 4 or 12 mod 16: 4, 8 and 4 bytes, so that no 8-byte load crosses a cache line
by_4:
	sub ecx, 64
loop_4_8:
	mov ebx, [eax]
	mov [edx], ebx
	movq mm0, [eax + 4]
	movq [edx + 4], mm0
	mov ebx, [eax + 12]
	mov [edx + 12], ebx
	mov ebx, [eax + 16]
	mov [edx + 16], ebx
	movq mm0, [eax + 20]
	movq [edx + 20], mm0
	mov ebx, [eax + 28]
	mov [edx + 28], ebx
	mov ebx, [eax + 32]
	mov [edx + 32], ebx
	movq mm0, [eax + 36]
	movq [edx + 36], mm0
	mov ebx, [eax + 44]
	mov [edx + 44], ebx
	mov ebx, [eax + 48]
	mov [edx + 48], ebx
	movq mm0, [eax + 52]
	movq [edx + 52], mm0
	mov ebx, [eax + 60]
	mov [edx + 60], ebx
	add eax, 64
	add edx, 64
	sub ecx, 64
	jge loop_4_8
	add ecx, 64
	je near ptr done
	align 16
	nop
	nop
	nop
	; edx: the destination, from which copy_tail makes the distance
tail:
	copy_tail
done:
	emms
	pop ebx
depth = 0
	mov eax, bytes
	ret
_copy_bytes	endp
	align 16
	nop
	nop

; Clears bytes and returns `dest`.
; void *clear_bytes(byte *dest, int bytes)
; @asm 0x35bd62
	public _clear_bytes
_clear_bytes	proc near
dest	textequ <[esp + depth + 4]>
bytes	textequ <[esp + depth + 8]>
depth = 0
	mov eax, dest
	mov ecx, bytes
	pxor mm0, mm0
	set_bytes <xor edx, edx>
_clear_bytes	endp
	align 16
	nop
	nop
	nop
	nop
	nop

; Fills bytes with a value and returns `dest`.
; void *fill_bytes(byte value, byte *dest, int count)
; @asm 0x35be95
	public _fill_bytes
_fill_bytes	proc near
value	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
count	textequ <[esp + depth + 12]>
depth = 0
	movzx edx, byte ptr value
	mov ecx, count
	mov eax, dest
	; the value eight times
	movd mm0, edx
	punpcklbw mm0, mm0
	punpcklwd mm0, mm0
	punpckldq mm0, mm0
	set_bytes <movd edx, mm0>
_fill_bytes	endp
	align 16
	nop
	nop
	nop

; Fills `count` elements of 2 bytes with a value and returns `dest`.
; void *fill_words(word value, word *dest, int count)
; @asm 0x35bfd3
	public _fill_words
_fill_words	proc near
value	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
count	textequ <[esp + depth + 12]>
depth = 0
	movzx edx, word ptr value
	mov ecx, count
	mov eax, dest
	movd mm0, edx
	; the value four times
	punpcklwd mm0, mm0
	punpckldq mm0, mm0
	shl ecx, 1
	test eax, 1
	jne odd
even_address:
	cmp ecx, 64
	jl tail
	test eax, 6
	je aligned
	; the first 8 bytes; then on from the next multiple of 8
	movq [eax], mm0
	mov edx, eax
	and edx, 6
	sub edx, 8
	sub eax, edx
	add ecx, edx
	cmp ecx, 64
	jl tail
aligned:                              ; Fill complete blocks first, then use the remaining byte count to choose the smaller stores.
	sub ecx, 64
	fill_by_64 movq
	add ecx, 64
	je done
	jmp tail
	align 8
did_4:
	add eax, 4
	movd edx, mm0
	sub ecx, 2
	jl done
	mov [eax], dx
	jmp done
	align 16
no_4:
	add ecx, 4
	movd edx, mm0
	sub ecx, 2
	jl done
	mov [eax], dx
	jmp done
	align 8
did_8:
	add eax, 8
	sub ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp done
	align 16
no_8:
	add ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp done
	align 16
did_16:
	add eax, 16
	sub ecx, 8
	jl no_8
	movq [eax], mm0
	jne did_8
	jmp near ptr done
	align 8
no_16:
	add ecx, 8
	jl no_8
	movq [eax], mm0
	jne did_8
	jmp done
	align 8
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	movq [eax], mm0
	movq [eax + 8], mm0
	jne did_16
	jmp done
	align 16
no_32:
	add ecx, 16
	jl no_16
	movq [eax], mm0
	movq [eax + 8], mm0
	jne did_16
	jmp done
tail:                                 ; Try 32 bytes first. Each smaller step takes half as many.
	sub ecx, 32
	jl no_32
	movq [eax], mm0
	movq [eax + 8], mm0
	movq [eax + 16], mm0
	movq [eax + 24], mm0
	jne did_32
	jmp done
	; an odd address: the first and the last byte alone, between them the value with its bytes swapped
odd:
	inc eax
	sub ecx, 2
	jl done
	mov [eax - 1], dl
	movq mm1, mm0
	psllw mm0, 8
	mov [eax + ecx], dh
	psrlw mm1, 8
	je done
	por mm0, mm1
	jmp even_address
done:
	emms
	mov eax, dest
	ret
_fill_words	endp

; Fills `count` elements of 4 bytes with a value and returns `dest`.
; void *fill_dwords(long value, long *dest, int count)
; @asm 0x35c140
	public _fill_dwords
_fill_dwords	proc near
value	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
count	textequ <[esp + depth + 12]>
depth = 0
	movd mm0, value
	mov ecx, count
	mov eax, dest
	punpckldq mm0, mm0
	shl ecx, 2
	test eax, 3
	jne odd
whole:                                ; For a long fill, one leading word can bring the destination to an eight-byte boundary.
	cmp ecx, 64
	jl tail
	test eax, 4
	je aligned
	movd [eax], mm0
	add eax, 4
	sub ecx, 4
	cmp ecx, 64
	jl tail
aligned:                              ; Repeat the pattern in complete blocks of 64 bytes.
	sub ecx, 64
	fill_by_64 movq
	add ecx, 64
	je done
	jmp near ptr tail
did_8:
	add eax, 8
	movd [eax], mm0
	jmp done
	align 8
no_8:
	add ecx, 4
	jl done
	movd [eax], mm0
	jmp done
	align 16
did_16:
	add eax, 16
	sub ecx, 8
	jl no_8
	movq [eax], mm0
	jne did_8
	jmp done
	align 8
no_16:
	add ecx, 8
	jl no_8
	movq [eax], mm0
	jne did_8
	jmp near ptr done
	align 8
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	movq [eax], mm0
	movq [eax + 8], mm0
	jne did_16
	jmp done
	align 16
no_32:
	add ecx, 16
	jl no_16
	movq [eax], mm0
	movq [eax + 8], mm0
	jne did_16
	jmp done
tail:                                 ; Write the largest pieces of the remainder first.
	sub ecx, 32
	jl no_32
	movq [eax], mm0
	movq [eax + 8], mm0
	movq [eax + 16], mm0
	movq [eax + 24], mm0
	jne did_32
	jmp done
odd:                                  ; At an uneven byte offset, rotate the pattern to match the aligned stores.
	align_dword_fill
done:
	emms
	mov eax, dest
	ret
_fill_dwords	endp
	align 16

; Fills `count` elements of 8 bytes with a value and returns `dest`.
; void *fill_qwords(__int64 value, __int64 *dest, int count)
; @asm 0x35c290
	set_64s _fill_qwords, movq, <>
	align 16

; Fills `count` pairs of 8-byte values, value_re first, and returns `dest`.
; void *fill_qword_pairs(__int64 value_re, __int64 value_im, void *dest, int count)
; @asm 0x35c3a0
	set_64sc _fill_qword_pairs, movq, <>
	align 16

; Reads ahead what is needed only once (prefetchnta).
; @asm 0x35c4a0
	prefetch_vector _prefetch_for_one_use, prefetchnta
	align 16

; Reads ahead what is needed again, into all caches (prefetcht0).
; @asm 0x35c4f0
	prefetch_vector _prefetch_to_all_caches, prefetcht0
	align 16

; Copies bytes like copy_bytes, but for long vectors: whole blocks of 64 bytes go around the cache by `movntq`. The areas must not overlap.
; Returns `bytes`.
; int stream_copy_bytes(const byte *source, byte *dest, int bytes)
; @asm 0x35c540
	public _stream_copy_bytes
_stream_copy_bytes	proc near
source	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
bytes	textequ <[esp + depth + 12]>
	push ebx
depth = 4
	mov eax, source
	mov ecx, bytes
	mov edx, dest
	test ecx, 0ffffffc0h
	je tail
	align_copy_destination
	je near ptr tail
to_aligned:
	test eax, 7
	je by_8
	align 16
	nop
	nop
	nop
	; the same for the source
	movups xmm0, [eax]
	mov ebx, eax
	and ebx, 0fh
	movups [edx], xmm0
	sub ebx, 16
	sub eax, ebx
	sub edx, ebx
	add ecx, ebx
	test ecx, 0ffffffc0h
	je tail
by_8:
	sub ecx, 64
loop_64:
	movq mm0, [eax]
	movntq [edx], mm0
	add eax, 64
	add edx, 64
	movq mm0, [eax - 56]
	movntq [edx - 56], mm0
	movq mm0, [eax - 48]
	movntq [edx - 48], mm0
	movq mm0, [eax - 40]
	movntq [edx - 40], mm0
	movq mm0, [eax - 32]
	movntq [edx - 32], mm0
	movq mm0, [eax - 24]
	movntq [edx - 24], mm0
	movq mm0, [eax - 16]
	movntq [edx - 16], mm0
	movq mm0, [eax - 8]
	movntq [edx - 8], mm0
	sub ecx, 64
	jge loop_64
	add ecx, 64
	je done
	; edx: the destination, from which copy_tail makes the distance
tail:
	copy_tail
done:
	sfence
	emms
	pop ebx
depth = 0
	mov eax, bytes
	ret
_stream_copy_bytes	endp
	align 16
	nop
	nop

; Clears bytes and returns `dest`, like clear_bytes, but what is written in blocks of 8 bytes and more at a multiple of 8 goes around the cache
; by `movntq`. Smaller writes use ordinary stores.
; void *stream_clear_bytes(byte *dest, int bytes)
; @asm 0x35c682
	public _stream_clear_bytes
_stream_clear_bytes	proc near
dest	textequ <[esp + depth + 4]>
bytes	textequ <[esp + depth + 8]>
depth = 0
	mov eax, dest
	mov ecx, bytes
	pxor mm0, mm0
	cmp ecx, 8
	jl clear_remaining_bytes
	test eax, 7
	je aligned
	; the first 8 bytes; then on from the next multiple of 8
	movq [eax], mm0
	mov edx, eax
	and edx, 7
	sub edx, 8
	sub eax, edx
	add ecx, edx
aligned:                              ; Clear complete blocks of 64 bytes with streaming stores.
	cmp ecx, 64
	jl tail
	sub ecx, 64
	fill_by_64 movntq
	add ecx, 64
	je done
	jmp tail
	align 16
did_4:
	add eax, 4
clear_remaining_bytes:                ; A short range can finish one byte at a time.
	xor edx, edx
	dec ecx
	jl done
	mov [eax], dl
	inc eax
	jmp clear_remaining_bytes
	align 8
no_4:
	add ecx, 4
	xor edx, edx
loop_no_4:
	dec ecx
	jl done
	mov [eax], dl
	inc eax
	jmp loop_no_4
	align 16
did_8:
	add eax, 8
	sub ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp near ptr done
	align 8
no_8:
	add ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp done
	align 8
did_16:
	add eax, 16
	sub ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp done
	align 8
no_16:
	add ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp done
	align 8
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
	align 16
no_32:
	add ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
tail:                                 ; Try the largest remaining piece first, then halve the store size.
	sub ecx, 32
	jl no_32
	movntq [eax], mm0
	movntq [eax + 8], mm0
	movntq [eax + 16], mm0
	movntq [eax + 24], mm0
	jne did_32
done:
	sfence
	emms
	mov eax, dest
	ret
_stream_clear_bytes	endp
	nop
	nop
	nop

; Fills bytes with a value and returns `dest`.
; void *stream_fill_bytes(byte value, byte *dest, int count)
; @asm 0x35c7b3
	public _stream_fill_bytes
_stream_fill_bytes	proc near
value	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
count	textequ <[esp + depth + 12]>
depth = 0
	movzx edx, byte ptr value
	mov ecx, count
	mov eax, dest
	movd mm0, edx
	punpcklbw mm0, mm0
	pshufw mm0, mm0, 0
	cmp ecx, 8
	jl fill_remaining_bytes
	test eax, 7
	je aligned
	; the first 8 bytes; then on from the next multiple of 8
	movq [eax], mm0
	mov edx, eax
	and edx, 7
	sub edx, 8
	sub eax, edx
	add ecx, edx
aligned:                              ; Use streaming stores for complete blocks of 64 bytes.
	cmp ecx, 64
	jl tail
	sub ecx, 64
	fill_by_64 movntq
	add ecx, 64
	je done
	jmp tail
	align 8
did_4:
	add eax, 4
	movd edx, mm0
fill_remaining_bytes:                 ; A short fill can finish one byte at a time.
	dec ecx
	jl done
	mov [eax], dl
	inc eax
	jmp fill_remaining_bytes
	align 16
no_4:
	add ecx, 4
	movd edx, mm0
loop_no_4:
	dec ecx
	jl done
	mov [eax], dl
	inc eax
	jmp loop_no_4
	align 8
did_8:
	add eax, 8
	sub ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp near ptr done
	align 16
no_8:
	add ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp short done
	align 16
did_16:
	add eax, 16
	sub ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp done
	align 16
no_16:
	add ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp done
	align 16
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
	align 8
no_32:
	add ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
tail:                                 ; Work down from 32 bytes, skipping each size that no longer fits.
	sub ecx, 32
	jl no_32
	movntq [eax], mm0
	movntq [eax + 8], mm0
	movntq [eax + 16], mm0
	movntq [eax + 24], mm0
	jne did_32
done:
	sfence
	emms
	mov eax, dest
	ret
_stream_fill_bytes	endp
	align 16
	nop

; Fills `count` elements of 2 bytes with a value and returns `dest`.
; void *stream_fill_words(word value, word *dest, int count)
; @asm 0x35c8f1
	public _stream_fill_words
_stream_fill_words	proc near
value	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
count	textequ <[esp + depth + 12]>
depth = 0
	movzx edx, word ptr value
	mov ecx, count
	mov eax, dest
	movd mm0, edx
	pshufw mm0, mm0, 0
	shl ecx, 1
	test eax, 1
	jne odd
even_address:
	cmp ecx, 8
	jl fill_remaining_words
	test eax, 7
	je aligned
	; the first 8 bytes; then on from the next multiple of 8
	movq [eax], mm0
	mov edx, eax
	and edx, 7
	sub edx, 8
	sub eax, edx
	add ecx, edx
aligned:                              ; Write whole blocks of repeated words until fewer than 64 bytes remain.
	cmp ecx, 64
	jl tail
	sub ecx, 64
	fill_by_64 movntq
	add ecx, 64
	je done
	jmp tail
	align 16
did_4:
	add eax, 4
	movd edx, mm0
fill_remaining_words:                 ; Finish the short remainder in individual words.
	sub ecx, 2
	jl done
	mov [eax], dx
	add eax, 2
	jmp fill_remaining_words
	align 8
no_4:
	add ecx, 4
	movd edx, mm0
	sub ecx, 2
	jl done
	mov [eax], dx
	jmp done
	align 16
did_8:
	add eax, 8
	sub ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp done
	align 8
no_8:
	add ecx, 4
	jl no_4
	movd [eax], mm0
	jne did_4
	jmp done
	align 8
did_16:
	add eax, 16
	sub ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp near ptr done
	align 16
no_16:
	add ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp done
	align 16
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
	align 8
no_32:
	add ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
tail:                                 ; Take the largest pieces that fit, from 32 bytes down.
	sub ecx, 32
	jl no_32
	movntq [eax], mm0
	movntq [eax + 8], mm0
	movntq [eax + 16], mm0
	movntq [eax + 24], mm0
	jne did_32
	jmp done
	; an odd address: the first and the last byte alone, between them the value with its bytes swapped
odd:
	inc eax
	sub ecx, 2
	jl done
	mov [eax - 1], dl
	movq mm1, mm0
	psllw mm0, 8
	mov [eax + ecx], dh
	psrlw mm1, 8
	je done
	por mm0, mm1
	movd edx, mm0
	jmp even_address
done:
	sfence
	emms
	mov eax, dest
	ret
_stream_fill_words	endp
	align 16

; Fills `count` elements of 4 bytes with a value and returns `dest`.
; void *stream_fill_dwords(long value, long *dest, int count)
; @asm 0x35ca60
	public _stream_fill_dwords
_stream_fill_dwords	proc near
value	textequ <[esp + depth + 4]>
dest	textequ <[esp + depth + 8]>
count	textequ <[esp + depth + 12]>
depth = 0
	movd mm0, value
	mov ecx, count
	mov eax, dest
	punpckldq mm0, mm0
	shl ecx, 2
	test eax, 3
	jne odd
whole:                                ; Align the repeated pattern before the first streaming store.
	cmp ecx, 8
	jl try_8
	test eax, 7
	je aligned
	movq [eax], mm0
	mov edx, eax
	and edx, 7
	sub edx, 8
	sub eax, edx
	add ecx, edx
aligned:                              ; Stream whole blocks while at least 64 bytes remain.
	cmp ecx, 64
	jl tail
	sub ecx, 64
	fill_by_64 movntq
	add ecx, 64
	je done
	jmp near ptr tail
	align 16
did_8:
	add eax, 8
	movd [eax], mm0
	jmp done
	align 16
no_8:
	add ecx, 4
	jl done
	movd [eax], mm0
	jmp done
	align 8
did_16:
	add eax, 16
try_8:
	sub ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp done
	align 16
no_16:
	add ecx, 8
	jl no_8
	movntq [eax], mm0
	jne did_8
	jmp near ptr done
	align 16
did_32:
	add eax, 32
	sub ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
	align 8
no_32:
	add ecx, 16
	jl no_16
	movntq [eax], mm0
	movntq [eax + 8], mm0
	jne did_16
	jmp done
tail:                                 ; Fill the remainder from the largest piece down to a single four-byte value.
	sub ecx, 32
	jl no_32
	movntq [eax], mm0
	movntq [eax + 8], mm0
	movntq [eax + 16], mm0
	movntq [eax + 24], mm0
	jne did_32
	jmp done
odd:                                  ; A misaligned destination needs both ends written before rotating the pattern.
	align_dword_fill
done:
	sfence
	emms
	mov eax, dest
	ret
_stream_fill_dwords	endp
	align 16

; Fills `count` elements of 8 bytes with a value and returns `dest`, like fill_qwords, but writes around the cache. Only the first and the last
; element of a vector that is not at a multiple of 8 go through it.
; void *stream_fill_qwords(__int64 value, __int64 *dest, int count)
; @asm 0x35cbc0
	set_64s _stream_fill_qwords, movntq, sfence
	align 16

; Fills `count` pairs of 8-byte values, value_re first, and returns `dest`, like fill_qword_pairs, but writes around the cache. Only the first
; and the last pair of a vector that is not at a multiple of 8 go through it.
; void *stream_fill_qword_pairs(__int64 value_re, __int64 value_im, void *dest, int count)
; @asm 0x35ccd0
	set_64sc _stream_fill_qword_pairs, movntq, sfence

_TEXT	ends
	end
