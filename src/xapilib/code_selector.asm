; Replaces the descriptor of the kernel's code segment and returns the old one in edx:eax. A descriptor is the 8-byte record that tells the
; processor where a segment of memory begins, how long it is and what it may be used for. This one is the second entry of the processor's table.
; The original is hand-written assembly as well: it needs privileged instructions, and a far jump, which makes the processor read the new entry.
	.686p
	.model flat

	.code
; @asm 0x2d6434
	public _XapiChangeCodeSelectorLimit@8
_XapiChangeCodeSelectorLimit@8 proc near
	mov ecx, [esp + 4]		; the new descriptor
	mov edx, [esp + 8]
	sgdt fword ptr [esp + 6]	; the table's size and address; the address lands on the upper half of the parameter
	mov eax, [esp + 8]
	cli
	xchg [eax + 8], ecx
	xchg [eax + 0ch], edx
	sti
	db 0eah				; jmp 8:loaded, where 8 is the offset of the entry; the assembler has no notation for this far jump
	dd loaded
	dw 8
loaded:
	mov eax, ecx
	ret 8
_XapiChangeCodeSelectorLimit@8 endp
	end
