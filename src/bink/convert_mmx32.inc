; The MMX converters for 32 bits for each pixel.

; Loads the pointers for a row; `shift`: 1 << shift bytes of the surface for each count.
; Loads `alpha`, the pointer to the transparency, only if `has_alpha` is 1.
begin_row_32 macro to, from, shift, has_alpha, alpha
	mov edi, to
	mov edx, from
	mov ebp, from_u
	mov ebx, from_v
	if has_alpha
	mov ecx, alpha
	endif
	mov eax, count
	shl eax, shift
	add eax, edi
	mov to, eax
	movq mm7, top
	endm

; Adds the brightness, limits to 0..255 and begins to put the parts together. Of the first two pixels mm1 has blue and green and
; mm3 red, all in their places. Of the other two mm4 has blue in its place; green and red are still numbers of 16 bits in the
; upper halves of mm5 and mm6, so the caller unpacks them, shifts them into place and joins the three.
pack_32	macro
	paddw mm1, mm4
	paddw mm2, mm4
	paddsw mm1, mm7
	paddw mm3, mm4
	psubusw mm1, mm7
	paddsw mm2, mm7
	movq mm4, mm1
	psubusw mm2, mm7
	punpcklwd mm1, mm0
	movq mm5, mm2
	punpcklwd mm2, mm0
	paddsw mm3, mm7
	pslld mm2, 8
	psubusw mm3, mm7
	punpckhwd mm4, mm0
	movq mm6, mm3
	punpcklwd mm3, mm0
	pslld mm3, 16
	por mm1, mm2
	endm
