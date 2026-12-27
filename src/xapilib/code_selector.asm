; Base library: exchanges the kernel's code selector (the second entry of the processor's descriptor table) and returns the old one.
; Hand-written in the original as well: privileged instructions, and a far jump that makes the processor load the new selector.
	.686p
	.model flat

	.code
; @asm 0x2d6434
	public _XapiChangeCodeSelectorLimit@8
_XapiChangeCodeSelectorLimit@8 proc near
	mov ecx, [esp + 4]
	mov edx, [esp + 8]
	sgdt fword ptr [esp + 6]	; the table's address lands on the second parameter
	mov eax, [esp + 8]
	cli
	xchg [eax + 8], ecx
	xchg [eax + 0ch], edx
	sti
	db 0eah				; jmp 8:loaded; the assembler has no notation for a far jump to a constant selector
	dd loaded
	dw 8
loaded:
	mov eax, ecx
	ret 8
_XapiChangeCodeSelectorLimit@8 endp
	end
