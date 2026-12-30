; MMX color converters of the movie player for 16 bits for each pixel without transparency, four pixels at a time.
; @asm 0x3f02e0
; @asm 0x3f0530
	include convert_mmx.inc
	include convert_mmx16.inc

BINK16	segment para public 'CODE'

row_16	macro to, from, odd
	local next
	begin_row_16 to, from, 3, 0
next:
	load_4 odd
	pack_16
	add edi, 8
	mov eax, to
	movq qword ptr [edi - 8], mm1
	cmp edi, eax
	jb next
	endm

rows_16	macro odd
	enter_row
	row_16 to, from, odd
	mov from, edx
	row_16 to_2, from_2, odd
	mov from_u, ebp
	mov from_v, ebx
	mov from_2, edx
	leave_row
	endm

; Converts two rows with colors, 4 pixels at a time.
; @retail 0x3f02e0
	public _rgb16_mmx@4
_rgb16_mmx@4 proc near
	rows_16 0
_rgb16_mmx@4 endp

	align 16
; Converts two rows with colors that begin with an odd column, 4 pixels at a time.
; @retail 0x3f0530
	public _rgb16_odd_mmx@4
_rgb16_odd_mmx@4 proc near
	rows_16 1
_rgb16_odd_mmx@4 endp

BINK16	ends
	end
