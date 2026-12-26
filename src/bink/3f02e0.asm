; MMX colour converters of the movie player for 16 bits for each pixel without transparency, four pixels at a time.
; @asm 0x3f02e0
; @asm 0x3f0530
	include convert_mmx.inc
	include convert_mmx16.inc

BINK16	segment para public 'CODE'

row_16	macro to, from, smooth
	local next
	begin_row_16 to, from, 3
next:
	load_4 smooth
	pack_16
	add edi, 8
	mov eax, to
	movq qword ptr [edi - 8], mm1
	cmp edi, eax
	jb next
	endm

rows_16	macro smooth
	enter_row
	row_16 to, from, smooth
	mov from, edx
	row_16 to_2, from_2, smooth
	mov from_u, ebp
	mov from_v, ebx
	mov from_2, edx
	leave_row
	endm

	public _function_3f02e0@4
_function_3f02e0@4 proc near
	rows_16 0
_function_3f02e0@4 endp

	align 16
	public _function_3f0530@4
_function_3f0530@4 proc near
	rows_16 1
_function_3f0530@4 endp

BINK16	ends
	end
