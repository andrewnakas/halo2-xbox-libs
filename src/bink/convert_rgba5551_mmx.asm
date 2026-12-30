; MMX color converters of the movie player for one bit of transparency and 5 for each of red, green and blue, four pixels at
; a time.
; @asm 0x3f2cd0
; @asm 0x3f2f30
	include convert_mmx.inc
	include convert_mmx16.inc

BINK5551 segment para public 'CODE'

; Converts one row. `blue` is 1 if there is an instruction that puts the blue part into its place, although it is there already
; (a shift by 0): only one of the four rows below has it.
row_5551 macro to, odd, blue
	local next
next:
	load_4 odd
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

; Converts two rows with colors, 4 pixels at a time.
; @retail 0x3f2cd0
	public _rgba5551_mmx@4
_rgba5551_mmx@4 proc near
	enter_row
	begin_row_16 to, from, 3, 1, alpha
	row_5551 to, 0, 0
	mov from, edx
	mov alpha, ecx
	begin_row_16 to_2, from_2, 3, 1, alpha_2
	row_5551 to_2, 0, 0
	end_rows_5551
_rgba5551_mmx@4 endp

	align 16
; Converts two rows with colors that begin with an odd column, 4 pixels at a time. The second row goes on with the transparency of
; the first one, see convert_rgba5551.c: `alpha` stays where it was, and `alpha_2` gets the place after both rows.
; @retail 0x3f2f30
	public _rgba5551_odd_mmx@4
_rgba5551_odd_mmx@4 proc near
	enter_row
	begin_row_16 to, from, 3, 1, alpha
	row_5551 to, 1, 0
	mov from, edx
	begin_row_16 to_2, from_2, 3, 0
	row_5551 to_2, 1, 1
	end_rows_5551
_rgba5551_odd_mmx@4 endp

BINK5551 ends
	end
