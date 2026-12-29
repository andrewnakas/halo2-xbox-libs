; Returns the address of the first c in a text, or null if there is none; with 0 for c it finds the end. It looks at single bytes until
; the text is aligned, then at four at a time. One of its exits, found_byte, is in front of the entry. strstr comes in after the
; first two instructions, at _strchr_loaded, with c in eax and with the return address and the text on the stack.
; char *strchr(const char *text, int c)
; @asm 0x3219e0

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_lib.h"
	~

_TEXT	segment para public 'CODE'
	public _strchr, _strchr_loaded

_strchr_and_exit	proc near
found_byte:
	lea eax, [edx - 1]
	pop ebx
	ret
	align 16
_strchr::
	xor eax, eax
	mov al, [esp + 8]   ; c
_strchr_loaded::
	push ebx
	mov ebx, eax
	shl eax, 8
	mov edx, [esp + 8]   ; text
	test edx, 3
	je aligned
next_byte:
	mov cl, [edx]
	add edx, 1
	cmp cl, bl
	je found_byte
	test cl, cl
	je not_found
	test edx, 3
	jne next_byte
aligned:
	or ebx, eax   ; c in two bytes, and soon in all four
	push edi
	mov eax, ebx
	shl ebx, 16
	push esi
	or ebx, eax
; Has the word a byte that is c, or one that is zero? For the first question c is taken off with xor: then such a byte is zero too. A
; zero byte is found by adding 7efefeffh. Then the lowest byte passes a carry on to the next unless it is zero, and so does each byte
; that gets one; in the highest byte the carry goes from its lower seven bits into bit 31. The bits 8, 16, 24 and 31 show the carries:
; where one has come in, the sum differs from the word. The lowest that is missing belongs to a zero byte, or to 80h in the highest byte
next_word:
	mov ecx, [edx]
	mov edi, 7efefeffh
	mov eax, ecx
	mov esi, edi
	xor ecx, ebx   ; a byte equal to c becomes zero
	add esi, eax
	add edi, ecx
	xor ecx, -1
	xor eax, -1
	xor ecx, edi
	xor eax, esi
	add edx, 4
	and ecx, 81010100h
	jne maybe_found
	and eax, 81010100h
	je next_word
	and eax, 1010100h   ; in the lower three bytes it is a zero for sure
	jne not_found_pop
	and esi, 80000000h   ; in the highest it was 80h if this bit is set
	jne next_word
not_found_pop:
	pop esi
	pop edi
not_found:
	pop ebx
	xor eax, eax
	ret
maybe_found:   ; one of the bytes may be c, or the highest one differs from c by 80h; or the text ends here: test each byte
	mov eax, [edx - 4]
	cmp al, bl
	je found_0
	test al, al
	je not_found_pop
	cmp ah, bl
	je found_1
	test ah, ah
	je not_found_pop
	shr eax, 16
	cmp al, bl
	je found_2
	test al, al
	je not_found_pop
	cmp ah, bl
	je found_3
	test ah, ah
	je not_found_pop
	jmp next_word
found_3:
	pop esi
	pop edi
	lea eax, [edx - 1]
	pop ebx
	ret
found_2:
	lea eax, [edx - 2]
	pop esi
	pop edi
	pop ebx
	ret
found_1:
	lea eax, [edx - 3]
	pop esi
	pop edi
	pop ebx
	ret
found_0:
	lea eax, [edx - 4]
	pop esi
	pop edi
	pop ebx
	ret
_strchr_and_exit	endp
_TEXT	ends
	end
