; The common part of the MMX converters. Every one of them converts two rows of the picture and leaves the pointers of what it has
; used after the last pixel, except rgba5551_odd_mmx, see there. The count is that of one row, in groups of four pixels, even for
; those that take eight at a time.
; Registers for MMX except YUY2. The table lookup in gray_16_table uses other registers.
;   with colors       edi = to, edx = brightness, ebp = U, ebx = V, ecx = transparency; eax is an index for the tables, and at the end
;                     of each round it says where the row ends on the surface
;   without colors    esi and edi = to, ecx and edx = brightness, for the first and the second row; eax = where the row ends

	.686
	.mmx
	.model flat

	extern _g_place:dword         ; where the converters read and write (s_convert_place)

to	equ <_g_place[0]>              ; the first row
to_2	equ <_g_place[4]>            ; the second
from	equ <_g_place[8]>            ; brightness
from_2	equ <_g_place[12]>
from_u	equ <_g_place[16]>         ; U and V
from_v	equ <_g_place[20]>
alpha	equ <_g_place[24]>          ; transparency
alpha_2	equ <_g_place[28]>

	extern _g_difference_tables:dword        ; eight tables of 256 numbers (e_difference_table); the last four are for MMX

u_blue	equ <_g_difference_tables[4 * 1024]>     ; what U or V adds to a part of the pixel, the same number in both halves of an entry
v_green	equ <_g_difference_tables[5 * 1024]>
u_green	equ <_g_difference_tables[6 * 1024]>
v_red	equ <_g_difference_tables[7 * 1024]>

	extern _g_mmx_black:qword, _g_mmx_scale:qword, _g_mmx_top:qword

black	equ _g_mmx_black            ; four times 16, the darkest brightness
scale	equ _g_mmx_scale            ; four times 1.164 (255 / 219), with 14 bits after the point
top	equ _g_mmx_top                ; four times 7f00h: added and subtracted with saturation it limits to 0..255

count	equ [esp + 20]                    ; the parameter, in groups of four pixels, after the four registers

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

; Loads four pixels: their brightness, already as a level, to mm4, and what the colors add to blue, green and red to mm1, mm2, mm3;
; mm0 becomes 0. The level is (brightness - 16) * 1.164, or 0 for what is darker than 16: 254 for white, and more for what is
; brighter, which is limited only after the colors were added. The brightness is shifted by 2, because `scale` has 14 bits after
; the point and pmulhw drops 16. Two pixels share U and V. With `odd` the row begins with the second pixel of a pair, so the four
; pixels belong to three pairs.
load_4	macro odd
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
	if odd
	mov al, byte ptr [ebp]
	endif
	punpckldq mm2, mm6
	if odd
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
