; The MMX converters for 16 bits for each pixel.

; loads the pointers for a row; `shift`: 1 << shift bytes of the surface for each count
begin_row_16 macro to, from, shift
	mov edi, to
	mov ebp, from_u
	mov ebx, from_v
	mov edx, from
	mov eax, count
	shl eax, shift
	add eax, edi
	mov to, eax
	movq mm7, top
	align 16
	endm

; the same with transparency
begin_row_16a macro to, from, alpha
	mov edi, to
	mov ebp, from_u
	mov ebx, from_v
	mov edx, from
	mov ecx, alpha
	mov eax, count
	shl eax, 3
	add eax, edi
	mov to, eax
	movq mm7, top
	align 16
	endm

	extern _g_blue_place:qword, _g_green_place:qword, _g_red_place:qword
	extern _g_blue_lost:qword, _g_green_lost:qword, _g_red_lost:qword

to_blue	equ _g_blue_place         ; where the parts of a pixel stand in the surface's format
to_green equ _g_green_place
to_red	equ _g_red_place
cut_blue equ _g_blue_lost         ; and how many bits they lose
cut_green equ _g_green_lost
cut_red	equ _g_red_lost           ; adds the brightness, cuts to 0..255 and puts four pixels together in mm1
pack_16	macro
	paddw mm1, mm4
	paddw mm2, mm4
	paddsw mm1, mm7
	paddw mm3, mm4
	psubusw mm1, mm7
	psrlw mm1, cut_blue
	paddsw mm2, mm7
	psllw mm1, to_blue
	psubusw mm2, mm7
	psrlw mm2, cut_green
	paddsw mm3, mm7
	psllw mm2, to_green
	psubusw mm3, mm7
	psrlw mm3, cut_red
	por mm1, mm2
	psllw mm3, to_red
	por mm1, mm3
	endm
