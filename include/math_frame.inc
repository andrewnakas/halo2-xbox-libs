; The stack frame of the mathematical functions that go through a dispatcher (math_dispatch.asm, math_finite.asm), and, at the end, the
; description of a function, by which the dispatcher knows it. __ctrandisp1 and its relatives in math_finite.asm open the frame. The
; dispatcher finds the class of each argument and jumps through the table in the description to the code for it, which uses the frame
; through ebp.

	include math_errors.inc

saved_control	textequ <word ptr [ebp - 0a4h]>   ; control word of the caller
saved_control_address	textequ <[ebp - 0a4h]>
control	textequ <word ptr [ebp - 0a2h]>   ; the one for the calculation
status	textequ <word ptr [ebp - 0a0h]>   ; status word
conditions	textequ <byte ptr [ebp - 9fh]>   ; its high half
number	textequ <tbyte ptr [ebp - 9eh]>   ; scratch
number_byte_7	textequ <byte ptr [ebp - 97h]>   ; QUIET is set: the number is a quiet NaN
function	textequ <dword ptr [ebp - 94h]>   ; description of the function
outcome	textequ <byte ptr [ebp - 90h]>   ; what _math_finish has to do: an error (ERROR_..), a test (TEST_..), or 0

; the condition codes in `conditions`; after a comparison C0: smaller, C3: equal, both: cannot be compared
C0	equ 1
C2	equ 4
C3	equ 40h
QUIET	equ 40h

; the control word for a calculation: 64 bits, rounding to the nearest number, all exceptions masked
CONTROL_64_BITS	equ 133fh
MASKS_LOW_BYTE	equ 3fh   ; its low byte

; what `outcome` can be beside an error
TEST_LARGE	equ 0ffh   ; _math_finish has to check whether the result is too large for a double
TEST_SIZE	equ 0feh   ; ... or too large or too small

NEGATIVE	equ 4   ; in cl and ch, the signs of the arguments

; The description of a function, in the data (_g_sinh_description, ...). Its first byte is the length of the name, then comes the name; at
; these offsets are
DESCRIPTION_ARGUMENTS	equ 0dh   ; the number of arguments, 1 or 2
DESCRIPTION_NUMBER	equ 0eh   ; the number of the function (_operation_.. in crt_math.h)
DESCRIPTION_TABLE	equ 10h   ; the jump table: addresses of the code for an ordinary number, 0, a NaN and an infinite number. With two
                                ; arguments there are four such groups, one for each class of the first, and in each the second counts
