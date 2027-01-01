; Intel's signal processing library: the tables of the Fourier transforms, and the recursion that cuts a long transform into blocks.
; A transform of order n has 2^n elements. fft_make_long_tables makes the factors of a long transform, the macro start_large runs
; one; both look in g_column_orders whether the vector is halved or taken as a matrix. The library's allocation of memory, ippsMalloc_8u,
; ippsMalloc_32u and ippsFree, is here too.
; The order tables say which elements change places. The twiddle factors are complex numbers of magnitude 1, which turn the elements when
; smaller transforms are joined.
;
; Output of Intel's C compiler, not of VC and not written by hand: every function aligns the stack to 16 through ebx (`mov ebx, esp; and
; esp, -16`) and reads its arguments there, even where it needs no alignment; arguments are pushed only for functions that take them off,
; for all others they are stored to the bottom of the frame; x*8 is three additions, x/2 rounded toward zero adds 80000000h with carry;
; negation is `xorps; subss`; and the filler in front of aligned labels has the forms of that compiler. So it is here as assembly with
; the compiler's own registers and slots.
;
; spec: the description of a transform. 8, 12: the forward, the inverse result is multiplied by the number at 16; 24: bytes needed for the
; buffer; 32: factors of the radix-4 passes for up to 1024 elements; 36: factors of the radix-2 steps above that; 52 and 64, one for each
; level of blocks: factors for the transforms of the columns, and between rows and columns.
; sine: table of the sines of k/2^sine_order turns, k = 0 .. a quarter (fft_make_sine_table); the other tables pick theirs from it.

	comment ~ for the checker: this file has the addresses of the functions
#include "ipps_lib.h"
	~

	.686
	.xmm
	.model flat
	option scoped

	extern _malloc:near
	extern _free:near
	extern _swap_order_complex:near
	extern _fft_radix4_forward:near
	extern _fft_radix4_inverse:near
	extern _scale_floats:near
	extern _fft_columns_to_rows:near
	extern _fft_rows_to_columns:near
	extern _fft_forward_join_halves:near
	extern _fft_inverse_join_halves:near
	extern _g_column_orders:dword	; by the order of a long transform, from 11 on: order of the transform of its columns; 0: none
first_long	equ 11	; the first order in g_column_orders
	extern _g_fft_two_pi:qword	; 2 * pi
	extern _g_minus_half:dword	; -0.5
	extern _g_fft_half:dword	; 0.5
	include ipps_filler.inc

; The frame: arguments at [ebx + 8] and on, locals at esp.
enter_frame macro bytes
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	push ebp
	sub esp, bytes
	endm

leave_frame macro bytes
	add esp, bytes
	pop ebp
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
	endm

; Loads one float with the other sign: x = 0 - y, so 0 stays +0.
load_negated macro x, y
	xorps x, x
	subss x, [y]
	endm

; Transforms one of the four rows in the buffer with the factors of this level. edi: elements in a row, esi: the spec.
transform_row macro row, transform
	mov eax, row
	mov ecx, level
	mov edx, [esi + ecx*4 + 52]
	mov [esp], eax
	xor eax, eax
	mov [esp + 4], edi
	mov [esp + 8], edx
	mov [esp + 12], eax
	mov [esp + 16], eax
	call transform
	endm

; Allocates the table for 2^order elements: 2^order/4 + 1 entries, or 1 for an order below 2. eax gets its address. Goes to no_memory if there
; is none, and to done for an order below 2; else ebp is 2^order/4.
allocate_order_table macro
	mov esi, order
	lea ecx, [esi - 2]
	mov ebp, 1
	mov eax, 1
	shl ebp, cl
	lea edx, [ebp + 1]
	cmp esi, 1
	cmovg eax, edx
	add eax, eax
	add eax, eax
	push eax
	call _ippsMalloc_32u@4
	test eax, eax
	je no_memory
	cmp esi, 2
	jl done
	endm

; Allocates 2^order/4 pairs of floats, at least 2. eax gets their address, ebp 2^order/4, esi 2^order. Goes to no_memory if there is none, and
; to in_groups for an order above 3.
allocate_quarter macro
	mov ecx, order
	mov esi, 1
	shl esi, cl
	mov ebp, esi
	sar ebp, 1
	shr ebp, 30
	add ebp, esi
	sar ebp, 2
	mov eax, 2
	cmp esi, 8
	cmovg eax, ebp
	add eax, eax
	add eax, eax
	add eax, eax
	push eax
	call _ippsMalloc_8u@4
	test eax, eax
	je no_memory
	cmp esi, 8
	jg in_groups
	endm

; Four pairs of a cosine and a negated sine become four cosines and four negated sines, in the same place. pairs: the register that points at
; them, and moves on; t is lost. esi counts them, and the flags compare it with count.
regroup_four_pairs macro pairs, t, count
	mov eax, [pairs + 4]
	mov edx, [pairs + 12]
	mov ecx, [pairs + 20]
	mov t, [pairs + 8]
	add esi, 4
	mov [pairs + 4], t
	mov t, [pairs + 16]
	mov [pairs + 8], t
	mov t, [pairs + 24]
	mov [pairs + 12], t
	mov t, count
	mov [pairs + 16], eax
	mov [pairs + 20], edx
	mov [pairs + 24], ecx
	add pairs, 32
	cmp esi, t
	endm

k_alignment equ 32			; the memory that is given out lies at multiples of this
k_pointer_size equ 4			; in front of it the address that malloc gave, for ippsFree

; Makes a function that allocates memory. bytes: the size of `count` elements, from eax, which holds count.
; kind *__stdcall name(int count)
allocate_elements macro name, bytes
	public name
name	proc near
count	textequ <[ebx + 8]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 16
	mov eax, count
	test eax, eax
	jle nothing
	lea eax, [bytes + k_alignment + k_pointer_size]
	mov [esp], eax
	call _malloc
	test eax, eax
	je nothing
	lea edx, [eax + k_alignment + k_pointer_size - 1]
	and edx, -k_alignment
	mov [edx - k_pointer_size], eax
	mov eax, edx
	mov esp, ebx
	pop ebx
	ret 4
nothing:
	xor eax, eax
	mov esp, ebx
	pop ebx
	ret 4
name	endp
	endm

; Makes a function that transforms both halves of the vector, by itself down to 1024 elements, and then joins them by a radix-2 step.
; void name(spec *spec, float *vector, int count, const float *factors, float *buffer, int interleaved)
; scaled: the offset in the spec that says whether the result of this direction is multiplied by a number (at offset 16). count: 2048 or a
; larger power of two. interleaved 1: the result is in pairs, otherwise in groups of 4 real and 4 imaginary parts
blocks_l2	macro name, radix4, step_r2, scaled
	public name
name	proc near
spec	textequ <[ebx + 8]>
vector	textequ <[ebx + 12]>
count	textequ <[ebx + 16]>
factors	textequ <[ebx + 20]>
buffer	textequ <[ebx + 24]>
interleaved	textequ <[ebx + 28]>
second	textequ <[esp + 36]>	;; the second half, or the factors of the next level
	enter_frame 52
	mov edi, spec
	mov esi, vector
	mov ebp, count
	sar ebp, 1
	cmp ebp, 400h
	jne divide
	mov [esp], esi                    ;; The halves now fit the radix-4 routine. Scale each one if requested.
	mov eax, [edi + 32]
	mov edx, buffer
	mov [esp + 4], ebp
	mov [esp + 8], eax
	mov [esp + 12], edx
	mov dword ptr [esp + 16], 0
	call radix4
	mov eax, [edi + scaled]
	test eax, eax
	je second_half
	mov eax, [edi + 16]
	mov edx, count
	mov [esp], eax
	mov [esp + 4], esi
	mov [esp + 8], edx
	call _scale_floats
second_half:
	lea eax, [esi + ebp*8]
	mov edx, [edi + 32]
	mov ecx, buffer
	mov second, eax
	mov [esp], eax
	mov [esp + 4], ebp
	mov [esp + 8], edx
	mov [esp + 12], ecx
	mov dword ptr [esp + 16], 0
	call radix4
	mov eax, [edi + scaled]
	test eax, eax
	je join
	mov eax, [edi + 16]
	mov edx, second
	mov ecx, count
	mov [esp], eax
	mov [esp + 4], edx
	mov [esp + 8], ecx
	call _scale_floats
	jmp join
divide:                               ;; Larger halves go through the same split with the next set of factors.
	mov eax, count
	sar eax, 2
	mov edx, factors
	lea ecx, [edx + eax*8]
	mov eax, buffer
	mov second, ecx
	mov [esp], edi
	mov [esp + 4], esi
	mov [esp + 8], ebp
	mov [esp + 12], ecx
	mov [esp + 16], eax
	mov dword ptr [esp + 20], 0
	call name
	lea eax, [esi + ebp*8]
	mov edx, second
	mov ecx, buffer
	mov [esp], edi
	mov [esp + 4], eax
	mov [esp + 8], ebp
	mov [esp + 12], edx
	mov [esp + 16], ecx
	mov dword ptr [esp + 20], 0
	call name
join:                                 ;; Both paths join the transformed halves in the layout the caller requested.
	mov [esp], esi
	mov eax, count
	mov edx, factors
	mov [esp + 4], eax
	mov ecx, interleaved
	mov [esp + 8], edx
	mov [esp + 12], ecx
	call step_r2
	leave_frame 52
name	endp
	endm

; Makes the function that starts such a transform, by halves. The result is in pairs.
; void name(spec *spec, float *vector, int count, float *buffer)
start_l2	macro name, blocks
	public name
name	proc near
spec	textequ <[ebx + 8]>
vector	textequ <[ebx + 12]>
count	textequ <[ebx + 16]>
buffer	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push esi
	sub esp, 44
	mov esi, spec
	mov edx, vector
	mov ecx, count
	mov eax, buffer
	mov [esp], esi
	mov [esp + 4], edx
	mov [esp + 8], ecx
	mov edx, [esi + 36]
	mov [esp + 12], edx
	mov [esp + 16], eax
	mov dword ptr [esp + 20], 1
	call blocks
	add esp, 44
	pop esi
	mov esp, ebx
	pop ebx
	ret
name	endp
	endm

; Makes a function that transforms a vector seen as a matrix.
; void name(spec *spec, complex *vector, int order, int level, float *buffer)
; First come the transforms of its rows, one after the other, then those of its columns, four at a time in the buffer.
; row_count is the length of a column. The result is in pairs at level 0, in groups of 4 real and 4 imaginary parts below it.
blocks	macro name, radix4, blocks_l2_of, scaled, forward
	public name
name	proc near
spec	textequ <[ebx + 8]>
vector	textequ <[ebx + 12]>
order	textequ <[ebx + 16]>
level	textequ <[ebx + 20]>
buffer	textequ <[ebx + 24]>
row_count	textequ <[esp + 36]>
second_row	textequ <[esp + 40]>
column	textequ <[esp + 44]>
row_length	textequ <[esp + 48]>
third_row	textequ <[esp + 52]>
factor_bytes	textequ <[esp + 56]>
factors	textequ <[esp + 60]>
fourth_row	textequ <[esp + 64]>
interleaved	textequ <[esp + 72]>
	enter_frame 84
	mov ebp, vector
	mov eax, order
	mov edx, _g_column_orders[eax*4 - first_long*4]
	sub eax, edx
	mov esi, 1
	mov ecx, eax
	mov edi, 1
	shl esi, cl
	mov ecx, edx
	mov edx, ebp
	shl edi, cl
	xor ebp, ebp
	cmp eax, 10
	jg long_rows
	test edi, edi
	jle columns_now
	mov row_count, edi
	mov edi, edx
	fill 12
	;; rows of up to 1024 elements
loop_short:
	mov [esp], edi
	mov eax, spec
	mov ecx, [eax + 32]
	mov [esp + 4], esi
	mov eax, buffer
	mov [esp + 8], ecx
	mov [esp + 12], eax
	mov dword ptr [esp + 16], 0
	call radix4
	mov eax, spec
	mov ecx, [eax + scaled]
	test ecx, ecx
	je next_short
	mov eax, spec
	mov ecx, [eax + 16]
	lea eax, [esi + esi]
	mov [esp], ecx
	mov [esp + 4], edi
	mov [esp + 8], eax
	call _scale_floats
next_short:
	lea edi, [edi + esi*8]
	inc ebp
	mov eax, row_count
	cmp ebp, eax
	jl loop_short
	mov edi, eax
	jmp columns_now
long_rows:
	mov ecx, _g_column_orders[eax*4 - first_long*4]
	test ecx, ecx
	jne divide
	test edi, edi
	jle columns_now
	mov row_count, edi
	mov edi, edx
	fill 12
	;; longer rows, by radix-2 steps
loop_l2:
	mov eax, spec
	mov ecx, [eax + 36]
	mov [esp], eax
	mov eax, buffer
	mov [esp + 4], edi
	mov [esp + 8], esi
	mov [esp + 12], ecx
	mov [esp + 16], eax
	mov dword ptr [esp + 20], 0
	call blocks_l2_of
	lea edi, [edi + esi*8]
	inc ebp
	mov eax, row_count
	cmp ebp, eax
	jl loop_l2
	mov edi, eax
	jmp columns_now
divide:
	test edi, edi
	jle columns_now
	;; rows that are cut into blocks themselves; two slots of the loop below serve here: `column` holds level + 1, second_row the order of a row
	mov ecx, level
	lea ecx, [ecx + 1]
	mov column, ecx
	mov row_count, edi
	mov second_row, eax
	mov edi, edx
loop_level:
	mov eax, spec
	mov ecx, column
	mov [esp], eax
	mov eax, second_row
	mov [esp + 4], edi
	mov [esp + 8], eax
	mov [esp + 12], ecx
	mov eax, buffer
	mov [esp + 16], eax
	call name
	lea edi, [edi + esi*8]
	inc ebp
	mov eax, row_count
	cmp ebp, eax
	jl loop_level
	mov edi, eax
columns_now:                          ;; The rows are complete. Reserve one section of the buffer for each of four columns.
	mov ecx, spec
	mov ebp, level
	mov eax, [ecx + ebp*4 + 64]
	mov factors, eax
	mov edx, buffer
	lea ebp, [edx + edi*8]
	lea ecx, [ebp + edi*8]
	lea eax, [ecx + edi*8]
	xor edx, edx
	mov fourth_row, eax
	test esi, esi
	jle done
	mov third_row, ecx
	mov eax, level
	cmp eax, 0
	mov ecx, 0
	mov eax, 1
	cmove ecx, eax
	mov eax, edi
	shl eax, 5
	mov interleaved, ecx
	mov ecx, vector
	lea ecx, [ecx + edx*8]
	mov [esp + 68], ecx
	mov ecx, third_row
	mov factor_bytes, eax
	mov column, edx
	mov third_row, ecx
	mov second_row, ebp
	mov row_length, esi
	mov ebp, [esp + 68]
	mov esi, spec
	fill 9
	;; four columns at a time go through the buffer
loop_columns:
	mov [esp], ebp
	mov ecx, buffer
	mov edx, factors
	mov [esp + 4], ecx
	mov eax, row_length
	mov [esp + 8], edx
	mov dword ptr [esp + 12], forward
	mov [esp + 16], eax
	mov [esp + 20], edi
	call _fft_columns_to_rows         ;; Turn the columns into contiguous rows so the same transform can work on each one.
	transform_row buffer, radix4
	transform_row second_row, radix4
	transform_row third_row, radix4
	transform_row fourth_row, radix4
	mov [esp], ebp
	mov ecx, buffer
	mov edx, row_length
	mov [esp + 4], ecx
	mov eax, interleaved
	mov [esp + 8], edx
	mov [esp + 12], edi
	mov [esp + 16], eax
	call _fft_rows_to_columns         ;; Return all four results to their columns before reusing the buffer.
	mov ecx, factors
	add ebp, 32
	mov edx, column
	add ecx, factor_bytes
	add edx, 4
	mov eax, row_length
	mov factors, ecx
	cmp edx, eax
	mov column, edx
	jl loop_columns
done:
	leave_frame 84
name	endp
	endm

; Makes a function for a transform of order 11 and more, in place. The elements are in bit-reversed order at the beginning, in natural order
; at the end. The result is multiplied by the factor of the spec if its flag for the direction says so.
; void name(spec *spec, complex *vector, int order, float *buffer)
start_large	macro name, l2, blocks_of
	public name
name	proc near
spec	textequ <[ebx + 8]>
vector	textequ <[ebx + 12]>
order	textequ <[ebx + 16]>
buffer	textequ <[ebx + 20]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push edi
	push esi
	sub esp, 40
	mov esi, spec
	mov edi, vector
	mov ecx, order
	mov eax, buffer
	mov edx, _g_column_orders[ecx*4 - first_long*4]
	test edx, edx
	jne in_columns
	mov [esp], esi
	mov edx, 1
	mov [esp + 4], edi
	shl edx, cl
	mov [esp + 8], edx
	mov [esp + 12], eax
	call l2
	add esp, 40
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
in_columns:
	mov [esp], esi
	mov [esp + 4], edi
	mov [esp + 8], ecx
	mov dword ptr [esp + 12], 0
	mov [esp + 16], eax
	call blocks_of
	add esp, 40
	pop esi
	pop edi
	mov esp, ebx
	pop ebx
	ret
name	endp
	endm

_TEXT	segment para public 'CODE'

; Makes the table for swap_order_ and copy_order_ (fft_order.asm), with 2^(order - 2) entries and an end: pairs that change places, a 0,
; indexes that stay, a 0. Entries are four times an index below 2^(order - 2). For orders below 2 there is one entry without a value. As in the
; original fft_make_swap_table and fft_make_order_table take four times the memory that their tables need, because the count goes to
; ippsMalloc_32u times 4 already. Returns 0 if there is no memory.
;
; int *fft_make_swap_table(int order)
; @asm 0x35cdc4 intel
	public _fft_make_swap_table
_fft_make_swap_table	proc near
order	textequ <[ebx + 8]>
table	textequ <[esp + 4]>
entries	textequ <[esp + 8]>
last_single	textequ <[esp + 12]>
highest_bit	textequ <[esp + 16]>
	enter_frame 20
	allocate_order_table
	xor ecx, ecx
	mov edx, ebp
	sar edx, 1
	mov highest_bit, edx
	xor edx, edx
	lea esi, [ebp - 1]
	mov last_single, esi
	mov edi, 1
	cmp ebp, 1
	jle finish
	lea esi, [edi + edi]
	add esi, esi
	mov table, eax
	mov entries, ebp
	; ecx: the bits of index edi in reverse order, counted up from the highest bit
loop_index:
	mov eax, highest_bit
	cmp eax, ecx
	jg carried
	fill 12
loop_carry:
	sub ecx, eax
	sar eax, 1
	cmp eax, ecx
	jle loop_carry
carried:                              ; Record a swap only at the smaller index so each pair occurs once.
	add ecx, eax
	cmp edi, ecx
	jge not_less
	mov ebp, table
	lea eax, [ecx + ecx]
	add eax, eax
	mov [ebp + edx*4], esi
	mov [ebp + edx*4 + 4], eax
	add edx, 2
	jmp next_index
	fill 12
not_less:                             ; An index unchanged by reversal goes at the far end of the table.
	jne next_index
	mov ebp, last_single
	mov eax, table
	mov [eax + ebp*4], esi
	dec ebp
	mov last_single, ebp
next_index:
	add esi, 4
	inc edi
	mov eax, entries
	cmp edi, eax
	jl loop_index
	mov eax, table
	mov ebp, entries
finish:                               ; Mark the ends of the swaps and the single entries with zeros.
	xor ecx, ecx
	mov [eax + edx*4], ecx
	mov [eax + ebp*4], ecx
	leave_frame 20
done:
	leave_frame 20
no_memory:
	xor eax, eax
	leave_frame 20
_fft_make_swap_table	endp
	fill 2

; Makes the table for fft_radix4_.._to and fft_split_radix4_.._to: for each index below 2^(order - 2) twice the index with its bits reversed,
; then a 0. For orders below 2 there is one entry without a value. Returns 0 if there is no memory. Its memory is four times too large, as in
; fft_make_swap_table.
; int *fft_make_order_table(int order)
; @asm 0x35cec4 intel
	public _fft_make_order_table
_fft_make_order_table	proc near
order	textequ <[ebx + 8]>
entries	textequ <[esp + 4]>
	enter_frame 20
	allocate_order_table
	xor ecx, ecx
	mov edi, ebp
	sar edi, 1
	cmp ebp, 1
	jle finish
	lea edx, [eax + 4]
	lea esi, [eax + ebp*4]
	mov entries, ebp
loop_index:
	mov ebp, edi
	cmp edi, ecx
	jg carried
	fill 11
loop_carry:
	sub ecx, ebp
	sar ebp, 1
	cmp ebp, ecx
	jle loop_carry
carried:
	add ecx, ebp
	lea ebp, [ecx + ecx]
	mov [edx], ebp
	add edx, 4
	cmp edx, esi
	jl loop_index
	mov ebp, entries
finish:
	xor edx, edx
	mov [eax], edx
	mov [eax + ebp*4], edx
	leave_frame 20
done:
	leave_frame 20
no_memory:
	xor eax, eax
	leave_frame 20
_fft_make_order_table	endp
	fill 15

; Makes a table of the sines of k/2^order turns for a quarter of a turn, both ends included; the upper half by the cosine of the rest. Returns 0
; if there is no memory.
; float *fft_make_sine_table(int order)
; @asm 0x35cf74 intel
	public _fft_make_sine_table
_fft_make_sine_table	proc near
order	textequ <[ebx + 8]>
number	textequ <[esp + 8]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	push esi
	push ebp
	sub esp, 24
	mov ecx, order
	mov ebp, 1
	shl ebp, cl
	mov esi, ebp
	sar esi, 1
	shr esi, 30
	add esi, ebp
	sar esi, 2
	lea eax, [esi*4 + 4]
	push eax
	call _ippsMalloc_8u@4
	test eax, eax
	je near ptr no_memory
	fld _g_fft_two_pi
	xor edx, edx
	mov ecx, ebp
	mov number, ebp
	sar ecx, 2
	shr ecx, 29
	fild dword ptr number
	fdivp st(1), st
	add ebp, ecx
	sar ebp, 3
	test ebp, ebp
	jl upper_half
	jmp loop_sine
	fill 5
store_sine:
	fstp dword ptr [eax + edx*4 - 4]
loop_sine:                            ; Use the sine directly through the first eighth of a turn.
	mov number, edx
	fild dword ptr number
	fmul st, st(1)
	fsin
	inc edx
	cmp edx, ebp
	jle store_sine
	fstp dword ptr [eax + edx*4 - 4]
upper_half:                           ; Complete the quarter turn with the cosine of the distance from its end.
	inc ebp
	cmp ebp, esi
	jg no_upper_half
	jmp loop_cosine
store_cosine:
	fstp dword ptr [eax + ebp*4 - 4]
loop_cosine:
	mov edx, esi
	sub edx, ebp
	mov number, edx
	fild dword ptr number
	fmul st, st(1)
	fcos
	inc ebp
	cmp ebp, esi
	jle store_cosine
	fstp dword ptr [eax + ebp*4 - 4]
	fstp st(0)
	add esp, 24
	pop ebp
	pop esi
	mov esp, ebx
	pop ebx
	ret
no_memory:
	xor eax, eax
	add esp, 24
	pop ebp
	pop esi
	mov esp, ebx
	pop ebx
	ret
no_upper_half:
	fstp st(0)
	add esp, 24
	pop ebp
	pop esi
	mov esp, ebx
	pop ebx
	ret
_fft_make_sine_table	endp
	fill 2

; Makes the factors of the radix-2 steps for transforms of order 11 and more, the longest first: for each group of 4 four cosines, then four
; negated sines, over a quarter of a turn. Returns 0 if there is no memory.
; float *fft_make_joining_factors(int order, const float *sine, int sine_order)
; @asm 0x35d034 intel
	public _fft_make_joining_factors
_fft_make_joining_factors	proc near
order	textequ <[ebx + 8]>
sine	textequ <[ebx + 12]>
sine_order	textequ <[ebx + 16]>
table	textequ <[esp + 28]>
result	textequ <[esp + 36]>
current_order	textequ <[esp + 40]>
	enter_frame 52
	mov ebp, order
	mov edi, sine
	mov esi, sine_order
	mov eax, 1
	mov ecx, ebp
	shl eax, cl
	add eax, 80000000h
	adc eax, 80000000h
	sar eax, 1
	add eax, eax
	add eax, eax
	add eax, eax
	push eax
	call _ippsMalloc_8u@4
	test eax, eax
	je no_memory
	mov edx, eax
	cmp ebp, 10
	jle done
	mov table, edx
	mov current_order, ebp
	mov result, eax
loop_order:                           ; Work down from the longest transform to the last one that joins two halves.
	mov ebp, 1
	mov edx, current_order
	mov ecx, edx
	mov eax, 1
	shl ebp, cl
	mov ecx, sine_order
	sub ecx, edx
	mov edx, ebp
	shl eax, cl
	xor ecx, ecx
	sar edx, 1
	shr edx, 30
	add edx, ebp
	sar edx, 2
	test edx, edx
	jle regroup
	cmp edx, 4
	jl few
	lea ebp, [edx - 4]
	lea edi, [eax + eax]
	add edi, edi
	mov [esp + 24], ebp
	lea ebp, [eax + eax]
	add ebp, ebp
	neg ebp
	mov esi, sine
	add ebp, esi
	lea esi, [esi + eax*4]
	mov [esp + 16], esi
	lea esi, [eax + eax]
	add esi, esi
	add esi, esi
	neg esi
	add esi, sine
	mov [esp + 8], esi
	mov esi, sine
	lea esi, [esi + eax*8]
	mov [esp + 20], esi
	mov esi, edi
	imul esi, ecx
	mov [esp + 12], esi
	lea eax, [edi + eax*8]
	mov esi, sine
	mov [esp + 32], edi
	mov [esp + 44], eax
	mov [esp + 48], ebp
	mov ebp, table
	mov [esp + 4], edx
	mov edx, [esp + 12]
	fill 3
	; pairs (cos k, -sin k), three each time round the loop
loop_three:
	mov eax, [esp + 4]
	sub eax, ecx
	imul eax, [esp + 32]
	mov edi, [esi + eax]
	mov [ebp + ecx*8], edi
	mov edi, [esp + 48]
	load_negated xmm1, esi + edx
	movss [ebp + ecx*8 + 4], xmm1
	mov edi, [eax + edi]
	mov [ebp + ecx*8 + 8], edi
	mov edi, [esp + 16]
	load_negated xmm2, edx + edi
	movss [ebp + ecx*8 + 12], xmm2
	mov edi, [esp + 8]
	mov eax, [eax + edi]
	mov [ebp + ecx*8 + 16], eax
	mov eax, [esp + 20]
	load_negated xmm3, edx + eax
	movss [ebp + ecx*8 + 20], xmm3
	add ecx, 3
	mov eax, [esp + 24]
	add edx, [esp + 44]
	cmp ecx, eax
	jle loop_three
	mov table, ebp
	mov edi, [esp + 32]
	mov edx, [esp + 4]
rest:                                 ; Finish any angles left over from the groups of three.
	mov esi, edi
	imul esi, ecx
	mov eax, table
	mov [esp + 32], edi
	mov ebp, sine
	fill 11
loop_one:
	mov edi, edx
	sub edi, ecx
	imul edi, [esp + 32]
	mov edi, [ebp + edi]
	mov [eax + ecx*8], edi
	load_negated xmm0, ebp + esi
	movss [eax + ecx*8 + 4], xmm0
	inc ecx
	add esi, [esp + 32]
	cmp ecx, edx
	jl loop_one
regroup:                              ; Separate the cosines and negated sines in groups of four for the transform.
	xor esi, esi
	test edx, edx
	jle next_order
	mov [esp + 4], edx
	mov ebp, table
	fill 12
loop_group:
	regroup_four_pairs ebp, edi, [esp + 4]
	jl loop_group
	mov table, ebp
next_order:                           ; Each smaller order needs half as many angles.
	mov eax, current_order
	dec eax
	cmp eax, 10
	mov current_order, eax
	jg loop_order
	mov eax, result
done:
	leave_frame 52
few:
	add eax, eax
	lea edi, [eax + eax]
	jmp rest
no_memory:
	xor eax, eax
	leave_frame 52
_fft_make_joining_factors	endp
	fill 4

; Computes the forward FFT of bit-reversed inputs in 1024-point blocks and joins them in place.
; @asm 0x35d264 intel
	blocks_l2 _fft_forward_halves, _fft_radix4_forward, _fft_forward_join_halves, 8
	fill 14

; Computes the inverse FFT of bit-reversed inputs in 1024-point blocks and joins them in place.
; @asm 0x35d3a4 intel
	blocks_l2 _fft_inverse_halves, _fft_radix4_inverse, _fft_inverse_join_halves, 12
	fill 14

; Computes a forward FFT of at least 2048 bit-reversed inputs in place, scaling each block if requested.
; @asm 0x35d4e4 intel
	start_l2 _fft_forward_by_halves, _fft_forward_halves
	fill 15

; Computes a inverse FFT of at least 2048 bit-reversed inputs in place, scaling each block if requested.
; @asm 0x35d534 intel
	start_l2 _fft_inverse_by_halves, _fft_inverse_halves
	fill 15

; Makes the factors of a long transform and of all levels below it.
; int fft_make_matrix_factors(spec *spec, int order, const float *sine, int sine_order, int level)
; First the tables for the rows, which may be cut into rows and columns themselves; then the radix-4 factors for a column, whose length is
; row_count; then, for four columns at a time, the factors between rows and columns: each column in bit-reversed order, four real parts and
; four imaginary parts for each row. spec 24 becomes the largest buffer, in bytes, that four columns of any level need. Returns 0, or -9
; without memory
; @asm 0x35d584 intel
	public _fft_make_matrix_factors
_fft_make_matrix_factors	proc near
spec	textequ <[ebx + 8]>
order	textequ <[ebx + 12]>
sine	textequ <[ebx + 16]>
sine_order	textequ <[ebx + 20]>
level	textequ <[ebx + 24]>
whole	textequ <[esp + 36]>
row_length	textequ <[esp + 60]>
row_count	textequ <[esp + 64]>
block_bytes	textequ <[esp + 76]>
block	textequ <[esp + 80]>
bit_order	textequ <[esp + 84]>
factors	textequ <[esp + 92]>
step	textequ <[esp + 100]>
	enter_frame 74h
	mov esi, order
	mov edi, _g_column_orders[esi*4 - first_long*4]   ; The row length decides which tables to build first.
	sub esi, edi
	cmp esi, 10
	jle short_rows
	mov eax, _g_column_orders[esi*4 - first_long*4]
	test eax, eax
	jne next_level
	mov [esp], esi                    ; A long row without columns uses smaller transforms joined in pairs.
	mov eax, sine
	mov edx, sine_order
	mov [esp + 4], eax
	mov [esp + 8], edx
	call _fft_make_joining_factors
	mov edx, spec
	test eax, eax
	mov [edx + 36], eax
	je no_memory
	mov dword ptr [esp], 10
	mov eax, sine
	mov edx, sine_order
	mov [esp + 4], eax
	mov [esp + 8], edx
	call _fft_make_pass_factors
	mov edx, spec
	test eax, eax
	mov [edx + 32], eax
	je no_memory
	jmp this_level
next_level:                           ; A row with columns needs its own matrix tables before this level can use it.
	mov eax, spec
	mov edx, sine
	mov ebp, sine_order
	mov [esp], eax
	mov eax, level
	lea eax, [eax + 1]
	mov [esp + 4], esi
	mov [esp + 8], edx
	mov [esp + 12], ebp
	mov [esp + 16], eax
	call _fft_make_matrix_factors
	test eax, eax
	je this_level
	leave_frame 74h
short_rows:                           ; A short row needs only the radix-4 tables.
	mov [esp], esi
	mov eax, sine
	mov edx, sine_order
	mov [esp + 4], eax
	mov [esp + 8], edx
	call _fft_make_pass_factors
	mov edx, spec
	test eax, eax
	mov [edx + 32], eax
	je no_memory
this_level:                           ; All row sizes now need the factors for a transform down one column.
	mov [esp], edi
	mov eax, sine
	mov edx, sine_order
	mov [esp + 4], eax
	mov [esp + 8], edx
	call _fft_make_pass_factors
	mov ebp, level
	mov edx, spec
	test eax, eax
	mov [edx + ebp*4 + 52], eax
	je no_memory
	mov ebp, 1
	mov ecx, order
	mov eax, 1
	shl ebp, cl
	mov ecx, esi
	mov edx, 1
	shl eax, cl
	mov ecx, edi
	mov row_length, eax
	lea esi, [ebp + ebp]
	add esi, esi
	shl edx, cl
	add esi, esi
	mov row_count, edx
	push esi                          ; Keep the full set of factors in the description and use a temporary block for four columns.
	call _ippsMalloc_8u@4
	mov esi, eax
	test esi, esi
	je no_memory
	mov eax, level
	mov edx, spec
	mov [edx + eax*4 + 64], esi
	mov edx, row_count
	shl edx, 5
	mov block_bytes, edx
	push edx
	call _ippsMalloc_8u@4
	mov block, eax
	mov edx, eax
	test edx, edx
	je no_memory
	mov [esp], edi
	call _fft_make_swap_table
	mov bit_order, eax
	mov edx, eax
	test edx, edx
	je no_order
	mov edi, 1
	mov ecx, sine_order
	sub ecx, order
	shl edi, cl
	xor edx, edx
	mov ecx, row_length
	test ecx, ecx
	jle regroup
	mov ecx, row_count
	lea eax, [ecx + ecx]
	add eax, eax
	add eax, eax
	add edi, edi
	add edi, edi
	mov [esp + 48], eax
	lea eax, [ecx + ecx]
	lea ecx, [ecx + ecx*2]
	mov [esp + 44], eax
	mov [esp + 40], ecx
	mov ecx, ebp
	sar ecx, 1
	shr ecx, 30
	add ecx, ebp
	sar ecx, 2
	mov [esp + 68], ecx
	mov ecx, ebp
	add ecx, 80000000h
	adc ecx, 80000000h
	sar ecx, 1
	mov [esp + 52], ecx
	lea ecx, [ebp + ebp*2]
	mov eax, ecx
	sar eax, 1
	shr eax, 30
	add eax, ecx
	sar eax, 2
	mov [esp + 56], eax
	mov factors, esi
	mov step, edi
	mov whole, ebp
loop_four_columns:                    ; Work across the row in groups of four columns.
	xor esi, esi
	xor ebp, ebp
	mov [esp + 72], edx
loop_column_of_four:
	xor ecx, ecx
	mov eax, row_count
	test eax, eax
	jle no_columns
	mov eax, block
	lea edi, [ebp + eax]
	mov edx, [esp + 72]
	imul edx, ecx
	mov eax, esi
	imul eax, ecx
	mov [esp + 6ch], edi
	mov [esp + 88], ebp
	mov [esp + 96], esi
	fill 5
	; cosine and negated sine of the angle row * column, by its quadrant; [esp + 68], [esp + 52] and [esp + 56] are a quarter, a half and three
	; quarters of a circle
loop_row_of_column:
	lea ebp, [eax + edx]
	mov esi, [esp + 68]
	cmp ebp, esi
	mov [esp + 70h], ebp
	jge second_quadrant
	mov edi, esi
	mov esi, ebp
	sub edi, esi
	mov ebp, sine
	imul edi, step
	mov edi, [ebp + edi]
	mov ebp, [esp + 6ch]
	imul esi, step
	mov [ebp + ecx*8], edi
	xorps xmm0, xmm0
	mov edi, sine
	subss xmm0, [edi + esi]
	movss [ebp + ecx*8 + 4], xmm0
	jmp next_row
	fill 13
second_quadrant:
	mov esi, [esp + 52]
	cmp ebp, esi
	jge third_quadrant
	mov esi, ebp
	mov edi, sine
	sub esi, [esp + 68]
	neg ebp
	imul esi, step
	load_negated xmm0, edi + esi
	mov edi, [esp + 6ch]
	movss [edi + ecx*8], xmm0
	mov esi, sine
	add ebp, [esp + 52]
	imul ebp, step
	load_negated xmm1, esi + ebp
	movss [edi + ecx*8 + 4], xmm1
	jmp next_row
	fill 7
third_quadrant:
	lea ebp, [ecx + ecx]
	mov edi, [esp + 56]
	mov esi, [esp + 70h]
	mov [esp + 68h], ebp
	cmp esi, edi
	jge fourth_quadrant
	sub edi, esi
	mov ebp, sine
	imul edi, step
	load_negated xmm0, ebp + edi
	mov ebp, [esp + 68h]
	mov edi, [esp + 6ch]
	movss [edi + ebp*4], xmm0
	sub esi, [esp + 52]
	mov edi, sine
	imul esi, step
	mov esi, [edi + esi]
	mov edi, [esp + 6ch]
	mov [edi + ebp*4 + 4], esi
	jmp next_row
	fill 5
fourth_quadrant:
	mov ebp, esi
	mov esi, sine
	sub ebp, [esp + 56]
	imul ebp, step
	mov edi, [esi + ebp]
	mov esi, [esp + 68h]
	mov ebp, [esp + 6ch]
	mov [ebp + esi*4], edi
	mov ebp, [esp + 70h]
	neg ebp
	add ebp, whole
	mov esi, sine
	mov edi, [esp + 68h]
	imul ebp, step
	mov ebp, [esi + ebp]
	mov esi, [esp + 6ch]
	mov [esi + edi*4 + 4], ebp
next_row:
	add edx, [esp + 72]
	inc ecx
	mov ebp, row_count
	add eax, [esp + 96]
	cmp ecx, ebp
	jl loop_row_of_column
	mov edi, [esp + 6ch]
	mov ebp, [esp + 88]
	mov esi, [esp + 96]
reorder:                              ; Put each finished column in bit-reversed order before mixing it with its neighbors.
	mov [esp], edi
	mov edx, row_count
	mov eax, bit_order
	mov [esp + 4], edx
	mov [esp + 8], eax
	call _swap_order_complex
	add ebp, [esp + 48]
	inc esi
	cmp esi, 4
	jl loop_column_of_four
	mov edx, [esp + 72]
	xor ecx, ecx
	mov eax, row_count
	test eax, eax
	jle near ptr next_rows
	lea eax, [eax + ecx]
	mov ebp, [esp + 44]
	lea edi, [ebp + ecx]
	mov ebp, [esp + 40]
	lea ebp, [ebp + ecx]
	mov esi, block
	lea eax, [esi + eax*8]
	lea edi, [esi + edi*8]
	lea ebp, [esi + ebp*8]
	mov [esp + 72], edx
	mov edx, factors
	fill 1
	; the four rows of the block are woven
loop_weave:
	mov esi, block
	mov esi, [esi + ecx*8]
	mov [edx], esi
	mov esi, block
	mov esi, [esi + ecx*8 + 4]
	mov [edx + 4], esi
	mov esi, [eax]
	inc ecx
	mov [edx + 8], esi
	mov esi, [eax + 4]
	add eax, 8
	mov [edx + 12], esi
	mov esi, [edi]
	mov [edx + 16], esi
	mov esi, [edi + 4]
	add edi, 8
	mov [edx + 20], esi
	mov esi, [ebp]
	mov [edx + 24], esi
	mov esi, [ebp + 4]
	add ebp, 8
	mov [edx + 28], esi
	add edx, 32
	mov esi, row_count
	cmp ecx, esi
	jl loop_weave
	mov factors, edx
	mov edx, [esp + 72]
next_rows:
	add edx, 4
	mov eax, row_length
	cmp edx, eax
	jl loop_four_columns
	mov ebp, whole
regroup:                              ; Separate the real and imaginary parts of each group for the vector loads.
	mov edx, level
	mov eax, spec
	mov edi, [eax + edx*4 + 64]
	xor esi, esi
	test ebp, ebp
	jle finish
	mov whole, ebp
	fill 6
loop_group:
	regroup_four_pairs edi, ebp, whole
	jl loop_group
finish:                               ; Keep the largest work space needed at any level.
	mov eax, block_bytes
	mov edx, spec
	cmp eax, [edx + 24]
	jbe enough
	mov edx, spec
	mov [edx + 24], eax
enough:
	mov eax, block
	push eax
	call _ippsFree@4
	mov eax, bit_order
	push eax
	call _ippsFree@4
	xor eax, eax
	leave_frame 74h
no_columns:
	mov eax, block
	lea edi, [ebp + eax]
	jmp reorder
no_order:                             ; A failed swap table leaves the temporary block to free.
	mov eax, block
	push eax
	call _ippsFree@4
no_memory:
	mov eax, 0fffffff7h
	leave_frame 74h
_fft_make_matrix_factors	endp
	fill 7

; Makes the factors of a transform of order 11 and more; the caller makes the table that puts the elements in order.
; int fft_make_long_tables(spec *spec, int order, const float *sine, int sine_order)
; Returns 0, or -9 without memory
; @asm 0x35da74 intel
	public _fft_make_long_tables
_fft_make_long_tables	proc near
spec	textequ <[ebx + 8]>
order	textequ <[ebx + 12]>
sine	textequ <[ebx + 16]>
sine_order	textequ <[ebx + 20]>
	enter_frame 36
	mov edi, spec
	mov edx, order
	mov esi, sine
	mov ebp, sine_order
	mov eax, _g_column_orders[edx*4 - first_long*4]
	test eax, eax
	jne in_columns
	mov [esp], edx
	mov [esp + 4], esi
	mov [esp + 8], ebp
	call _fft_make_joining_factors
	mov [edi + 36], eax
	test eax, eax
	je no_memory
	mov dword ptr [esp], 10
	mov [esp + 4], esi
	mov [esp + 8], ebp
	call _fft_make_pass_factors
	mov [edi + 32], eax
	test eax, eax
	je no_memory
	xor eax, eax
	leave_frame 36
in_columns:
	mov [esp], edi
	mov [esp + 4], edx
	mov [esp + 8], esi
	mov [esp + 12], ebp
	mov dword ptr [esp + 16], 0
	call _fft_make_matrix_factors
	leave_frame 36
no_memory:
	mov eax, 0fffffff7h
	leave_frame 36
_fft_make_long_tables	endp
	fill 10

; Computes a forward FFT by rows, then transforms four columns at a time in the work buffer.
; @asm 0x35db14 intel
	blocks _fft_forward_matrix, _fft_radix4_forward, _fft_forward_halves, 8, 1
	fill 15

; Computes a forward FFT of bit-reversed inputs in place, using halves when the column order is zero and a matrix otherwise.
; @asm 0x35de04 intel
	start_large _fft_forward_long, _fft_forward_by_halves, _fft_forward_matrix
	fill 5

; Computes a inverse FFT by rows, then transforms four columns at a time in the work buffer.
; @asm 0x35de74 intel
	blocks _fft_inverse_matrix, _fft_radix4_inverse, _fft_inverse_halves, 12, 0
	fill 15

; Computes a inverse FFT of bit-reversed inputs in place, using halves when the column order is zero and a matrix otherwise.
; @asm 0x35e164 intel
	start_large _fft_inverse_long, _fft_inverse_by_halves, _fft_inverse_matrix
	fill 5

; Makes the factors of the radix-4 passes (include/ipps_fft.inc), the shortest pass first.
; float *fft_make_pass_factors(int order, const float *sine, int sine_order)
; The passes begin at order 4 or 5, as `order` is even or odd, and go up by 2. In a pass of n elements, element k of the third, the second
; and the fourth quarter is turned by k, 2k and 3k n-ths of a circle: for each group of four k the table has four cosines and four negated
; sines for each of these quarters, in this order. The angles are looked up by quadrant.
; Orders up to 3 need none and get memory without values. Returns 0 if there is no memory
; @asm 0x35e1d4 intel
	public _fft_make_pass_factors
_fft_make_pass_factors	proc near
order	textequ <[ebx + 8]>
sine	textequ <[ebx + 12]>
sine_order	textequ <[ebx + 16]>
quarter	textequ <[esp + 4]>
step	textequ <[esp + 68]>
group_offset	textequ <[esp + 68]>	; the same place, once `step` is not needed anymore: the group whose order changes, in bytes
result	textequ <[esp + 76]>
current_order	textequ <[esp + 80]>
	enter_frame 74h
	mov esi, order
	mov ebp, sine
	mov edi, 1
	mov ecx, esi
	mov eax, 1
	shl edi, cl
	cmp edi, 8
	cmovg eax, edi
	add eax, eax
	add eax, eax
	add eax, eax
	push eax
	call _ippsMalloc_8u@4
	test eax, eax
	je no_memory
	cmp edi, 8                        ; Short transforms return the allocation without filling it.
	jle done
	mov edx, eax
	mov edi, esi
	and edi, 1                        ; Start at the shortest pass of the same parity as the requested order.
	add edi, 4
	cmp edi, esi
	jg done
	mov current_order, edi
	mov result, eax
	; a pass of n elements: esi is n, ebp the places in the table of sines from one n-th of a circle to the next, step the same in bytes
loop_order:
	mov esi, 1
	mov ecx, current_order
	mov ebp, 1
	mov eax, sine_order
	shl esi, cl
	sub eax, ecx
	mov ecx, eax
	xor eax, eax
	shl ebp, cl
	mov edi, esi
	sar edi, 1
	shr edi, 30
	add edi, esi
	sar edi, 2
	mov quarter, edi
	test edi, edi
	jle no_angles
	lea ecx, [esi + esi*2]
	mov edi, ecx
	sar edi, 1
	shr edi, 30
	add edi, ecx
	sar edi, 2
	mov [esp + 84], edi
	lea edi, [ebp + ebp]
	add edi, edi
	mov step, edi
	add esi, 80000000h
	lea ecx, [ebp*8]
	adc esi, 80000000h
	sar esi, 1
	lea ecx, [ecx + ebp*4]
	mov [esp + 72], ecx
	mov ecx, eax
	shl ecx, 4
	lea ecx, [ecx + eax*8]
	imul edi, eax
	mov [esp + 28], ecx
	mov ecx, eax
	shl ecx, 4
	lea ecx, [ecx + eax*8]
	add ecx, edx
	mov [esp + 36], ecx
	lea ecx, [eax + eax]
	mov [esp + 40], edi
	lea edi, [eax + eax*2]
	neg edi
	mov [esp + 32], ecx
	lea ecx, [eax + eax]
	neg ecx
	add ecx, esi
	mov [esp + 48], ecx
	lea ecx, [eax + eax]
	neg ecx
	add ecx, quarter
	mov [esp + 64], ecx
	mov ecx, ebp
	imul ecx, eax
	add edi, [esp + 84]
	mov [esp + 52], edi
	lea edi, [eax + eax*2]
	neg edi
	add edi, esi
	mov [esp + 56], edi
	lea edi, [eax + eax*2]
	neg edi
	add edi, quarter
	mov [esp + 60], edi
	mov edi, [esp + 72]
	imul edi, eax
	mov [esp + 44], edi
	mov edi, sine
	lea ecx, [edi + ecx*8]
	mov [esp + 12], ecx
	mov ecx, [esp + 28]
	mov [esp + 24], esi
	mov [esp + 16], edx
	mov [esp + 20], ebp
	mov edx, [esp + 36]
	mov ebp, sine
	fill 1
	; eax is k; the pairs for k, 2k and 3k go to the third, the second and the fourth quarter. The table of sines ends at a quarter of a circle,
	; so the angle is looked up by its distance from a quarter, and beyond that from half or three quarters of a circle, in elements:
	; [esp + 64] and [esp + 48] are a quarter and a half less 2k, [esp + 60], [esp + 56] and [esp + 52] a quarter, a half and three quarters less 3k
loop_angle:                           ; Look up the angle, its double and its triple. The first stays in the first quadrant.
	mov esi, quarter
	sub esi, eax
	imul esi, step
	mov edi, [ebp + esi]
	mov esi, [esp + 16]
	mov [esi + ecx], edi
	mov esi, [esp + 40]
	mov edi, [esp + 32]
	load_negated xmm0, ebp + esi
	mov esi, [esp + 16]
	movss [esi + ecx + 4], xmm0
	mov esi, quarter
	cmp edi, esi
	jg double_second
	mov esi, [esp + 64]
	imul esi, step
	mov edi, [ebp + esi]
	mov esi, [esp + 12]
	mov [edx + 8], edi
	load_negated xmm0, esi
	movss [edx + 12], xmm0
	jmp triple
	fill 8
double_second:                        ; The double angle has passed a quarter turn. Its cosine changes sign.
	mov esi, [esp + 48]
	sub edi, quarter
	imul edi, step
	imul esi, step
	load_negated xmm1, ebp + edi
	movss [edx + 8], xmm1
	load_negated xmm0, ebp + esi
	movss [edx + 12], xmm0
triple:                               ; The triple angle can reach a third quadrant, so test both boundaries.
	lea edi, [eax + eax*2]
	mov esi, quarter
	cmp edi, esi
	mov [esp + 8], edi
	jg triple_second
	mov esi, [esp + 60]
	imul esi, step
	mov edi, [ebp + esi]
	mov esi, [esp + 44]
	mov [edx + 16], edi
	load_negated xmm0, ebp + esi
	movss [edx + 20], xmm0
	jmp next_angle
	fill 3
triple_second:
	mov esi, [esp + 24]
	cmp edi, esi
	jg triple_third
	mov esi, [esp + 56]
	imul esi, step
	sub edi, quarter
	imul edi, step
	load_negated xmm1, ebp + edi
	movss [edx + 16], xmm1
	load_negated xmm0, ebp + esi
	movss [edx + 20], xmm0
	jmp next_angle
	fill 10
triple_third:
	mov esi, [esp + 52]
	imul esi, step
	load_negated xmm0, ebp + esi
	movss [edx + 16], xmm0
	sub edi, [esp + 24]
	imul edi, step
	mov esi, [ebp + edi]
	mov [edx + 20], esi
next_angle:                           ; Advance all three angles together for the next element of the quarter.
	add ecx, 24
	add edx, 24
	mov esi, [esp + 40]
	add esi, step
	mov edi, [esp + 12]
	inc eax
	mov [esp + 40], esi
	mov esi, [esp + 20]
	lea esi, [edi + esi*8]
	add dword ptr [esp + 32], 2
	mov edi, [esp + 44]
	add dword ptr [esp + 48], -2
	add dword ptr [esp + 64], -2
	mov [esp + 12], esi
	mov esi, quarter
	add dword ptr [esp + 52], -3
	add dword ptr [esp + 56], -3
	add dword ptr [esp + 60], -3
	add edi, [esp + 72]
	mov [esp + 44], edi
	cmp eax, esi
	jl loop_angle
	mov edx, [esp + 16]
regroup:
	xor ecx, ecx
	mov eax, quarter
	test eax, eax
	jle next_order
	mov eax, ecx
	shl eax, 4
	lea eax, [eax + ecx*8]
	lea ebp, [ecx + ecx*2]
	lea ebp, [edx + ebp*8]
	mov [esp + 72], ebp
	mov [esp + 16], edx
	fill 11
	; four times three pairs (96 bytes) change their order: by quarter first, then real and imaginary parts
loop_group:
	mov group_offset, eax
	mov edi, [esp + 16]
	mov esi, [edi + eax]
	mov [esp + 64], ecx
	mov edx, [edi + eax + 4]
	mov ecx, [edi + eax + 28]
	mov [esp + 60], edx
	mov edx, [edi + eax + 8]
	mov ebp, [edi + eax + 52]
	mov [esp + 56], edx
	mov edx, [edi + eax + 12]
	mov [esp + 52], edx
	mov edx, [edi + eax + 16]
	mov [esp + 48], edx
	mov edx, [edi + eax + 20]
	mov [esp + 44], edx
	mov edx, [edi + eax + 24]
	mov [esp + 40], ecx
	mov ecx, [edi + eax + 32]
	mov [esp + 36], ecx
	mov ecx, [edi + eax + 36]
	mov [esp + 32], ecx
	mov ecx, [edi + eax + 40]
	mov [esp + 28], ecx
	mov ecx, [edi + eax + 44]
	mov [esp + 24], ecx
	mov ecx, [edi + eax + 48]
	mov [esp + 20], ebp
	mov ebp, [edi + eax + 56]
	mov [esp + 12], ebp
	mov ebp, [edi + eax + 60]
	mov [esp + 8], ebp
	mov ebp, [edi + eax + 64]
	mov [esp + 88], ebp
	mov ebp, [edi + eax + 68]
	mov [esp + 92], ebp
	mov ebp, [edi + eax + 72]
	mov [esp + 96], ebp
	mov ebp, [edi + eax + 76]
	mov [esp + 64h], ebp
	mov ebp, [edi + eax + 80]
	mov [esp + 68h], ebp
	mov ebp, [edi + eax + 84]
	mov [esp + 6ch], ebp
	mov ebp, [edi + eax + 88]
	mov eax, [edi + eax + 92]
	mov edi, [esp + 72]
	mov [edi], esi
	mov [edi + 4], edx
	mov edx, [esp + 96]
	mov [edi + 8], ecx
	mov ecx, [esp + 64]
	add ecx, 4
	mov [edi + 12], edx
	mov edx, [esp + 60]
	mov [edi + 16], edx
	mov edx, [esp + 40]
	mov [edi + 20], edx
	mov edx, [esp + 20]
	mov [edi + 24], edx
	mov edx, [esp + 64h]
	mov [edi + 28], edx
	mov edx, [esp + 56]
	mov [edi + 32], edx
	mov edx, [esp + 36]
	mov [edi + 36], edx
	mov edx, [esp + 12]
	mov [edi + 40], edx
	mov edx, [esp + 68h]
	mov [edi + 44], edx
	mov edx, [esp + 52]
	mov [edi + 48], edx
	mov edx, [esp + 32]
	mov [edi + 52], edx
	mov edx, [esp + 8]
	mov [edi + 56], edx
	mov edx, [esp + 6ch]
	mov [edi + 60], edx
	mov edx, [esp + 48]
	mov [edi + 64], edx
	mov edx, [esp + 28]
	mov [edi + 68], edx
	mov edx, [esp + 88]
	mov [edi + 72], edx
	mov edx, [esp + 44]
	mov [edi + 76], ebp
	mov [edi + 80], edx
	mov edx, [esp + 24]
	mov [edi + 84], edx
	mov edx, [esp + 92]
	mov [edi + 88], edx
	mov [edi + 92], eax
	mov eax, group_offset
	add eax, 96
	add edi, 96
	mov edx, quarter
	cmp ecx, edx
	mov [esp + 72], edi
	jl loop_group
	mov edx, [esp + 16]
next_order:                           ; Place the next pass after this one. Its transform is four times as long.
	mov eax, [esp + 84]
	lea edx, [edx + eax*8]
	mov ecx, current_order
	add ecx, 2
	mov ebp, order
	cmp ecx, ebp
	mov current_order, ecx
	jle loop_order
	mov eax, result
done:
	leave_frame 74h
no_angles:
	lea eax, [esi + esi*2]
	mov ecx, eax
	sar ecx, 1
	shr ecx, 30
	add ecx, eax
	sar ecx, 2
	mov [esp + 84], ecx
	jmp regroup
	fill 10
no_memory:
	xor eax, eax
	leave_frame 74h
_fft_make_pass_factors	endp
	fill 4

; Allocates memory at a multiple of 32; what malloc returned is in front of it. Returns 0 without memory or for a count below 1.
; byte *__stdcall ippsMalloc_8u(int count)
; @asm 0x35e6b4 intel
	allocate_elements _ippsMalloc_8u@4, eax
	fill 8

; Allocates memory for `count` elements of 4 bytes, as ippsMalloc_8u does for bytes. Returns 0 without memory or for a count below 1.
; dword *__stdcall ippsMalloc_32u(int count)
; @asm 0x35e6f4 intel
	allocate_elements _ippsMalloc_32u@4, eax*4
	fill 4

; Releases what ippsMalloc_.. has given; a null pointer is allowed.
; void __stdcall ippsFree(void *memory)
; @asm 0x35e734 intel
	public _ippsFree@4
_ippsFree@4	proc near
memory	textequ <[ebx + 8]>
	push ebx
	mov ebx, esp
	and esp, 0fffffff0h
	sub esp, 16
	mov eax, memory
	test eax, eax
	je done
	mov eax, [eax - 4]
	mov [esp], eax
	call _free
done:
	mov esp, ebx
	pop ebx
	ret 4
_ippsFree@4	endp
	fill 15

; Makes the factors for fft_recombine_real, which are halved: cos/2 and 1/2 - sin/2 of k/2^order turns, 2^order/4 of each.
; float *fft_make_real_factors(int order, const float *sine)
; Above order 3 they are in groups of 4 each, from k = 1 on. Returns 0 if there is no memory.
; Up to order 3 they are in pairs from k = 0 on, but nothing asks for these: ippsFFTInitAlloc_R_32f, the only caller, needs no factors there.
; loop_three needs at least four pairs. There are at most two for orders up to 3.
; @asm 0x35e764 intel
	public _fft_make_real_factors
_fft_make_real_factors	proc near
order	textequ <[ebx + 8]>
sine	textequ <[ebx + 12]>
	enter_frame 20
	allocate_quarter
	xor edi, edi
	test ebp, ebp
	jle done_1
	cmp ebp, 4
	jl few
	lea ecx, [ebp - 4]
	mov edx, sine
	lea esi, [edx + ebp*4]
	movss xmm1, _g_fft_half
	movss xmm0, _g_minus_half
	mov edx, edi
	neg edx
	mov [esp + 4], ebp
	mov ebp, sine
loop_three:                           ; Short orders skip this loop over triples of pairs. Longer orders go straight to in_groups.
	movss xmm2, [esi + edx*4]
	mulss xmm2, xmm1
	movss [eax + edi*8], xmm2
	movss xmm3, [ebp + edi*4]
	mulss xmm3, xmm0
	addss xmm3, xmm1
	movss [eax + edi*8 + 4], xmm3
	movss xmm4, [esi + edx*4 - 4]
	mulss xmm4, xmm1
	movss [eax + edi*8 + 8], xmm4
	movss xmm5, [ebp + edi*4 + 4]
	mulss xmm5, xmm0
	addss xmm5, xmm1
	movss [eax + edi*8 + 12], xmm5
	movss xmm6, [esi + edx*4 - 8]
	mulss xmm6, xmm1
	add edx, -3
	movss [eax + edi*8 + 16], xmm6
	movss xmm7, [ebp + edi*4 + 8]
	mulss xmm7, xmm0
	addss xmm7, xmm1
	movss [eax + edi*8 + 20], xmm7
	add edi, 3
	cmp edi, ecx
	jle loop_three
	mov ebp, [esp + 4]
rest:                                 ; Short orders arrive from few and take one angle at a time.
	movss xmm1, _g_fft_half
	movss xmm0, _g_minus_half
	mov edx, edi
	neg edx
	lea edx, [esi + edx*4]
	mov ecx, sine
loop_one:
	movss xmm2, [edx]
	mulss xmm2, xmm1
	add edx, -4
	movss [eax + edi*8], xmm2
	movss xmm3, [ecx + edi*4]
	mulss xmm3, xmm0
	addss xmm3, xmm1
	movss [eax + edi*8 + 4], xmm3
	inc edi
	cmp edi, ebp
	jl loop_one
done_1:
	leave_frame 20
in_groups:                            ; Longer transforms read four first components followed by four second components.
	xor edx, edx
	test ebp, ebp
	jle done_2
	mov ecx, sine
	lea esi, [ecx + ebp*4]
	movss xmm1, _g_fft_half
	movss xmm0, _g_minus_half
	lea edi, [edx + edx]
	add edi, edi
	neg edi
	mov ecx, sine
	fill 1
loop_group:                           ; Read back from a quarter turn for the cosines and forward for the sines.
	movss xmm2, [esi + edi - 4]
	mulss xmm2, xmm1
	movss [eax + edx*8], xmm2
	movss xmm2, [esi + edi - 8]
	mulss xmm2, xmm1
	movss [eax + edx*8 + 4], xmm2
	movss xmm7, [esi + edi - 12]
	mulss xmm7, xmm1
	movss [eax + edx*8 + 8], xmm7
	movss xmm6, [esi + edi - 16]
	mulss xmm6, xmm1
	movss [eax + edx*8 + 12], xmm6
	movss xmm5, [ecx + edx*4 + 4]
	mulss xmm5, xmm0
	addss xmm5, xmm1
	add edi, -16
	movss [eax + edx*8 + 16], xmm5
	movss xmm4, [ecx + edx*4 + 8]
	mulss xmm4, xmm0
	addss xmm4, xmm1
	movss [eax + edx*8 + 20], xmm4
	movss xmm3, [ecx + edx*4 + 12]
	mulss xmm3, xmm0
	addss xmm3, xmm1
	movss [eax + edx*8 + 24], xmm3
	movss xmm2, [ecx + edx*4 + 16]
	mulss xmm2, xmm0
	addss xmm2, xmm1
	movss [eax + edx*8 + 28], xmm2
	add edx, 4
	cmp edx, ebp
	jl loop_group
done_2:
	leave_frame 20
few:
	mov edx, sine
	lea esi, [edx + ebp*4]
	jmp rest
no_memory:
	xor eax, eax
	leave_frame 20
_fft_make_real_factors	endp
	fill 2

; Makes the factors for fft_recombine_real_to: cos and -sin of k/2^order turns, not halved, in the order of fft_make_real_factors.
; float *fft_make_spectrum_factors(int order, const float *sine)
; Returns 0 if there is no memory. The way for orders up to 3, with loop_three, is never used here either
; @asm 0x35e994 intel
	public _fft_make_spectrum_factors
_fft_make_spectrum_factors	proc near
order	textequ <[ebx + 8]>
sine	textequ <[ebx + 12]>
	enter_frame 20
	allocate_quarter
	xor esi, esi
	test ebp, ebp
	jle done_1
	cmp ebp, 4
	jl few
	lea edi, [ebp - 4]
	mov edx, sine
	lea ecx, [edx + ebp*4]
	mov edx, esi
	neg edx
	mov [esp + 8], edi
	mov [esp + 4], ebp
	mov ebp, sine
	fill 11
loop_three:                           ; Only the paired layout has this loop, and it has too few angles to enter it.
	mov edi, [ecx + edx*4]
	mov [eax + esi*8], edi
	load_negated xmm0, ebp + esi*4
	movss [eax + esi*8 + 4], xmm0
	mov edi, [ecx + edx*4 - 4]
	mov [eax + esi*8 + 8], edi
	load_negated xmm1, ebp + esi*4 + 4
	movss [eax + esi*8 + 12], xmm1
	mov edi, [ecx + edx*4 - 8]
	add edx, -3
	mov [eax + esi*8 + 16], edi
	mov edi, [esp + 8]
	load_negated xmm2, ebp + esi*4 + 8
	movss [eax + esi*8 + 20], xmm2
	add esi, 3
	cmp esi, edi
	jle loop_three
	mov ebp, [esp + 4]
rest:                                 ; Short orders arrive from few and store a cosine and a negated sine together.
	mov edx, esi
	neg edx
	lea edx, [ecx + edx*4]
	mov edi, sine
	fill 1
loop_one:
	mov ecx, [edx]
	add edx, -4
	mov [eax + esi*8], ecx
	load_negated xmm0, edi + esi*4
	movss [eax + esi*8 + 4], xmm0
	inc esi
	cmp esi, ebp
	jl loop_one
done_1:
	leave_frame 20
in_groups:                            ; Longer transforms skip pairs and start one angle past zero.
	xor edi, edi
	test ebp, ebp
	jle near ptr done_2
	mov edx, sine
	lea esi, [edx + ebp*4]
	lea ecx, [edi + edi]
	add ecx, ecx
	neg ecx
	mov edx, sine
	mov [esp + 4], ebp
loop_group:                           ; Store four cosines together, then their four negated sines.
	mov ebp, [esi + ecx - 4]
	mov [eax + edi*8], ebp
	mov ebp, [esi + ecx - 8]
	mov [eax + edi*8 + 4], ebp
	mov ebp, [esi + ecx - 12]
	mov [eax + edi*8 + 8], ebp
	mov ebp, [esi + ecx - 16]
	add ecx, -16
	mov [eax + edi*8 + 12], ebp
	mov ebp, [esp + 4]
	load_negated xmm4, edx + edi*4 + 4
	movss [eax + edi*8 + 16], xmm4
	load_negated xmm2, edx + edi*4 + 8
	movss [eax + edi*8 + 20], xmm2
	load_negated xmm1, edx + edi*4 + 12
	movss [eax + edi*8 + 24], xmm1
	load_negated xmm0, edx + edi*4 + 16
	movss [eax + edi*8 + 28], xmm0
	add edi, 4
	cmp edi, ebp
	jl loop_group
done_2:
	leave_frame 20
few:
	mov edx, sine
	lea ecx, [edx + ebp*4]
	jmp rest
no_memory:
	xor eax, eax
	leave_frame 20
_fft_make_spectrum_factors	endp

_TEXT	ends
	end
