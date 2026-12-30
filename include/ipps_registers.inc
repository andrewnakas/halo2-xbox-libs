; Saves the registers that a caller expects unchanged, for the hand-written Fourier transforms of Intel's signal processing library.
; Arguments then begin at [esp + 20].

save_all macro
	push ebx
	push esi
	push edi
	push ebp
	endm

; Restores them and returns to the caller.
restore_all macro
	pop ebp
	pop edi
	pop esi
	pop ebx
	ret
	endm
