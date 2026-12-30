; MMX converters of the movie player for all formats of red, green and blue with 16 bits for each pixel: the ones without colors,
; and the ones that double the width of the picture. The last one, which nothing calls, takes the pixels from a table instead of MMX.
; @asm 0x3f40e0
; @asm 0x3f4220
; @asm 0x3f4480
; @asm 0x3f4780
; @asm 0x3f4890
	include convert_mmx.inc
	include convert_mmx16.inc

	extern _g_mmx_gray_to_16:qword, _g_mmx_scale_16:qword, _g_mmx_top_16:qword
	extern _g_gray_16:dword

three	equ _g_mmx_gray_to_16       ; four times the number that puts a level into red, green and blue, wherever the format has them
scale_16 equ _g_mmx_scale_16      ; the factor that makes a level of 4 or 5 bits from the brightness
top_16	equ _g_mmx_top_16          ; like `top`
gray_16	equ _g_gray_16            ; the pixel of each brightness

; Loads the brightness of eight pixels and makes gray pixels of it, in mm3 and mm6; moves both pointers on.
load_gray_16 macro from, to, step
	movd mm3, dword ptr [from]
	pxor mm4, mm4
	movd mm6, dword ptr [from + 4]
	punpcklbw mm3, mm4
	psubusw mm3, mm0
	punpcklbw mm6, mm4
	psubusw mm6, mm0
	pmulhw mm3, mm5
	pmulhw mm6, mm5
	nop
	add from, 8
	add to, step
	paddsw mm3, mm7
	psubusw mm3, mm7
	paddsw mm6, mm7
	pmullw mm3, mm2
	psubusw mm6, mm7
	pmullw mm6, mm2
	endm

begin_gray_16 macro
	enter_row
	movq mm7, top_16
	movq mm0, black
	movq mm2, three
	movq mm5, scale_16
	endm

BINK16MX segment para public 'CODE'

wide_gray_row macro to, from, to_register, from_register
	local next
	mov to_register, to
	mov from_register, from
	mov eax, count
	shl eax, 4
	add eax, to_register
	align 16
next:
	load_gray_16 from_register, to_register, 32
	movq mm1, mm3
	punpcklwd mm3, mm3
	punpckhwd mm1, mm1
	movq mm4, mm6
	movq qword ptr [to_register - 32], mm3
	punpcklwd mm6, mm6
	movq qword ptr [to_register - 24], mm1
	punpckhwd mm4, mm4
	movq qword ptr [to_register - 16], mm6
	movq qword ptr [to_register - 8], mm4
	cmp to_register, eax
	jb next
	mov to, to_register
	mov from, from_register
	endm

; Converts two rows without colors, doubled in width, 8 pixels at a time.
; @retail 0x3f40e0
	public _wide_gray_16_mmx@4
_wide_gray_16_mmx@4 proc near
	begin_gray_16
	wide_gray_row to, from, esi, ecx
	wide_gray_row to_2, from_2, edi, edx
	leave_row
_wide_gray_16_mmx@4 endp

BINK16MX ends

BINK16X2 segment para public 'CODE'

wide_row macro to, from, odd
	local next
	begin_row_16 to, from, 4, 0
next:
	load_4 odd
	pack_16
	add edi, 16
	movq mm3, mm1
	punpcklwd mm1, mm1
	mov eax, to
	punpckhwd mm3, mm3
	movq qword ptr [edi - 16], mm1
	movq qword ptr [edi - 8], mm3
	cmp edi, eax
	jb next
	endm

wide_rows macro odd
	enter_row
	wide_row to, from, odd
	mov from, edx
	wide_row to_2, from_2, odd
	mov from_u, ebp
	mov from_v, ebx
	mov from_2, edx
	leave_row
	endm

; Converts two rows with colors, doubled in width, 4 pixels at a time.
; @retail 0x3f4220
	public _wide_16_mmx@4
_wide_16_mmx@4 proc near
	wide_rows 0
_wide_16_mmx@4 endp

	align 16
; Converts two rows with colors that begin with an odd column, doubled in width, 4 pixels at a time.
; @retail 0x3f4480
	public _wide_odd_16_mmx@4
_wide_odd_16_mmx@4 proc near
	wide_rows 1
_wide_odd_16_mmx@4 endp

BINK16X2 ends

BINK16M	segment para public 'CODE'

gray_row macro to, from, to_register, from_register
	local next
	mov to_register, to
	mov from_register, from
	mov eax, count
	shl eax, 3
	add eax, to_register
	align 16
next:
	load_gray_16 from_register, to_register, 16
	movq qword ptr [to_register - 16], mm3
	movq qword ptr [to_register - 8], mm6
	cmp to_register, eax
	jb next
	mov to, to_register
	mov from, from_register
	endm

; Converts two rows without colors, 8 pixels at a time.
; @retail 0x3f4780
	public _gray_16_mmx@4
_gray_16_mmx@4 proc near
	begin_gray_16
	gray_row to, from, esi, ecx
	gray_row to_2, from_2, edi, edx
	leave_row
_gray_16_mmx@4 endp

; One row from the table, without MMX.
table_row macro
	local next
	mov ebp, count
	xor eax, eax
	align 16
next:
	mov al, byte ptr [esi]
	xor ecx, ecx
	mov cl, byte ptr [esi + 1]
	add edi, 8
	mov edx, gray_16[eax * 4]
	mov al, byte ptr [esi + 2]
	mov ebx, gray_16[ecx * 4]
	mov cl, byte ptr [esi + 3]
	shl ebx, 16
	mov eax, gray_16[eax * 4]
	mov ecx, gray_16[ecx * 4]
	or ebx, edx
	shl ecx, 16
	mov dword ptr [edi - 8], ebx
	or ecx, eax
	add esi, 4
	mov dword ptr [edi - 4], ecx
	xor eax, eax
	dec ebp
	jne next
	endm

	align 16
; Converts two rows without colors, 4 pixels at a time, from the table g_gray_16 and without MMX. Nothing calls it.
; @retail 0x3f4890
	public _gray_16_table@4
_gray_16_table@4 proc near
	enter_row
	mov esi, from
	mov edi, to
	table_row
	mov from, esi
	mov to, edi
	mov esi, from_2
	mov edi, to_2
	table_row
	mov from_2, esi
	mov to_2, edi
	leave_row
_gray_16_table@4 endp

BINK16M	ends
	end
