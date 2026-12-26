; C runtime: comparison of the first characters of two strings without regard to case, for plain ASCII.

	.686
	.model flat

_TEXT	segment para public 'CODE'

; int __ascii_strnicmp(const char *a, const char *b, unsigned count)
; @asm 0x3238e0
	public ___ascii_strnicmp
___ascii_strnicmp	proc near
	push ebp
	mov ebp, esp
	push edi
	push esi
	push ebx
	mov ecx, [ebp + 16]
	or ecx, ecx
	je finish
	mov esi, [ebp + 8]
	mov edi, [ebp + 12]
	mov bh, 'A'
	mov bl, 'Z'
	mov dh, 20h
	align 4
next:
	mov ah, [esi]
	or ah, ah
	mov al, [edi]
	je ended
	or al, al
	je ended
	add esi, 1
	add edi, 1
	cmp ah, bh
	jb a_done
	cmp ah, bl
	ja a_done
	add ah, dh
a_done:
	cmp al, bh
	jb b_done
	cmp al, bl
	ja b_done
	add al, dh
b_done:
	cmp ah, al
	jne different
	sub ecx, 1
	jne next
ended:
	xor ecx, ecx
	cmp ah, al
	je finish
different:
	mov ecx, -1
	jb finish
	neg ecx
finish:
	mov eax, ecx
	pop ebx
	pop esi
	pop edi
	leave
	ret
___ascii_strnicmp	endp
_TEXT	ends
	end
