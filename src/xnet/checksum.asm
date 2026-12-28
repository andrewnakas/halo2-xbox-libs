; The sum of 16-bit words that the protocols of the internet use as a checksum (RFC 1071: carries are added again), for data at any address.
; It begins with the low half of `start`, so that data in several pieces can be added up: each call gets the result of the one before. All
; pieces but the last must then have an even number of bytes, because each call begins with a new word. The result is the bare sum: a packet
; gets its complement, and the sum over a packet with a good checksum in it is 0ffffh.
; Whole dwords are added in blocks of 16, entered in the middle through a table; carries stay in the flag between them.
; unsigned long __stdcall checksum_add(unsigned long start, const void *data, unsigned long size)
; @asm 0x3dfe80
; @asm 0x3dfe90

	.686
	.xmm
	.model flat

; prefetchnta [esi + distance], always with a displacement byte. Retail has one of 0 there, which no assembler writes by itself.
prefetch_near	macro distance
	db 0fh, 18h, 46h, distance
	endm

_TEXT	segment para public 'CODE'
	public checksum_exits_3dfe80
	public checksum_add_3dfe90

; exits that a short conditional jump of the function below cannot reach
checksum_exits_3dfe80	proc near
to_rest::
	jmp near ptr rest
to_fold::
	jmp near ptr fold
to_carry::
	jmp near ptr carry
	align 16
checksum_exits_3dfe80	endp

checksum_add_3dfe90	proc near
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
	mov ah, [esi]
	inc esi
	dec ecx
	jz to_fold
even_address:
	shr ecx, 1
	jnc even_size
	mov al, [esi + ecx*2]             ; the last byte
	jz to_fold
even_size:
	test esi, 2
	jz aligned
	mov dx, [esi]
	add esi, 2
	add eax, edx
	dec ecx
aligned:
	push ecx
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
	jmp dword ptr [ebx*4 + entries]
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
carry::
	adc eax, edx
	mov edx, 0
	adc eax, edx
rest::
	pop ecx
	test ecx, 1
	jz fold
	add ax, [esi]
	adc eax, 0
fold::
	mov ecx, eax
	ror ecx, 16
	add eax, ecx
	mov ebx, [esp + 16]
	shr eax, 16
	test ebx, 1
	jz add_start
	ror ax, 8                         ; the data began at an odd address
add_start:
	add ax, [esp + 12]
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
checksum_add_3dfe90	endp
_TEXT	ends
	end
