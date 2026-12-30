; MMX converters of the movie player for surfaces of the kind YUY2. They only put the bytes into the order brightness, U,
; brightness, V.
; @asm 0x3f3df0
; @asm 0x3f3ee0
; @asm 0x3f3f80
; @asm 0x3f4040
	include convert_mmx.inc

	extern _g_mmx_no_color:qword

gray	equ _g_mmx_no_color          ; eight times 80h, the color differences of gray

BINKYUY2 segment para public 'CODE'

; One row, eight pixels at a time.
row_yuy2 macro to, from
	local next
	mov edi, to
	mov ebp, from_u
	mov ebx, from_v
	mov edx, from
	mov ecx, count
	lea ecx, [edi + ecx * 8 - 16]
	align 16
next:
	movd mm1, dword ptr [ebp]
	movd mm2, dword ptr [ebx]
	movq mm6, qword ptr [edx]
	punpcklbw mm1, mm2
	movq mm7, mm6
	punpcklbw mm6, mm1
	add ebp, 4
	add ebx, 4
	movq qword ptr [edi], mm6
	punpckhbw mm7, mm1
	add edx, 8
	cmp edi, ecx
	movq qword ptr [edi + 8], mm7
	lea edi, [edi + 16]
	jb next
	mov to, edi
	endm

; Converts two rows with colors, 8 pixels at a time.
; @retail 0x3f3df0
	public _yuy2_mmx@4
_yuy2_mmx@4 proc near
	enter_row
	row_yuy2 to, from
	mov from, edx
	row_yuy2 to_2, from_2
	mov from_u, ebp
	mov from_v, ebx
	mov from_2, edx
	leave_row
_yuy2_mmx@4 endp

; Writes the brightness of four pixels, each twice, with the U and V in `colors`; `bright` and `copy` are free registers.
put_wide macro to, from, bright, copy, colors
	movd bright, dword ptr [from]
	add from, 4
	punpcklbw bright, bright
	movq copy, bright
	punpckhbw copy, colors
	movq qword ptr [to + 8], copy
	punpcklbw bright, colors
	movq qword ptr [to], bright
	add to, 16
	endm

BINKYUY2 ends

BINKYUY2MX segment para public 'CODE'

; Converts two rows without colors, doubled in width, 4 pixels at a time.
; @retail 0x3f3ee0
	public _yuy2_wide_gray_mmx@4
_yuy2_wide_gray_mmx@4 proc near
	enter_row
	movq mm1, gray
	mov esi, to
	mov edi, to_2
	mov ecx, from
	mov edx, from_2
	mov eax, count
	shl eax, 4
	add eax, esi
	mov to, eax
	align 16
wide_gray:
	put_wide edi, edx, mm5, mm3, mm1
	put_wide esi, ecx, mm6, mm4, mm1
	mov eax, to
	cmp esi, eax
	jb wide_gray
	mov to_2, edi
	mov from, ecx
	mov from_2, edx
	leave_row
_yuy2_wide_gray_mmx@4 endp

BINKYUY2MX ends

BINKYUY2X2 segment para public 'CODE'

; Converts two rows with colors, doubled in width, 4 pixels at a time.
; @retail 0x3f3f80
	public _yuy2_wide_mmx@4
_yuy2_wide_mmx@4 proc near
	enter_row
	mov esi, to
	mov edi, to_2
	mov ebp, from_u
	mov ebx, from_v
	mov ecx, from
	mov edx, from_2
	mov eax, count
	shl eax, 4
	add eax, esi
	mov to, eax
wide:
	xor eax, eax
	mov ax, word ptr [ebp]
	movd mm1, eax
	mov ax, word ptr [ebx]
	movd mm2, eax
	punpcklbw mm1, mm2
	punpcklwd mm1, mm1
	add ebp, 2
	add ebx, 2
	put_wide edi, edx, mm5, mm3, mm1
	put_wide esi, ecx, mm6, mm4, mm1
	mov eax, to
	cmp esi, eax
	jb wide
	mov to_2, edi
	mov from_u, ebp
	mov from_v, ebx
	mov from, ecx
	mov from_2, edx
	leave_row
_yuy2_wide_mmx@4 endp

BINKYUY2X2 ends

BINKYUY2M segment para public 'CODE'

; Puts the brightness of four pixels at a time together with the colors of gray. The caller stores the two pointers.
gray_row macro to, from, to_register, from_register
	local next
	mov to_register, to
	mov from_register, from
	mov eax, count
	lea eax, [to_register + eax * 8]
	align 16
next:
	movd mm1, dword ptr [from_register]
	punpcklbw mm1, mm2
	add to_register, 8
	add from_register, 4
	cmp to_register, eax
	movq qword ptr [to_register - 8], mm1
	jb next
	endm

; Converts two rows without colors, 4 pixels at a time.
; @retail 0x3f4040
	public _yuy2_gray_mmx@4
_yuy2_gray_mmx@4 proc near
	enter_row
	movq mm2, gray
	gray_row to, from, esi, ecx
	mov to, eax
	mov from, ecx
	gray_row to_2, from_2, edi, edx
	mov to_2, edi
	mov from_2, edx
	leave_row
_yuy2_gray_mmx@4 endp

BINKYUY2M ends
	end
