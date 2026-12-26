; MMX colour converters of the movie player for one bit of transparency and 5 for each of red, green and blue, four pixels at a time.
; @asm 0x3f2cd0
; @asm 0x3f2f30
	include convert_mmx.inc
	include convert_mmx16.inc

BINK5551 segment para public 'CODE'

; `blue` shifts the blue part to its place, which is where it stands already
row_5551 macro to, smooth, blue
	local next
next:
	load_4 smooth
	paddw mm1, mm4
	mov eax, dword ptr [ecx]
	paddw mm2, mm4
	and eax, 80808080h
	paddsw mm1, mm7
	movd mm6, eax
	paddw mm3, mm4
	punpcklbw mm0, mm6
	psubusw mm1, mm7
	psrlw mm1, 3
	paddsw mm2, mm7
	if blue
	psllw mm1, 0
	endif
	psubusw mm2, mm7
	psrlw mm2, 3
	paddsw mm3, mm7
	psllw mm2, 5
	psubusw mm3, mm7
	psrlw mm3, 3
	por mm1, mm2
	psllw mm3, 10
	por mm1, mm0
	por mm1, mm3
	add edi, 8
	mov eax, to
	add ecx, 4
	movq qword ptr [edi - 8], mm1
	cmp edi, eax
	jb next
	endm

end_rows_5551 macro
	mov from_u, ebp
	mov from_v, ebx
	mov from_2, edx
	mov alpha_2, ecx
	leave_row
	endm

	public _function_3f2cd0@4
_function_3f2cd0@4 proc near
	enter_row
	begin_row_16a to, from, alpha
	row_5551 to, 0, 0
	mov from, edx
	mov alpha, ecx
	begin_row_16a to_2, from_2, alpha_2
	row_5551 to_2, 0, 0
	end_rows_5551
_function_3f2cd0@4 endp

; the second row goes on with the transparency of the first, whose pointer stays where it was
	align 16
	public _function_3f2f30@4
_function_3f2f30@4 proc near
	enter_row
	begin_row_16a to, from, alpha
	row_5551 to, 1, 0
	mov from, edx
	begin_row_16 to_2, from_2, 3
	row_5551 to_2, 1, 1
	end_rows_5551
_function_3f2f30@4 endp

BINK5551 ends
	end
