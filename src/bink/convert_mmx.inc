; The common part of the colour converters that were written by hand for MMX. Every one of them converts two rows of the picture, one
; after the other, and leaves the pointers behind the last pixel; the count is that of a row, in groups of pixels.
; Registers: edi or esi = to, edx or ecx = from (brightness), ebp and ebx = from (colour differences), eax = end of the row.

	.686
	.mmx
	.model flat

	extern _data_577ff0:dword         ; where the converters read and write (s_convert_place)

to	equ <_data_577ff0[0]>             ; the first row
to_2	equ <_data_577ff0[4]>             ; the second
from	equ <_data_577ff0[8]>             ; brightness
from_2	equ <_data_577ff0[12]>
from_u	equ <_data_577ff0[16]>            ; colour differences
from_v	equ <_data_577ff0[20]>
alpha	equ <_data_577ff0[24]>            ; transparency
alpha_2	equ <_data_577ff0[28]>

	extern _data_579018:dword, _data_579418:dword, _data_579818:dword, _data_579c18:dword

u_blue	equ _data_579018                  ; what a colour difference adds to a part of the pixel
v_green	equ _data_579418
u_green	equ _data_579818
v_red	equ _data_579c18

	extern _data_466d98:qword, _data_466da0:qword, _data_466da8:qword

black	equ _data_466d98                  ; four times 16, the darkest brightness
scale	equ _data_466da0                  ; four times 1.164 (255 / 219)
top	equ _data_466da8                  ; four times 7f00: added and subtracted with saturation it cuts to 0..255

count	equ [esp + 20]                    ; the parameter, behind the four registers

enter_row macro
	push ebx
	push ebp
	push esi
	push edi
	endm

leave_row macro
	pop edi
	pop esi
	pop ebp
	pop ebx
	ret 4
	endm

; the brightness of four pixels to mm4, their blue, green and red differences to mm1, mm2, mm3; mm0 becomes 0.
; Two pixels share a difference; with `smooth` the second of them gets the one of the pixel to its right
load_4	macro smooth
	movd mm4, dword ptr [edx]
	pxor mm0, mm0
	xor eax, eax
	add edx, 4
	mov al, byte ptr [ebp]
	punpcklbw mm4, mm0
	movd mm2, u_green[eax * 4]
	movd mm1, u_blue[eax * 4]
	mov al, byte ptr [ebp + 1]
	add ebp, 2
	psubusw mm4, black
	movd mm6, u_green[eax * 4]
	punpckldq mm1, qword ptr u_blue[eax * 4]
	mov al, byte ptr [ebx]
	psllw mm4, 2
	pmulhw mm4, scale
	movd mm5, v_green[eax * 4]
	movd mm3, v_red[eax * 4]
	paddw mm2, mm5
	mov al, byte ptr [ebx + 1]
	add ebx, 2
	movd mm5, v_green[eax * 4]
	punpckldq mm3, qword ptr v_red[eax * 4]
	paddw mm6, mm5
	if smooth
	mov al, byte ptr [ebp]
	endif
	punpckldq mm2, mm6
	if smooth
	psrlq mm1, 16
	movd mm6, u_blue[eax * 4]
	psrlq mm2, 16
	movd mm5, u_green[eax * 4]
	psrlq mm3, 16
	mov al, byte ptr [ebx]
	psllq mm6, 48
	por mm1, mm6
	movd mm6, v_green[eax * 4]
	paddw mm5, mm6
	movd mm6, v_red[eax * 4]
	psllq mm5, 48
	psllq mm6, 48
	por mm2, mm5
	por mm3, mm6
	endif
	endm
