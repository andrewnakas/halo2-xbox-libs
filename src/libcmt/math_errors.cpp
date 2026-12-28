// Errors of the mathematical functions; crt_math.h tells how they are reported. Begin with _except1, for functions in C++, and
// _87except, for those in assembly.
// @flags /O1
#include "crt_lib.h"
#include "crt_math.h"
#include <errno.h>
#include <fpieee.h>
#include "layout_checks.h"

struct s_function_name { int code; char *name; };
CHECK_SIZE(s_function_name, 0x8);

extern "C"
{
	extern const s_function_name g_function_names[k_operation_names];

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
	k_smallest_normal_exponent = -1021,
	k_smallest_exponent = -1074,    // below it nothing is left
	k_exception_scale = 1536        // a result that is too small comes with its exponent raised by this
};

// The name of a function, 0 if the table has none.
__forceinline char *function_name(int operation)
{
	for (int i = 0; i < k_operation_names; i++)
		if (g_function_names[i].code == operation)
			return g_function_names[i].name;
	return 0;
}

#pragma auto_inline(off)

// Raises an exception of the system for a floating point error (k_fault_.. in `flags`) of the mathematical function `operation`.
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
	if (flags & k_fault_inexact)
	{
		record->Cause.Inexact = 1;
		code = STATUS_FLOAT_INEXACT_RESULT;
	}
	if (flags & k_fault_underflow)
	{
		record->Cause.Underflow = 1;
		code = STATUS_FLOAT_UNDERFLOW;
	}
	if (flags & k_fault_overflow)
	{
		record->Cause.Overflow = 1;
		code = STATUS_FLOAT_OVERFLOW;
	}
	if (flags & k_fault_zero_divide)
	{
		record->Cause.ZeroDivide = 1;
		code = STATUS_FLOAT_DIVIDE_BY_ZERO;
	}
	if (flags & k_fault_invalid)
	{
		record->Cause.InvalidOperation = 1;
		code = STATUS_FLOAT_INVALID_OPERATION;
	}
	record->Enable.InvalidOperation = (*control & _x87_invalid) ? 0 : 1;
	record->Enable.ZeroDivide = (*control & _x87_zero_divide) ? 0 : 1;
	record->Enable.Overflow = (*control & _x87_overflow) ? 0 : 1;
	record->Enable.Underflow = (*control & _x87_underflow) ? 0 : 1;
	record->Enable.Inexact = (*control & _x87_inexact) ? 0 : 1;

	status = _statfp();
	if (status & _x87_invalid)
		record->Status.InvalidOperation = 1;
	if (status & _x87_zero_divide)
		record->Status.ZeroDivide = 1;
	if (status & _x87_overflow)
		record->Status.Overflow = 1;
	if (status & _x87_underflow)
		record->Status.Underflow = 1;
	if (status & _x87_inexact)
		record->Status.Inexact = 1;

	switch (*control & k_x87_rounding)
	{
	case k_x87_towards_zero: record->RoundingMode = _FpRoundChopped; break;
	case k_x87_up: record->RoundingMode = _FpRoundPlusInfinity; break;
	case k_x87_down: record->RoundingMode = _FpRoundMinusInfinity; break;
	case k_x87_nearest: record->RoundingMode = _FpRoundNearest; break;
	}
	switch (*control & k_x87_precision)
	{
	case k_x87_64_bits: record->Precision = _FpPrecisionFull; break;
	case k_x87_53_bits: record->Precision = _FpPrecision53; break;
	case k_x87_24_bits: record->Precision = _FpPrecision24; break;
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
		*control &= ~_x87_invalid;
	if (record->Enable.ZeroDivide)
		*control &= ~_x87_zero_divide;
	if (record->Enable.Overflow)
		*control &= ~_x87_overflow;
	if (record->Enable.Underflow)
		*control &= ~_x87_underflow;
	if (record->Enable.Inexact)
		*control &= ~_x87_inexact;
	switch (record->RoundingMode)
	{
	case _FpRoundChopped: *control |= k_x87_towards_zero; break;
	case _FpRoundPlusInfinity: *control = (*control & ~k_x87_rounding) | k_x87_up; break;
	case _FpRoundMinusInfinity: *control = (*control & ~k_x87_rounding) | k_x87_down; break;
	case _FpRoundNearest: *control &= ~k_x87_rounding; break;
	}
	switch (record->Precision)               // clears the rounding bits, not its own, as in the original
	{
	case _FpPrecision24: *control &= ~k_x87_rounding; break;
	case _FpPrecision53: *control = (*control & ~k_x87_rounding) | k_x87_53_bits; break;
	case _FpPrecisionFull: *control = (*control & ~k_x87_rounding) | k_x87_64_bits; break;
	}
	*result = record->Result.Value.Fp64Value;
}

// The answer to errors that are masked in `control`: sets the status bits and replaces the result by the one that IEEE 754 asks
// for. Returns 1 if nothing is left to raise, else 0.
// @retail 0x3246b5
extern "C" int __cdecl _handle_exc(unsigned int flags, double *result, unsigned int control)
{
	unsigned int left = flags & k_faults_of_unit;
	if ((flags & k_fault_invalid) && (control & _x87_invalid))
	{
		_set_statfp(_x87_invalid);
		left &= ~k_fault_invalid;
	}
	else if ((flags & k_fault_zero_divide) && (control & _x87_zero_divide))
	{
		_set_statfp(_x87_zero_divide);
		left &= ~k_fault_zero_divide;
	}
	else if ((flags & k_fault_overflow) && (control & _x87_overflow))
	{
		_set_statfp(_x87_overflow);
		switch (control & k_x87_rounding)
		{
		case k_x87_towards_zero: *result = *result > 0.0 ? g_largest_double : -g_largest_double; break;
		case k_x87_up: *result = *result > 0.0 ? g_infinity : -g_largest_double; break;
		case k_x87_down: *result = *result > 0.0 ? g_largest_double : -g_infinity; break;
		case k_x87_nearest: *result = *result > 0.0 ? g_infinity : -g_infinity; break;
		}
		left &= ~k_fault_overflow;
	}
	else if ((flags & k_fault_underflow) && (control & _x87_underflow))
	{
		int inexact = 0;
		if (flags & k_fault_inexact)
			inexact = 1;
		if (*result != 0.0)
		{
			int unscaled, exponent, negative;
			u_double_parts x;
			x.value = _decomp(*result, &unscaled);
			exponent = unscaled - k_exception_scale;
			if (exponent < k_smallest_exponent)
			{
				x.value *= 0.0;
				inexact = 1;
			}
			else
			{
				negative = x.value < 0.0;
				x.words[3] = (x.words[3] & 0xf) | 0x10;
				for (; exponent < k_smallest_normal_exponent; exponent++)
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
			_set_statfp(_x87_underflow);
		left &= ~k_fault_underflow;
	}
	if ((flags & k_fault_inexact) && (control & _x87_inexact))
	{
		_set_statfp(_x87_inexact);
		left &= ~k_fault_inexact;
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
	if (flags & k_fault_precision_lost)
		kind = _TLOSS;
	else if (flags & k_fault_invalid)
		kind = _DOMAIN;
	else if (flags & k_fault_zero_divide)
		kind = _SING;
	else if (flags & k_fault_overflow)
		kind = _OVERFLOW;
	else if (flags & k_fault_underflow)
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
		_ctrlfp(control, k_x87_whole_word);
		if (!_matherr(&exception))
			_set_errno(kind);
		return exception.retval;
	}
	_ctrlfp(control, k_x87_whole_word);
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
	_ctrlfp(control, k_x87_whole_word);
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
	_ctrlfp(control, k_x87_whole_word);
	return result;
}

// An error of a function that is written for the floating point unit, with kind, name, arguments and result in `error`: raises
// the exception or corrects the result, asks matherr, sets errno, restores the control word. An argument that is a quiet NaN
// raises nothing; it counts as a domain error for matherr and errno only.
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
		flags = k_fault_invalid;
		break;
	case _SING:
		flags = k_fault_zero_divide;
		break;
	case _OVERFLOW:
		flags = k_fault_overflow | k_fault_inexact;
		break;
	case _UNDERFLOW:
		flags = k_fault_underflow | k_fault_inexact;
		break;
	case _error_kind_inexact:
		flags = k_fault_inexact;
		break;
	case _error_kind_not_a_number:
		error->type = _DOMAIN;
	default:
		goto finish;
	}
	if (!_handle_exc(flags, &error->retval, control))
	{
		if (operation == _operation_atan2 || operation == _operation_fmod || operation == _operation_pow)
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
	_ctrlfp(control, k_x87_whole_word);
	if (error->type == _error_kind_inexact || g_no_matherr != 0 || !_matherr(error))
		_set_errno(error->type);
}
