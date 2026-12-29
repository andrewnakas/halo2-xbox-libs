; MMX converters of the movie player for both formats with 32 bits for each pixel: the ones without colors, and the
; ones that double the width of the picture.
; @asm 0x3f4980
; @asm 0x3f4b40
; @asm 0x3f4dc0
; @asm 0x3f50e0
	include convert_mmx.inc
	include convert_mmx32.inc

	extern _g_mmx_gray_to_32:qword, _g_mmx_gray_to_32_2:qword

three_a	equ _g_mmx_gray_to_32     ; twice 00010101h: copies 8 bits to red, green and blue
three_b	equ _g_mmx_gray_to_32_2   ; the same again

BINK32MX segment para public 'CODE'

; Eight pixels at a time: limits their levels to 0..255, puts each level into both words of a pixel, multiplies it into red, green and
; blue (three_a), and then doubles the whole pixel.
wide_gray_row macro to, from, to_register, from_register
	local next
	mov to_register, to
	mov from_register, from
	mov eax, count
	shl eax, 5
	add eax, to_register
	align 16
next:
	movd mm3, dword ptr [from_register]
	pxor mm4, mm4
	movd mm6, dword ptr [from_register + 4]
	punpcklbw mm3, mm4
	psubusw mm3, mm0
	punpcklbw mm6, mm4
	psubusw mm6, mm0
	psllw mm3, 2
	pmulhw mm3, mm5
	psllw mm6, 2
	movq mm7, top
	pmulhw mm6, mm5
	add from_register, 8
	add to_register, 64
	paddsw mm3, mm7
	psubusw mm3, mm7
	paddsw mm6, mm7
	movq mm1, mm3
	punpcklwd mm3, mm3
	punpckhwd mm1, mm1
	pmullw mm3, mm2
	pmullw mm1, mm2
	psubusw mm6, mm7
	movq mm4, mm6
	punpcklwd mm6, mm6
	punpckhwd mm4, mm4
	pmullw mm6, mm2
	movq mm7, mm3
	punpckldq mm3, mm3
	punpckhdq mm7, mm7
	pmullw mm4, mm2
	movq qword ptr [to_register - 64], mm3
	movq mm3, mm1
	movq qword ptr [to_register - 56], mm7
	punpckldq mm1, mm1
	punpckhdq mm3, mm3
	movq mm7, mm6
	movq qword ptr [to_register - 48], mm1
	punpckldq mm6, mm6
	movq qword ptr [to_register - 40], mm3
	punpckhdq mm7, mm7
	movq qword ptr [to_register - 32], mm6
	movq mm3, mm4
	movq qword ptr [to_register - 24], mm7
	punpckldq mm4, mm4
	punpckhdq mm3, mm3
	cmp to_register, eax
	movq qword ptr [to_register - 16], mm4
	movq qword ptr [to_register - 8], mm3
	jb next
	mov to, to_register
	mov from, from_register
	endm

; Converts two rows without colors, doubled in width, 8 pixels at a time.
; @retail 0x3f4980
	public _wide_gray_32_mmx@4
_wide_gray_32_mmx@4 proc near
	enter_row
	movq mm0, black
	movq mm2, three_a
	movq mm5, scale
	wide_gray_row to, from, esi, ecx
	wide_gray_row to_2, from_2, edi, edx
	leave_row
_wide_gray_32_mmx@4 endp

BINK32MX ends

BINK32X2 segment para public 'CODE'

wide_row macro to, from, odd
	local next
	mov edi, to
	mov edx, from
	mov ebp, from_u
	mov ebx, from_v
	mov eax, count
	shl eax, 5
	add eax, edi
	mov to, eax
	movq mm7, top
next:
	load_4 odd
	pack_32
	por mm1, mm3
	punpckhwd mm5, mm0
	movq mm3, mm1
	punpckhwd mm6, mm0
	pslld mm5, 8
	add edi, 32
	punpckldq mm1, mm1
	por mm4, mm5
	punpckhdq mm3, mm3
	movq qword ptr [edi - 32], mm1
	pslld mm6, 16
	movq qword ptr [edi - 24], mm3
	por mm4, mm6
	movq mm6, mm4
	punpckldq mm4, mm4
	punpckhdq mm6, mm6
	mov eax, to
	movq qword ptr [edi - 16], mm4
	movq qword ptr [edi - 8], mm6
	cmp edi, eax
	jb next
	mov from, edx
	endm

wide_rows macro odd
	enter_row
	wide_row to, from, odd
	wide_row to_2, from_2, odd
	mov from_u, ebp
	mov from_v, ebx
	leave_row
	endm

; Converts two rows with colors, doubled in width, 4 pixels at a time.
; @retail 0x3f4b40
	public _wide_32_mmx@4
_wide_32_mmx@4 proc near
	wide_rows 0
_wide_32_mmx@4 endp

	align 16
; Converts two rows with colors that begin with an odd column, doubled in width, 4 pixels at a time.
; @retail 0x3f4dc0
	public _wide_odd_32_mmx@4
_wide_odd_32_mmx@4 proc near
	wide_rows 1
_wide_odd_32_mmx@4 endp

BINK32X2 ends

BINK32M	segment para public 'CODE'

; Eight gray pixels at a time in the width of the picture: like wide_gray_row, but without doubling the pixels at the end.
gray_row macro to, from, to_register, from_register
	local next
	mov to_register, to
	mov from_register, from
	mov eax, count
	shl eax, 4
	add eax, to_register
	align 16
next:
	movd mm3, dword ptr [from_register]
	pxor mm4, mm4
	movd mm6, dword ptr [from_register + 4]
	punpcklbw mm3, mm4
	psubusw mm3, mm0
	punpcklbw mm6, mm4
	psubusw mm6, mm0
	psllw mm3, 2
	pmulhw mm3, mm5
	psllw mm6, 2
	pmulhw mm6, mm5
	nop
	add from_register, 8
	add to_register, 32
	paddsw mm3, mm7
	psubusw mm3, mm7
	paddsw mm6, mm7
	movq mm1, mm3
	punpcklwd mm3, mm3
	punpckhwd mm1, mm1
	pmullw mm3, mm2
	pmullw mm1, mm2
	psubusw mm6, mm7
	movq mm4, mm6
	punpcklwd mm6, mm6
	punpckhwd mm4, mm4
	pmullw mm6, mm2
	movq qword ptr [to_register - 32], mm3
	pmullw mm4, mm2
	movq qword ptr [to_register - 24], mm1
	movq qword ptr [to_register - 16], mm6
	movq qword ptr [to_register - 8], mm4
	cmp to_register, eax
	jb next
	mov to, to_register
	mov from, from_register
	endm

; Converts two rows without colors, 8 pixels at a time.
; @retail 0x3f50e0
	public _gray_32_mmx@4
_gray_32_mmx@4 proc near
	enter_row
	movq mm7, top
	movq mm0, black
	movq mm2, three_b
	movq mm5, scale
	gray_row to, from, esi, ecx
	gray_row to_2, from_2, edi, edx
	leave_row
_gray_32_mmx@4 endp

BINK32M	ends
	end
