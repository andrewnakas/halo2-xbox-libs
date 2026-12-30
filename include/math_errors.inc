; Numbers that the hand-written mathematical functions share (src/libcmt/math_*.asm). crt_math.h has most of them for C++, and explains the words:
; the unit, the control word and the status word, NaN, domain error.

; the control word of the unit
CONTROL_USUAL	equ 27fh   ; what a program normally has: 53 bits, all exceptions masked
PRECISION_LOST	equ 20h   ; the exception "inexact", a result that was rounded: in the control word it is masked, in the status word it has happened

; parts of the high half of a double
EXPONENT_BITS	equ 7ff00000h   ; all set: infinite or a NaN; none set: 0 or a denormal number
FRACTION_BITS	equ 0fffffh
HIGH_HALF_OF_1	equ 3ff00000h   ; that of 1.0
SIGN_BIT	equ 80000000h

; kinds of error, those of math.h and two more
ERROR_DOMAIN	equ 1
ERROR_DIVISION	equ 2   ; the result is infinite at this very argument, as in a division by zero
ERROR_OVERFLOW	equ 3
ERROR_UNDERFLOW	equ 4
ERROR_NOT_A_NUMBER	equ 7   ; the argument was a quiet NaN; pow says so of a signaling one, see math_pow.asm
ERROR_INEXACT	equ 8   ; the result had to be rounded

; numbers of the functions
OPERATION_SQRT	equ 5
OPERATION_ACOS	equ 0dh
OPERATION_ASIN	equ 0eh
OPERATION_POW	equ 1dh

; is a number a whole one? (_integer_kind_.. in crt_math.h)
INTEGER_NONE	equ 0
INTEGER_ODD	equ 1
INTEGER_EVEN	equ 2

RESULT_AND_STATE	equ 74h   ; room on the stack for a result, a double, and after it the state of the unit, 108 bytes from fnsave
