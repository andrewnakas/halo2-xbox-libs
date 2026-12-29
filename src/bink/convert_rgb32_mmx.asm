; MMX color converters of the movie player for 32 bits for each pixel without transparency, four pixels at a time.
; @asm 0x3edc20
; @asm 0x3ede70
	include convert_mmx.inc
	include convert_mmx32.inc

BINK32	segment para public 'CODE'

row_32	macro to, from, odd
	local next
	mov edi, to
	mov edx, from
	mov ebp, from_u
	mov ebx, from_v
	mov eax, count
	shl eax, 4
	add eax, edi
	mov to, eax
	movq mm7, top
next:
	load_4 odd
	pack_32
	por mm1, mm3
	punpckhwd mm5, mm0
	punpckhwd mm6, mm0
	pslld mm5, 8
	movq qword ptr [edi], mm1
	pslld mm6, 16
	por mm4, mm5
	add edi, 16
	por mm4, mm6
	mov eax, to
	movq qword ptr [edi - 8], mm4
	cmp edi, eax
	jb next
	mov from, edx
	endm

rows_32	macro odd
	enter_row
	row_32 to, from, odd
	row_32 to_2, from_2, odd
	mov from_u, ebp
	mov from_v, ebx
	leave_row
	endm

; Converts two rows with colors, 4 pixels at a time.
; @retail 0x3edc20
	public _rgb32_mmx@4
_rgb32_mmx@4 proc near
	rows_32 0
_rgb32_mmx@4 endp

	align 16
; Converts two rows with colors that begin with an odd column, 4 pixels at a time.
; @retail 0x3ede70
	public _rgb32_odd_mmx@4
_rgb32_odd_mmx@4 proc near
	rows_32 1
_rgb32_odd_mmx@4 endp

BINK32	ends
	end
