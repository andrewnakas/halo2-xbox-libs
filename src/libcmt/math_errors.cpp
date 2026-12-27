// Errors of the mathematical functions; crt_math.h tells how they are reported. Begin with _except1, for functions in C++, and
// _87except, for those in assembly.
// @flags /O1
#include "crt_lib.h"
#include "crt_math.h"
#include <errno.h>
#include <fpieee.h>

struct s_function_name { int code; char *name; };

extern "C"
{
	extern const s_function_name g_function_names[OPERATION_NAMES];

	void __cdecl _raise_exc(_FPIEEE_RECORD *, unsigned int *control, unsigned int flags, unsigned int operation,
		const double *argument, double *result);
	int __cdecl _handle_exc(unsigned int flags, double *result, unsigned int control);
	void __cdecl _set_errno(int kind);
	int __cdecl _errcode(unsigned int flags);
	double __cdecl _umatherr(int kind, int operation, double first, double second, double result, unsigned int control);
}

enum                              // exceptions of the system, with their public names
{
	STATUS_FLOAT_DIVIDE_BY_ZERO = 0xc000008e,
	STATUS_FLOAT_INEXACT_RESULT = 0xc000008f,
	STATUS_FLOAT_INVALID_OPERATION = 0xc0000090,
	STATUS_FLOAT_OVERFLOW = 0xc0000091,
	STATUS_FLOAT_UNDERFLOW = 0xc0000093
};

enum                              // exponents of a double, for a fraction of 0.5 or more and less than 1
{
	SMALLEST_NORMAL_EXPONENT = -1021,
	SMALLEST_EXPONENT = -1074,    // below it nothing is left
	EXCEPTION_SCALE = 1536        // a result that is too small comes with its exponent raised by this
};

// The name of a function, 0 if the table has none.
__forceinline char *function_name(int operation)
{
	for (int i = 0; i < OPERATION_NAMES; i++)
		if (g_function_names[i].code == operation)
			return g_function_names[i].name;
	return 0;
}

#pragma auto_inline(off)

// Raises an exception of the system for a floating point error (FAULT_ in `flags`) of the mathematical function `operation`.
// At least one flag must be set, else the code of the exception is not known.
// The handler can change the result and the control word; both are taken back from the record.
// @retail 0x324411
extern "C" void __cdecl _raise_exc(_FPIEEE_RECORD *record, unsigned int *control, unsigned int flags,
	unsigned int operation, const double *argument, double *result)
{
	unsigned long code;
	unsigned int status;
	*(int *)&record->Cause = 0;
	*(int *)&record->Enable = 0;
	*(int *)&record->Status = 0;
	if (flags & FAULT_INEXACT)
	{
		record->Cause.Inexact = 1;
		code = STATUS_FLOAT_INEXACT_RESULT;
	}
	if (flags & FAULT_UNDERFLOW)
	{
		record->Cause.Underflow = 1;
		code = STATUS_FLOAT_UNDERFLOW;
	}
	if (flags & FAULT_OVERFLOW)
	{
		record->Cause.Overflow = 1;
		code = STATUS_FLOAT_OVERFLOW;
	}
	if (flags & FAULT_ZERO_DIVIDE)
	{
		record->Cause.ZeroDivide = 1;
		code = STATUS_FLOAT_DIVIDE_BY_ZERO;
	}
	if (flags & FAULT_INVALID)
	{
		record->Cause.InvalidOperation = 1;
		code = STATUS_FLOAT_INVALID_OPERATION;
	}
	record->Enable.InvalidOperation = (*control & X87_INVALID) ? 0 : 1;
	record->Enable.ZeroDivide = (*control & X87_ZERO_DIVIDE) ? 0 : 1;
	record->Enable.Overflow = (*control & X87_OVERFLOW) ? 0 : 1;
	record->Enable.Underflow = (*control & X87_UNDERFLOW) ? 0 : 1;
	record->Enable.Inexact = (*control & X87_INEXACT) ? 0 : 1;

	status = _statfp();
	if (status & X87_INVALID)
		record->Status.InvalidOperation = 1;
	if (status & X87_ZERO_DIVIDE)
		record->Status.ZeroDivide = 1;
	if (status & X87_OVERFLOW)
		record->Status.Overflow = 1;
	if (status & X87_UNDERFLOW)
		record->Status.Underflow = 1;
	if (status & X87_INEXACT)
		record->Status.Inexact = 1;

	switch (*control & X87_ROUNDING)
	{
	case X87_TOWARDS_ZERO: record->RoundingMode = _FpRoundChopped; break;
	case X87_UP: record->RoundingMode = _FpRoundPlusInfinity; break;
	case X87_DOWN: record->RoundingMode = _FpRoundMinusInfinity; break;
	case X87_NEAREST: record->RoundingMode = _FpRoundNearest; break;
	}
	switch (*control & X87_PRECISION)
	{
	case X87_64_BITS: record->Precision = _FpPrecisionFull; break;
	case X87_53_BITS: record->Precision = _FpPrecision53; break;
	case X87_24_BITS: record->Precision = _FpPrecision24; break;
	}
	record->Operation = operation;
	record->Operand1.OperandValid = 1;
	record->Operand1.Format = _FpFormatFp64;
	record->Operand1.Value.Fp64Value = *argument;
	record->Result.OperandValid = 1;
	record->Result.Format = _FpFormatFp64;
	record->Result.Value.Fp64Value = *result;
	_clrfp();
	RaiseException(code, 0, 1, (const unsigned long *)&record);

	// the handler may have changed the modes
	if (record->Enable.InvalidOperation)
		*control &= ~X87_INVALID;
	if (record->Enable.ZeroDivide)
		*control &= ~X87_ZERO_DIVIDE;
	if (record->Enable.Overflow)
		*control &= ~X87_OVERFLOW;
	if (record->Enable.Underflow)
		*control &= ~X87_UNDERFLOW;
	if (record->Enable.Inexact)
		*control &= ~X87_INEXACT;
	switch (record->RoundingMode)
	{
	case _FpRoundChopped: *control |= X87_TOWARDS_ZERO; break;
	case _FpRoundPlusInfinity: *control = (*control & ~X87_ROUNDING) | X87_UP; break;
	case _FpRoundMinusInfinity: *control = (*control & ~X87_ROUNDING) | X87_DOWN; break;
	case _FpRoundNearest: *control &= ~X87_ROUNDING; break;
	}
	switch (record->Precision)               // clears the rounding bits, not its own, as in the original
	{
	case _FpPrecision24: *control &= ~X87_ROUNDING; break;
	case _FpPrecision53: *control = (*control & ~X87_ROUNDING) | X87_53_BITS; break;
	case _FpPrecisionFull: *control = (*control & ~X87_ROUNDING) | X87_64_BITS; break;
	}
	*result = record->Result.Value.Fp64Value;
}

// The answer to errors that are masked in `control`: sets the status bits and replaces the result by the one that IEEE 754 asks
// for. Returns 1 if nothing is left to raise, else 0.
// @retail 0x3246b5
extern "C" int __cdecl _handle_exc(unsigned int flags, double *result, unsigned int control)
{
	unsigned int left = flags & FAULTS_OF_UNIT;
	if ((flags & FAULT_INVALID) && (control & X87_INVALID))
	{
		_set_statfp(X87_INVALID);
		left &= ~FAULT_INVALID;
	}
	else if ((flags & FAULT_ZERO_DIVIDE) && (control & X87_ZERO_DIVIDE))
	{
		_set_statfp(X87_ZERO_DIVIDE);
		left &= ~FAULT_ZERO_DIVIDE;
	}
	else if ((flags & FAULT_OVERFLOW) && (control & X87_OVERFLOW))
	{
		_set_statfp(X87_OVERFLOW);
		switch (control & X87_ROUNDING)
		{
		case X87_TOWARDS_ZERO: *result = *result > 0.0 ? g_largest_double : -g_largest_double; break;
		case X87_UP: *result = *result > 0.0 ? g_infinity : -g_largest_double; break;
		case X87_DOWN: *result = *result > 0.0 ? g_largest_double : -g_infinity; break;
		case X87_NEAREST: *result = *result > 0.0 ? g_infinity : -g_infinity; break;
		}
		left &= ~FAULT_OVERFLOW;
	}
	else if ((flags & FAULT_UNDERFLOW) && (control & X87_UNDERFLOW))
	{
		int inexact = 0;
		if (flags & FAULT_INEXACT)
			inexact = 1;
		if (*result != 0.0)
		{
			int unscaled, exponent, negative;
			u_double_parts x;
			x.value = _decomp(*result, &unscaled);
			exponent = unscaled - EXCEPTION_SCALE;
			if (exponent < SMALLEST_EXPONENT)
			{
				x.value *= 0.0;
				inexact = 1;
			}
			else
			{
				negative = x.value < 0.0;
				x.words[3] = (x.words[3] & 0xf) | 0x10;
				for (; exponent < SMALLEST_NORMAL_EXPONENT; exponent++)
				{
					if ((x.low & 1) && !inexact)
						inexact = 1;
					x.low >>= 1;
					if (x.high & 1)
						x.low |= 0x80000000;
					x.high >>= 1;
				}
				if (negative)
					x.value = -x.value;
			}
			*result = x.value;
		}
		else
			inexact = 1;
		if (inexact)
			_set_statfp(X87_UNDERFLOW);
		left &= ~FAULT_UNDERFLOW;
	}
	if ((flags & FAULT_INEXACT) && (control & X87_INEXACT))
	{
		_set_statfp(X87_INEXACT);
		left &= ~FAULT_INEXACT;
	}
	return left == 0;
}

// Sets errno for a kind of error of matherr: EDOM or ERANGE; the others leave it.
// @retail 0x3248a2
extern "C" void __cdecl _set_errno(int kind)
{
	switch (kind)
	{
	case _DOMAIN:
		*_errno() = EDOM;
		break;
	case _SING:
	case _OVERFLOW:
		*_errno() = ERANGE;
		break;
	}
}

// The kind of error for matherr (_DOMAIN, _SING, ...) that the flags stand for; 0: none.
// @retail 0x3248ca
extern "C" int __cdecl _errcode(unsigned int flags)
{
	int kind;
	if (flags & FAULT_PRECISION_LOST)
		kind = _TLOSS;
	else if (flags & FAULT_INVALID)
		kind = _DOMAIN;
	else if (flags & FAULT_ZERO_DIVIDE)
		kind = _SING;
	else if (flags & FAULT_OVERFLOW)
		kind = _OVERFLOW;
	else if (flags & FAULT_UNDERFLOW)
		kind = _UNDERFLOW;
	else
		kind = 0;
	return kind;
}

// Asks the program's matherr about an error, and sets errno if that does not settle it. Restores the control word. Returns the
// result, which matherr may have changed.
// @retail 0x3248f7
extern "C" double __cdecl _umatherr(int kind, int operation, double first, double second, double result,
	unsigned int control)
{
	struct _exception exception;
	if ((exception.name = function_name(operation)) != 0)
	{
		exception.type = kind;
		// as integers, so that a signalling NaN stays one
		*(__int64 *)&exception.arg1 = *(__int64 *)&first;
		*(__int64 *)&exception.arg2 = *(__int64 *)&second;
		*(__int64 *)&exception.retval = *(__int64 *)&result;
		_ctrlfp(control, X87_WHOLE_WORD);
		if (!_matherr(&exception))
			_set_errno(kind);
		return exception.retval;
	}
	_ctrlfp(control, X87_WHOLE_WORD);
	_set_errno(kind);
	return result;
}

// The argument is not a number: a domain error, with the argument as result. Restores the control word.
// @retail 0x324995
extern "C" double __cdecl _handle_qnan1(int operation, double x, unsigned int control)
{
	if (g_no_matherr == 0)
		return _umatherr(_DOMAIN, operation, x, 0.0, x, control);
	*_errno() = EDOM;
	_ctrlfp(control, X87_WHOLE_WORD);
	return x;
}

// The end of a function with one argument that has an error: raises the exception or corrects the result, then reports to
// matherr or errno. Restores the control word and returns the result.
// @retail 0x3249e8
extern "C" double __cdecl _except1(unsigned int flags, int operation, double x, double result, unsigned int control)
{
	_FPIEEE_RECORD record;
	int kind;
	if (!_handle_exc(flags, &result, control))
	{
		record.Operand2.OperandValid = 0;
		_raise_exc(&record, &control, flags, operation, &x, &result);
	}
	kind = _errcode(flags);
	if (g_no_matherr == 0 && kind != 0)
		return _umatherr(kind, operation, x, 0.0, result, control);
	_set_errno(kind);
	_ctrlfp(control, X87_WHOLE_WORD);
	return result;
}

// An error of a function that is written for the floating point unit, with kind, name, arguments and result in `error`: raises
// the exception or corrects the result, asks matherr, sets errno, restores the control word.
// @retail 0x3293f0
extern "C" void __cdecl _87except(int operation, struct _exception *error, unsigned short *control_word)
{
	unsigned int control = *control_word;
	_FPIEEE_RECORD record;
	int flags;
	switch (error->type)
	{
	case _DOMAIN:
	case _TLOSS:
		flags = FAULT_INVALID;
		break;
	case _SING:
		flags = FAULT_ZERO_DIVIDE;
		break;
	case _OVERFLOW:
		flags = FAULT_OVERFLOW | FAULT_INEXACT;
		break;
	case _UNDERFLOW:
		flags = FAULT_UNDERFLOW | FAULT_INEXACT;
		break;
	case ERROR_KIND_INEXACT:
		flags = FAULT_INEXACT;
		break;
	case ERROR_KIND_NOT_A_NUMBER:
		error->type = _DOMAIN;
	default:
		goto finish;
	}
	if (!_handle_exc(flags, &error->retval, control))
	{
		if (operation == OPERATION_ATAN2 || operation == OPERATION_FMOD || operation == OPERATION_POW)
		{
			record.Operand2.OperandValid = 1;
			record.Operand2.Format = _FpFormatFp64;
			record.Operand2.Value.Fp64Value = error->arg2;
		}
		else
			record.Operand2.OperandValid = 0;
		_raise_exc(&record, &control, flags, operation, &error->arg1, &error->retval);
	}
finish:
	_ctrlfp(control, X87_WHOLE_WORD);
	if (error->type == ERROR_KIND_INEXACT || g_no_matherr != 0 || !_matherr(error))
		_set_errno(error->type);
}
