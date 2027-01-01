// Errors of the mathematical functions; crt_math.h tells how they are reported. Begin at the end, with _except1, for functions in C++, and
// _87except, for those in assembly. Both try _handle_exc first, which deals with masked exceptions, and if one is left _raise_exc. Only for a
// quiet NaN _87except calls neither.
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
	// the names of the mathematical functions by their numbers (_operation_.. in crt_math.h)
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

// Returns the name of a mathematical function, or null if the table has none.
__forceinline char *function_name(int operation)
{
	for (int i = 0; i < k_operation_names; i++)
		if (g_function_names[i].code == operation)
			return g_function_names[i].name;
	return 0;
}

// Marks the exceptions that `flags` (k_fault_..) name in the record, and no others. Returns the code of the exception for the system: that of
// the last one below.
__forceinline unsigned long note_cause(_FPIEEE_RECORD *&record, unsigned int flags)
{
	unsigned long code;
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
	return code;
}

// Notes in the record what the unit says: which exceptions are not masked, which have happened so far, and the modes of rounding and
// precision.
__forceinline void note_unit_state(_FPIEEE_RECORD *&record, unsigned int *control)
{
	unsigned int status;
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
	case k_x87_toward_zero: record->RoundingMode = _FpRoundChopped; break;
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
}

// Takes over into *control what the handler has changed in the record: masks that it has taken off, and the modes of rounding and
// precision.
__forceinline void take_changes(_FPIEEE_RECORD *record, unsigned int *control)
{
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
	case _FpRoundChopped: *control |= k_x87_toward_zero; break;
	case _FpRoundPlusInfinity: *control = (*control & ~k_x87_rounding) | k_x87_up; break;
	case _FpRoundMinusInfinity: *control = (*control & ~k_x87_rounding) | k_x87_down; break;
	case _FpRoundNearest: *control &= ~k_x87_rounding; break;
	}
	// As in the original this clears the bits of the rounding just set, and not those of the precision: the rounding that the handler of
	// the exception has chosen is lost, and a lower precision does not arrive.
	switch (record->Precision)
	{
	case _FpPrecision24: *control &= ~k_x87_rounding; break;
	case _FpPrecision53: *control = (*control & ~k_x87_rounding) | k_x87_53_bits; break;
	case _FpPrecisionFull: *control = (*control & ~k_x87_rounding) | k_x87_64_bits; break;
	}
}

// Raises a system exception for a floating-point error in `operation`. Set at least one fault flag. The
// highest priority fault supplies the code. In descending order these are invalid operation, division by
// zero, overflow, underflow and an inexact result. The handler can replace *result and unmask exceptions.
// In take_changes the precision switch clears the rounding mode and can only set precision bits.
// @retail 0x324411
extern "C" void __cdecl _raise_exc(_FPIEEE_RECORD *record, unsigned int *control, unsigned int flags,
	unsigned int operation, const double *argument, double *result)
{
	unsigned long code = note_cause(record, flags);
	note_unit_state(record, control);
	// the function, its first argument and its result. The caller marks the second argument as valid only for two arguments.
	record->Operation = operation;
	record->Operand1.OperandValid = 1;
	record->Operand1.Format = _FpFormatFp64;
	record->Operand1.Value.Fp64Value = *argument;
	record->Result.OperandValid = 1;
	record->Result.Format = _FpFormatFp64;
	record->Result.Value.Fp64Value = *result;
	_clrfp();
	RaiseException(code, 0, 1, &record);
	take_changes(record, control);
	*result = record->Result.Value.Fp64Value;
}

// Deals with the exceptions that are raised in `flags` and masked in `control`: with the first of invalid operation, division by zero,
// overflow and underflow, and besides with an inexact result. Sets their bits in the status word, that of underflow only if the result is
// not exact, and stores in *result what the function returns then. For a result that is too large that is infinity or the largest double,
// as the rounding says; for one that is too small a denormal number or 0. As in the original the bits that a denormal number has no room
// for are cut off and not rounded. Such a result comes in with k_exception_scale added to its exponent, so that a double can hold it, or
// as 0. Returns 1 if nothing is left to raise, else 0.
// @retail 0x3246b5
extern "C" int __cdecl _handle_exc(unsigned int flags, double *result, unsigned int control)
{
	unsigned int left = flags & k_faults_of_unit;
	// Handle the first masked fault in priority order. Loss of precision gets a separate check below.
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
		// The rounding direction and sign decide between infinity and the largest finite magnitude.
		switch (control & k_x87_rounding)
		{
		case k_x87_toward_zero: *result = *result > 0.0 ? g_largest_double : -g_largest_double; break;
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
			int scaled_exponent, exponent, negative;
			u_double_parts x;
			// Undo the exception scaling before deciding whether any significant bits can survive.
			x.value = _decomp(*result, &scaled_exponent);
			exponent = scaled_exponent - k_exception_scale;
			if (exponent < k_underflow_exponent)
			{
				x.value *= 0.0;            // 0 with the sign of x
				inexact = 1;
			}
			else                          // shift the fraction down until the exponent is one that a double has
			{
				negative = x.value < 0.0;
				x.words[3] = (x.words[3] & k_double_top_fraction) | k_double_unstored;
				// Each bit shifted out can turn an exact result into an inexact one.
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
	// A masked precision fault can accompany any of the faults above.
	if ((flags & k_fault_inexact) && (control & _x87_inexact))
	{
		_set_statfp(_x87_inexact);
		left &= ~k_fault_inexact;
	}
	return left == 0;
}

// Sets errno for a kind of error (_DOMAIN, _SING, ...): EDOM for a domain error, ERANGE for an infinite or too large result. Any other
// leaves it as it is.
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

// Returns the first matching error in order of priority (_TLOSS,
// _DOMAIN, _SING, _OVERFLOW, _UNDERFLOW), or 0 if no fault matches.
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

// Restores the control word and asks matherr if the function has a name. If it has none or matherr returns 0, _set_errno
// handles domain errors, poles and overflows. Returns the result, which matherr may have changed.
// @retail 0x3248f7
extern "C" double __cdecl _umatherr(int kind, int operation, double first, double second, double result,
	unsigned int control)
{
	struct _exception exception;
	if ((exception.name = function_name(operation)) != 0)
	{
		exception.type = kind;
		// as integers, so that a signaling NaN stays one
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

// Reports that the argument is a quiet NaN: that is a domain error, but no exception. Restores the control word. Returns the argument, or
// what matherr has made of it.
// @retail 0x324995
extern "C" double __cdecl _handle_qnan1(int operation, double x, unsigned int control)
{
	if (g_no_matherr == 0)
		return _umatherr(_DOMAIN, operation, x, 0.0, x, control);
	*_errno() = EDOM;
	_ctrlfp(control, k_x87_whole_word);
	return x;
}

// Ends a function with one argument, x, that has met an error (k_fault_.. in `flags`): corrects the result or raises the exception, and
// tells matherr or sets errno. For a result that is only inexact it does neither of these two. Restores the control word and returns the
// result.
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

// Ends a function in assembly, with one argument or two, that has met an error, as _except1 does for one in C++. `error` has the kind of
// the error, the name, the arguments and the result, and gets the new result. *control_word is what the program had, and is only read: the
// unit gets it back, with the changes that the handler of an exception has made, if there was one. _error_kind_not_a_number is no
// exception; it becomes _DOMAIN in `error`, for matherr and errno.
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
		// falls through to the next case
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
