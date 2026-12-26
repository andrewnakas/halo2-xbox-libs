; C runtime: comparison of two strings without regard to case, for plain ASCII.

	.686
	.model flat

_TEXT	segment para public 'CODE'

; int __ascii_stricmp(const char *a, const char *b)
; @asm 0x323950
	public ___ascii_stricmp
___ascii_stricmp	proc near
	push ebp
	mov ebp, esp
	push edi
	push esi
	push ebx
	mov esi, [ebp + 12]
	mov edi, [ebp + 8]
	mov al, -1
	align 4
next:
	or al, al
	je finish   ; both ended
	mov al, [esi]
	add esi, 1
	mov ah, [edi]
	add edi, 1
	cmp ah, al
	je next
	sub al, 'A'   ; to lower case without a jump
	cmp al, 'Z' - 'A' + 1
	sbb cl, cl
	and cl, 20h
	add al, cl
	add al, 'A'
	xchg ah, al
	sub al, 'A'
	cmp al, 'Z' - 'A' + 1
	sbb cl, cl
	and cl, 20h
	add al, cl
	add al, 'A'
	cmp al, ah
	je next
	sbb al, al   ; -1 or 1
	sbb al, -1
finish:
	movsx eax, al
	pop ebx
	pop esi
	pop edi
	leave
	ret
___ascii_stricmp	endp
_TEXT	ends
	end
