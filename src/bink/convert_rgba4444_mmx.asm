; MMX color converters of the movie player for 4 bits for each of transparency, red, green and blue, four pixels at a time.
; @asm 0x3f17b0
; @asm 0x3f1a10
	include convert_mmx.inc
	include convert_mmx16.inc

BINK4444 segment para public 'CODE'

row_4444 macro to, from, alpha, odd
	local next
	begin_row_16 to, from, 3, 1, alpha
next:
	load_4 odd
	paddw mm1, mm4
	paddw mm2, mm4
	paddsw mm1, mm7
	paddw mm3, mm4
	psubusw mm1, mm7
	psrlw mm1, 4
	paddsw mm2, mm7
	movd mm6, dword ptr [ecx]
	psubusw mm2, mm7
	psrlw mm2, 4
	paddsw mm3, mm7
	psllw mm2, 4
	psubusw mm3, mm7
	psrlw mm3, 4
	por mm1, mm2
	psllw mm3, 8
	punpcklbw mm6, mm0
	por mm1, mm3
	psrlw mm6, 4
	psllw mm6, 12
	add edi, 8
	por mm1, mm6
	mov eax, to
	add ecx, 4
	movq qword ptr [edi - 8], mm1
	cmp edi, eax
	jb next
	endm

rows_4444 macro odd
	enter_row
	row_4444 to, from, alpha, odd
	mov from, edx
	mov alpha, ecx
	row_4444 to_2, from_2, alpha_2, odd
	mov from_u, ebp
	mov from_v, ebx
	mov from_2, edx
	mov alpha_2, ecx
	leave_row
	endm

; Converts two rows with colors, 4 pixels at a time.
; @retail 0x3f17b0
	public _rgba4444_mmx@4
_rgba4444_mmx@4 proc near
	rows_4444 0
_rgba4444_mmx@4 endp

	align 16
; Converts two rows with colors that begin with an odd column, 4 pixels at a time.
; @retail 0x3f1a10
	public _rgba4444_odd_mmx@4
_rgba4444_odd_mmx@4 proc near
	rows_4444 1
_rgba4444_odd_mmx@4 endp

BINK4444 ends
	end
