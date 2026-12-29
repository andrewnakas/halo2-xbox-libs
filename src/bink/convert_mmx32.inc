; The MMX converters for 32 bits for each pixel.

; adds the brightness, limits to 0..255 and begins to put the parts together: the first two pixels stand in mm1 (blue and
; green) and mm3 (red), the other two in mm4, mm5 and mm6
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
