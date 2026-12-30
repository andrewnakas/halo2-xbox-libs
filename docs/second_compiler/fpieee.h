// Stand-in for the compiler's own header: the record of a floating point exception.
#pragma once
typedef enum { _FpRoundNearest, _FpRoundMinusInfinity, _FpRoundPlusInfinity, _FpRoundChopped } _FPIEEE_ROUNDING_MODE;
typedef enum { _FpPrecisionFull, _FpPrecision53, _FpPrecision24 } _FPIEEE_PRECISION;
typedef enum { _FpFormatFp32, _FpFormatFp64 } _FPIEEE_FORMAT;
typedef struct { unsigned int Inexact : 1, Underflow : 1, Overflow : 1, ZeroDivide : 1, InvalidOperation : 1; } _FPIEEE_EXCEPTION_FLAGS;
typedef struct
{
	union { float Fp32Value; double Fp64Value; unsigned long words[5]; } Value;      // a number may have up to 80 bits
	unsigned int OperandValid : 1, Format : 4;
} _FPIEEE_VALUE;
typedef struct
{
	unsigned int RoundingMode : 2, Precision : 3, Operation : 12;
	_FPIEEE_EXCEPTION_FLAGS Cause, Enable, Status;
	_FPIEEE_VALUE Operand1, Operand2, Result;
} _FPIEEE_RECORD;
