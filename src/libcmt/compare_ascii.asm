; Comparisons of two strings without regard to case, for the letters A..Z only: what _strnicmp and _stricmp (strings.cpp) do in the
; locale "C".

	.686
	.model flat

_TEXT	segment para public 'CODE'

; Compares at most count characters. Returns 0 if they are equal, -1 if a has the smaller character where they first differ, and 1 if b
; has it; capital letters count as small ones.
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
	mov dh, 20h   ; from a capital letter to the small one
	align 4
next:
	mov ah, [esi]   ; ah: from a, al: from b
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

; Makes the letter in al a small one, without a jump. Changes cl.
make_small macro
	sub al, 'A'   ; to lower case without a jump
	cmp al, 'Z' - 'A' + 1
	sbb cl, cl
	and cl, 20h   ; what a capital letter lacks to the small one; 0 for any other character
	add al, cl
	add al, 'A'
	endm

_TEXT2	segment para public 'CODE'   ; at an address of its own, as in the original

; Compares strings ignoring ASCII case. Returns -1 if a sorts first, 1 if b sorts first and 0 for a match.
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
	make_small
	xchg ah, al
	make_small
	cmp al, ah
	je next
	sbb al, al   ; -1 if a is smaller, else 0 ..
	sbb al, -1   ; .. and this makes 1 of the 0
finish:
	movsx eax, al
	pop ebx
	pop esi
	pop edi
	leave
	ret
___ascii_stricmp	endp
_TEXT2	ends
	end
