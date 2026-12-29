; MMX color converters of the movie player for 32 bits for each pixel with transparency, four pixels at a time.
; @asm 0x3eeff0
; @asm 0x3ef290
	include convert_mmx.inc
	include convert_mmx32.inc

BINK32A	segment para public 'CODE'

row_32a	macro to, from, alpha, odd
	local next
	mov edi, to
	mov edx, from
	mov ebp, from_u
	mov ebx, from_v
	mov ecx, alpha
	mov eax, count
	shl eax, 4
	add eax, edi
	mov to, eax
	movq mm7, top
next:
	load_4 odd
	pack_32
	movd mm2, dword ptr [ecx]         ; the transparency goes to the upper byte of each pixel
	por mm1, mm3
	pxor mm3, mm3
	punpckhwd mm5, mm0
	punpcklbw mm3, mm2
	pxor mm2, mm2
	punpcklwd mm2, mm3
	punpckhwd mm6, mm0
	por mm1, mm2
	pslld mm5, 8
	pxor mm2, mm2
	movq qword ptr [edi], mm1
	punpckhwd mm2, mm3
	pslld mm6, 16
	por mm4, mm2
	por mm4, mm5
	add ecx, 4
	add edi, 16
	por mm4, mm6
	mov eax, to
	movq qword ptr [edi - 8], mm4
	cmp edi, eax
	jb next
	mov from, edx
	mov alpha, ecx
	endm

rows_32a macro odd
	enter_row
	row_32a to, from, alpha, odd
	row_32a to_2, from_2, alpha_2, odd
	mov from_u, ebp
	mov from_v, ebx
	leave_row
	endm

; Converts two rows with colors, 4 pixels at a time.
; @retail 0x3eeff0
	public _rgba32_mmx@4
_rgba32_mmx@4 proc near
	rows_32a 0
_rgba32_mmx@4 endp

	align 16
; Converts two rows with colors that begin with an odd column, 4 pixels at a time.
; @retail 0x3ef290
	public _rgba32_odd_mmx@4
_rgba32_odd_mmx@4 proc near
	rows_32a 1
_rgba32_odd_mmx@4 endp

BINK32A	ends
	end
