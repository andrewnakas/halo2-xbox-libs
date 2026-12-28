; The frame in which the functions of the dispatcher work (math_dispatch.asm, math_finite.asm). __ctrandisp1 and its relatives in math_finite.asm
; open it; the code for each class of arguments uses it through ebp.

	include math_errors.inc

saved_control	textequ <word ptr [ebp - 0a4h]>   ; control word of the caller
saved_control_address	textequ <[ebp - 0a4h]>
control	textequ <word ptr [ebp - 0a2h]>   ; the one for the calculation
status	textequ <word ptr [ebp - 0a0h]>   ; status word
conditions	textequ <byte ptr [ebp - 9fh]>   ; its high half
number	textequ <tbyte ptr [ebp - 9eh]>   ; scratch
number_byte_7	textequ <byte ptr [ebp - 97h]>   ; QUIET is set: the number is a quiet NaN
function	textequ <dword ptr [ebp - 94h]>   ; description of the function
outcome	textequ <byte ptr [ebp - 90h]>   ; ERROR_, or 0: none, or TEST_

; the condition codes in `conditions`; after a comparison C0: smaller, C3: equal, both: cannot be compared
C0	equ 1
C2	equ 4
C3	equ 40h
QUIET	equ 40h

; the control word: nothing is an exception; rounding to the nearest number
CONTROL_64_BITS	equ 133fh
MASKS_LOW_BYTE	equ 3fh

; what `outcome` can be beside a kind of error (ERROR_)
TEST_LARGE	equ 0ffh   ; math_finish looks whether the result is too large for a double
TEST_SIZE	equ 0feh   ; ... or too small

NEGATIVE	equ 4   ; in cl and ch

; description of a function: length of the name, name, and
DESCRIPTION_ARGUMENTS	equ 0dh   ; number of arguments
DESCRIPTION_NUMBER	equ 0eh   ; number of the function (_operation_.. in crt_math.h)
DESCRIPTION_TABLE	equ 10h   ; jump table: for ordinary numbers, 0, NaN, infinite; with two arguments 4 times as many, the class of the first counts 4
