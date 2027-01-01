; strstr: looks for a string in a text. It searches the first two characters of the string, and compares the rest where it finds them. A
; string of one character is left to strchr.

	.686
	.model flat

	comment ~ for the checker: this file has the addresses of the functions
#include "crt_lib.h"
	~

_TEXT	segment para public 'CODE'
	extern _strchr_loaded:near      ; strchr after its first two instructions

; Returns the address of the first place where part is in text, or null if there is none. An empty part is found at the start.
; char *strstr(const char *text, const char *part)
; @asm 0x3217c0
	public _strstr
_strstr	proc near
	mov ecx, [esp + 8]   ; part
	push edi
	push ebx
	push esi
	mov dl, [ecx]   ; dl, dh: its first two characters
	mov edi, [esp + 16]   ; text
	test dl, dl
	je part_empty
	mov dh, [ecx + 1]
	test dh, dh
	je part_is_byte
next_start:                           ; A mismatch after the first two characters restarts one byte past the candidate.
	mov esi, edi
	mov ecx, [esp + 20]
	mov al, [edi]
	add esi, 1
	cmp al, dl
	je first_equal
	test al, al
	je not_found
find_first:                           ; Seek the first character of the pattern or the end of the string.
	mov al, [esi]
	add esi, 1
compare_first:
	cmp al, dl
	je first_equal
	test al, al
	jne find_first
not_found:
	pop esi
	pop ebx
	pop edi
	xor eax, eax
	ret
first_equal:                          ; A failed second character can itself start the next match.
	mov al, [esi]
	add esi, 1
	cmp al, dh
	jne compare_first
	lea edi, [esi - 1]
compare_pair:   ; two characters a round
	mov ah, [ecx + 2]
	test ah, ah
	je found
	mov al, [esi]
	add esi, 2
	cmp al, ah
	jne next_start
	mov al, [ecx + 3]
	test al, al
	je found
	mov ah, [esi - 1]
	add ecx, 2
	cmp al, ah
	je compare_pair
	jmp next_start
part_is_byte:
	xor eax, eax
	pop esi
	pop ebx
	pop edi
	mov al, dl
	jmp _strchr_loaded
found:
	lea eax, [edi - 1]
	pop esi
	pop ebx
	pop edi
	ret
part_empty:
	mov eax, edi
	pop esi
	pop ebx
	pop edi
	ret
_strstr	endp
_TEXT	ends
	end
