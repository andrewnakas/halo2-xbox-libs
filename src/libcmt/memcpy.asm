; Copies count bytes and returns to. The ranges may overlap, so this is memmove too, under both names. If to starts after the
; first byte of the source but still inside it, the copy goes downwards, from the last byte to the first, else upwards.
;
; Both ways have three parts. The heads copy one to three bytes, until the destination is aligned. Then come words of four bytes, with rep
; movsd, or by a jump table if they are fewer than 8. The tails copy the last bytes, up to three. The jump tables are between the code.
; void *memcpy(void *to, const void *from, unsigned count)
; @asm 0x320890

	.686
	.model flat

to	equ [ebp + 8]
from	equ [ebp + 12]
count	equ [ebp + 16]

return_destination macro
	mov eax, to
	pop esi
	pop edi
	leave
	ret
	endm

_TEXT	segment para public 'CODE'
	public _memcpy, _memmove

_memcpy	proc near
_memmove::
	push ebp
	mov ebp, esp
	push edi
	push esi
	mov esi, from
	mov ecx, count
	mov edi, to
	mov eax, ecx
	mov edx, ecx
	add eax, esi
	cmp edi, esi
	jbe upwards
	cmp edi, eax
	jb downwards                      ; the destination starts inside the source

upwards:                              ; Copy from the start when each store leaves the source ahead intact.
	test edi, 3
	jne up_align
	shr ecx, 2
	and edx, 3
	cmp ecx, 8
	jb up_few_words
	rep movsd
	jmp dword ptr [edx*4 + up_tails]
	align 4

up_align:                             ; to the head for the bytes that are missing, or to a tail if there are less than 4
	mov eax, edi
	mov edx, 3
	sub ecx, 4
	jb up_only_tail
	and eax, 3
	add ecx, eax
	jmp dword ptr [eax*4 + up_heads - 4]
	align 4
up_only_tail:                         ; ecx is count - 4
	jmp dword ptr [ecx*4 + up_tails + 16]
	align 4
up_few_words:                         ; The word count selects where to enter the run of copies below.
	jmp dword ptr [ecx*4 + up_words]
	align 4

up_heads	dd up_head_3, up_head_2, up_head_1

up_head_3:                            ; Each head reaches a word boundary before copying whole words.
	and edx, ecx
	mov al, [esi]
	mov [edi], al
	mov al, [esi + 1]
	mov [edi + 1], al
	mov al, [esi + 2]
	shr ecx, 2
	mov [edi + 2], al
	add esi, 3
	add edi, 3
	cmp ecx, 8
	jb up_few_words
	rep movsd
	jmp dword ptr [edx*4 + up_tails]
	align 4
up_head_2:
	and edx, ecx
	mov al, [esi]
	mov [edi], al
	mov al, [esi + 1]
	shr ecx, 2
	mov [edi + 1], al
	add esi, 2
	add edi, 2
	cmp ecx, 8
	jb up_few_words
	rep movsd
	jmp dword ptr [edx*4 + up_tails]
	align 4
up_head_1:
	and edx, ecx
	mov al, [esi]
	mov [edi], al
	add esi, 1
	shr ecx, 2
	add edi, 1
	cmp ecx, 8
	jb up_few_words
	rep movsd
	jmp dword ptr [edx*4 + up_tails]
	align 4

up_words	dd up_word_0, up_word_1, up_word_2, up_word_3, up_word_4, up_word_5, up_word_6, up_word_7

up_word_7:
	mov eax, [esi + ecx*4 - 28]
	mov [edi + ecx*4 - 28], eax
up_word_6:
	mov eax, [esi + ecx*4 - 24]
	mov [edi + ecx*4 - 24], eax
up_word_5:
	mov eax, [esi + ecx*4 - 20]
	mov [edi + ecx*4 - 20], eax
up_word_4:
	mov eax, [esi + ecx*4 - 16]
	mov [edi + ecx*4 - 16], eax
up_word_3:
	mov eax, [esi + ecx*4 - 12]
	mov [edi + ecx*4 - 12], eax
up_word_2:
	mov eax, [esi + ecx*4 - 8]
	mov [edi + ecx*4 - 8], eax
up_word_1:
	mov eax, [esi + ecx*4 - 4]
	mov [edi + ecx*4 - 4], eax
	lea eax, [ecx*4]
	add esi, eax
	add edi, eax
up_word_0:                            ; All short word runs finish with the byte count left in edx.
	jmp dword ptr [edx*4 + up_tails]
	align 4

up_tails	dd up_tail_0, up_tail_1, up_tail_2, up_tail_3

up_tail_0:
	return_destination
	align 4
up_tail_1:
	mov al, [esi]
	mov [edi], al
	return_destination
	align 4
up_tail_2:
	mov al, [esi]
	mov [edi], al
	mov al, [esi + 1]
	mov [edi + 1], al
	return_destination
	align 4
up_tail_3:
	mov al, [esi]
	mov [edi], al
	mov al, [esi + 1]
	mov [edi + 1], al
	mov al, [esi + 2]
	mov [edi + 2], al
	return_destination
	align 4

downwards:                            ; esi and edi point to the last word
	lea esi, [esi + ecx - 4]
	lea edi, [edi + ecx - 4]
	test edi, 3
	jne down_align
	shr ecx, 2
	and edx, 3
	cmp ecx, 8
	jb down_few_words
	std
	rep movsd
	cld
	jmp dword ptr [edx*4 + down_tails]
	align 4
down_few_words:                       ; The entries run in reverse order, so count back from the end of the table.
	neg ecx
	jmp dword ptr [ecx*4 + down_words + 28]
	align 4

down_align:                           ; Peel bytes off the high end until the last whole word is aligned.
	mov eax, edi
	mov edx, 3
	cmp ecx, 4
	jb down_only_tail
	and eax, 3
	sub ecx, eax
	jmp dword ptr [eax*4 + down_heads - 4]
	align 4
down_only_tail:
	jmp dword ptr [ecx*4 + down_tails]
	align 4

down_heads	dd down_head_1, down_head_2, down_head_3

down_head_1:
	mov al, [esi + 3]
	and edx, ecx
	mov [edi + 3], al
	sub esi, 1
	shr ecx, 2
	sub edi, 1
	cmp ecx, 8
	jb down_few_words
	std
	rep movsd
	cld
	jmp dword ptr [edx*4 + down_tails]
	align 4
down_head_2:
	mov al, [esi + 3]
	and edx, ecx
	mov [edi + 3], al
	mov al, [esi + 2]
	shr ecx, 2
	mov [edi + 2], al
	sub esi, 2
	sub edi, 2
	cmp ecx, 8
	jb down_few_words
	std
	rep movsd
	cld
	jmp dword ptr [edx*4 + down_tails]
	align 4
down_head_3:
	mov al, [esi + 3]
	and edx, ecx
	mov [edi + 3], al
	mov al, [esi + 2]
	mov [edi + 2], al
	mov al, [esi + 1]
	shr ecx, 2
	mov [edi + 1], al
	sub esi, 3
	sub edi, 3
	cmp ecx, 8
	jb down_few_words
	std
	rep movsd
	cld
	jmp dword ptr [edx*4 + down_tails]
	align 4

down_words	dd down_word_7, down_word_6, down_word_5, down_word_4, down_word_3, down_word_2, down_word_1, down_word_0

down_word_7:
	mov eax, [esi + ecx*4 + 28]
	mov [edi + ecx*4 + 28], eax
down_word_6:
	mov eax, [esi + ecx*4 + 24]
	mov [edi + ecx*4 + 24], eax
down_word_5:
	mov eax, [esi + ecx*4 + 20]
	mov [edi + ecx*4 + 20], eax
down_word_4:
	mov eax, [esi + ecx*4 + 16]
	mov [edi + ecx*4 + 16], eax
down_word_3:
	mov eax, [esi + ecx*4 + 12]
	mov [edi + ecx*4 + 12], eax
down_word_2:
	mov eax, [esi + ecx*4 + 8]
	mov [edi + ecx*4 + 8], eax
down_word_1:
	mov eax, [esi + ecx*4 + 4]
	mov [edi + ecx*4 + 4], eax
	lea eax, [ecx*4]
	add esi, eax
	add edi, eax
down_word_0:                          ; The tail of a backward copy is at the start of the destination.
	jmp dword ptr [edx*4 + down_tails]
	align 4

down_tails	dd down_tail_0, down_tail_1, down_tail_2, down_tail_3

down_tail_0:
	return_destination
	align 4
down_tail_1:
	mov al, [esi + 3]
	mov [edi + 3], al
	return_destination
	align 4
down_tail_2:
	mov al, [esi + 3]
	mov [edi + 3], al
	mov al, [esi + 2]
	mov [edi + 2], al
	return_destination
	align 4
down_tail_3:
	mov al, [esi + 3]
	mov [edi + 3], al
	mov al, [esi + 2]
	mov [edi + 2], al
	mov al, [esi + 1]
	mov [edi + 1], al
	return_destination
_memcpy	endp
_TEXT	ends
	end
