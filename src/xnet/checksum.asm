; Adds up data as 16-bit words: the sum that the protocols of the internet use as a checksum (RFC 1071: carries are added again). The data may
; be at any address. The sum begins with the low half of `start`, so that data in several pieces can be added up: each call gets the result
; of the one before. All pieces but the last must then have an even number of bytes, because each call begins with a new word. The result is
; the bare sum: a packet gets its complement, and the sum over a packet with a good checksum in it is 0ffffh.
; Whole dwords are added in blocks of 16. EDX always holds the next dword: each step adds it with the carry of the step before (adc) and loads
; another one, which leaves the carry flag alone, as do the jump and the counting between two blocks. If the rest after the first dword is no
; multiple of 16, the first block is entered in the middle through a table, with ESI moved back so that the addresses fit. After the last block one
; dword is still in EDX, and its carry has to be added, too (at `carry`).
; unsigned long __stdcall checksum_add(unsigned long start, const void *data, unsigned long size)
; @asm 0x3dfe80
; @asm 0x3dfe90

	.686
	.xmm
	.model flat

; Reads ahead: prefetchnta [esi + distance], always with a displacement byte. The original has one of 0 there, which no assembler writes by itself.
prefetch_near	macro distance
	db 0fh, 18h, 46h, distance
	endm

_TEXT	segment para public 'CODE'
	public _checksum_exits_3dfe80
	public _checksum_add_3dfe90@12

; Routes short checksum branches to the remaining word, final carry or 16-bit sum.
_checksum_exits_3dfe80	proc near
to_rest::
	jmp near ptr rest
to_fold::
	jmp near ptr fold
to_carry::
	jmp near ptr carry
	align 16
_checksum_exits_3dfe80	endp

_checksum_add_3dfe90@12	proc near
	push ebx
	push esi
	mov ecx, [esp + 20]               ; size
	sub eax, eax
	test ecx, ecx
	jz to_fold
	mov esi, [esp + 16]               ; data
	sub edx, edx
	test esi, 1
	jz even_address
	mov ah, [esi]                     ; the first byte alone, as the upper half of a word; at the end the bytes change places
	inc esi
	dec ecx
	jz to_fold
even_address:
	shr ecx, 1
	jnc even_size
	mov al, [esi + ecx*2]             ; the last byte
	jz to_fold
even_size:
	test esi, 2                       ; a word alone, if the rest does not begin at a multiple of 4
	jz aligned
	mov dx, [esi]
	add esi, 2
	add eax, edx
	dec ecx
aligned:
	push ecx                          ; the words that are left; as dwords from here on
	shr ecx, 1
	jz to_rest
	mov edx, [esi]
	add esi, 4
	dec ecx
	jz to_carry
	mov ebx, ecx
	add ecx, 15
	shr ecx, 4
	and ebx, 15
	jz next_block
	lea esi, [esi + ebx*4 - 64]
	jmp dword ptr [ebx*4 + entries]   ; the first block has only ebx dwords
next_block:
	prefetch_near 0
	prefetchnta [esi + 32]
	adc eax, edx
	mov edx, [esi]
add_15:
	adc eax, edx
	mov edx, [esi + 4]
add_14:
	adc eax, edx
	mov edx, [esi + 8]
add_13:
	adc eax, edx
	mov edx, [esi + 12]
add_12:
	adc eax, edx
	mov edx, [esi + 16]
add_11:
	adc eax, edx
	mov edx, [esi + 20]
add_10:
	adc eax, edx
	mov edx, [esi + 24]
add_9:
	adc eax, edx
	mov edx, [esi + 28]
add_8:
	adc eax, edx
	mov edx, [esi + 32]
add_7:
	adc eax, edx
	mov edx, [esi + 36]
add_6:
	adc eax, edx
	mov edx, [esi + 40]
add_5:
	adc eax, edx
	mov edx, [esi + 44]
add_4:
	adc eax, edx
	mov edx, [esi + 48]
add_3:
	adc eax, edx
	mov edx, [esi + 52]
add_2:
	adc eax, edx
	mov edx, [esi + 56]
add_1:
	adc eax, edx
	mov edx, [esi + 60]
	lea esi, [esi + 64]
	dec ecx
	jnz next_block
carry::                                   ; the last dword and the last carry
	adc eax, edx
	mov edx, 0
	adc eax, edx
rest::                                    ; a last word, if their number is odd
	pop ecx
	test ecx, 1
	jz fold
	add ax, [esi]
	adc eax, 0
fold::                                    ; the two halves of the sum are added; the result is in the upper half
	mov ecx, eax
	ror ecx, 16
	add eax, ecx
	mov ebx, [esp + 16]               ; data
	shr eax, 16
	test ebx, 1
	jz add_start
	ror ax, 8                         ; the data began at an odd address
add_start:
	add ax, [esp + 12]                ; start
	pop esi
	adc eax, 0
	pop ebx
	ret 12
	align 4
entries	dd 0
	dd add_1
	dd add_2
	dd add_3
	dd add_4
	dd add_5
	dd add_6
	dd add_7
	dd add_8
	dd add_9
	dd add_10
	dd add_11
	dd add_12
	dd add_13
	dd add_14
	dd add_15
_checksum_add_3dfe90@12	endp
_TEXT	ends
	end
