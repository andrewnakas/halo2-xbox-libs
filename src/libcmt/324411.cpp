// C runtime: what the mathematical functions do after a floating point exception: they correct the result or raise the
// exception, call matherr and set errno.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>
#include <float.h>
#include <fpieee.h>
#include <math.h>

struct s_function_name { int code; char *name; };

extern "C"
{
	void __stdcall RaiseException(unsigned long, unsigned long, unsigned long, const unsigned long *);
	extern const s_function_name data_461fd0[0x1d];     // by operation code
	extern double data_4620b8;                          // infinity
	extern double data_4620c8;                          // the largest number
	extern int data_462770;                             // nobody replaced matherr
	int __cdecl function_333108(struct _exception *);   // matherr

	void __cdecl _raise_exc(_FPIEEE_RECORD *, unsigned int *control, unsigned int flags, unsigned int operation,
		const double *argument, double *result);
	int __cdecl _handle_exc(unsigned int flags, double *result, unsigned int control);
	void __cdecl _set_errno(int kind);
	int __cdecl _errcode(unsigned int flags);
	double __cdecl _umatherr(int kind, int operation, double first, double second, double result, unsigned int control);
	double __cdecl _set_exp(double, int exponent);
	double __cdecl _decomp(double, int *exponent);
	int __cdecl _statfp();
	int __cdecl _clrfp();
	int __cdecl _ctrlfp(unsigned int control, unsigned int mask);
	void __cdecl _set_statfp(unsigned int flags);
}

enum                                  // flags of an exception
{
	RAISED_OVERFLOW = 1,
	RAISED_UNDERFLOW = 2,
	RAISED_ZERO_DIVIDE = 4,
	RAISED_INVALID = 8,
	RAISED_INEXACT = 0x10
};

enum                                  // bits of the control word
{
	MASK_INVALID = 1,
	MASK_ZERO_DIVIDE = 4,
	MASK_OVERFLOW = 8,
	MASK_UNDERFLOW = 0x10,
	MASK_INEXACT = 0x20,
	PRECISION_BITS = 0x300,
	ROUNDING_BITS = 0xc00
};

union u_double_parts
{
	double value;
	struct { unsigned long low, high; };
	unsigned short words[4];
};

__forceinline char *function_name(int operation)
{
	for (int i = 0; i < 0x1d; i++)
		if (data_461fd0[i].code == operation)
			return data_461fd0[i].name;
	return 0;
}

#pragma auto_inline(off)

extern "C" void __cdecl _raise_exc(_FPIEEE_RECORD *record, unsigned int *control, unsigned int flags,
	unsigned int operation, const double *argument, double *result)
{
	unsigned long code;
	unsigned int status;
	*(int *)&record->Cause = 0;
	*(int *)&record->Enable = 0;
	*(int *)&record->Status = 0;
	if (flags & RAISED_INEXACT)
	{
		record->Cause.Inexact = 1;
		code = 0xc000008f;
	}
	if (flags & RAISED_UNDERFLOW)
	{
		record->Cause.Underflow = 1;
		code = 0xc0000093;
	}
	if (flags & RAISED_OVERFLOW)
	{
		record->Cause.Overflow = 1;
		code = 0xc0000091;
	}
	if (flags & RAISED_ZERO_DIVIDE)
	{
		record->Cause.ZeroDivide = 1;
		code = 0xc000008e;
	}
	if (flags & RAISED_INVALID)
	{
		record->Cause.InvalidOperation = 1;
		code = 0xc0000090;
	}
	record->Enable.InvalidOperation = (*control & MASK_INVALID) ? 0 : 1;
	record->Enable.ZeroDivide = (*control & MASK_ZERO_DIVIDE) ? 0 : 1;
	record->Enable.Overflow = (*control & MASK_OVERFLOW) ? 0 : 1;
	record->Enable.Underflow = (*control & MASK_UNDERFLOW) ? 0 : 1;
	record->Enable.Inexact = (*control & MASK_INEXACT) ? 0 : 1;

	status = _statfp();
	if (status & 1)
		record->Status.InvalidOperation = 1;
	if (status & 4)
		record->Status.ZeroDivide = 1;
	if (status & 8)
		record->Status.Overflow = 1;
	if (status & 0x10)
		record->Status.Underflow = 1;
	if (status & 0x20)
		record->Status.Inexact = 1;

	switch (*control & ROUNDING_BITS)
	{
	case 0xc00: record->RoundingMode = _FpRoundChopped; break;
	case 0x800: record->RoundingMode = _FpRoundPlusInfinity; break;
	case 0x400: record->RoundingMode = _FpRoundMinusInfinity; break;
	case 0: record->RoundingMode = _FpRoundNearest; break;
	}
	switch (*control & PRECISION_BITS)
	{
	case 0x300: record->Precision = _FpPrecisionFull; break;
	case 0x200: record->Precision = _FpPrecision53; break;
	case 0: record->Precision = _FpPrecision24; break;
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
		*control &= ~MASK_INVALID;
	if (record->Enable.ZeroDivide)
		*control &= ~MASK_ZERO_DIVIDE;
	if (record->Enable.Overflow)
		*control &= ~MASK_OVERFLOW;
	if (record->Enable.Underflow)
		*control &= ~MASK_UNDERFLOW;
	if (record->Enable.Inexact)
		*control &= ~MASK_INEXACT;
	switch (record->RoundingMode)
	{
	case _FpRoundChopped: *control |= 0xc00; break;
	case _FpRoundPlusInfinity: *control = (*control & ~ROUNDING_BITS) | 0x800; break;
	case _FpRoundMinusInfinity: *control = (*control & ~ROUNDING_BITS) | 0x400; break;
	case _FpRoundNearest: *control &= ~ROUNDING_BITS; break;
	}
	switch (record->Precision)               // clears the rounding bits, not its own
	{
	case _FpPrecision24: *control &= ~ROUNDING_BITS; break;
	case _FpPrecision53: *control = (*control & ~ROUNDING_BITS) | 0x200; break;
	case _FpPrecisionFull: *control = (*control & ~ROUNDING_BITS) | 0x300; break;
	}
	*result = record->Result.Value.Fp64Value;
}

// The answer to exceptions that are masked: sets the status bits and gives the result the standard asks for.
// Returns 1 when none is left.
extern "C" int __cdecl _handle_exc(unsigned int flags, double *result, unsigned int control)
{
	unsigned int left = flags & 0x1f;
	if ((flags & RAISED_INVALID) && (control & MASK_INVALID))
	{
		_set_statfp(1);
		left &= ~RAISED_INVALID;
	}
	else if ((flags & RAISED_ZERO_DIVIDE) && (control & MASK_ZERO_DIVIDE))
	{
		_set_statfp(4);
		left &= ~RAISED_ZERO_DIVIDE;
	}
	else if ((flags & RAISED_OVERFLOW) && (control & MASK_OVERFLOW))
	{
		_set_statfp(8);
		switch (control & ROUNDING_BITS)
		{
		case 0xc00: *result = *result > 0.0 ? data_4620c8 : -data_4620c8; break;
		case 0x800: *result = *result > 0.0 ? data_4620b8 : -data_4620c8; break;
		case 0x400: *result = *result > 0.0 ? data_4620c8 : -data_4620b8; break;
		case 0: *result = *result > 0.0 ? data_4620b8 : -data_4620b8; break;
		}
		left &= ~RAISED_OVERFLOW;
	}
	else if ((flags & RAISED_UNDERFLOW) && (control & MASK_UNDERFLOW))
	{
		int inexact = 0;
		if (flags & RAISED_INEXACT)
			inexact = 1;
		if (*result != 0.0)
		{
			int unscaled, exponent, negative;
			u_double_parts x;
			x.value = _decomp(*result, &unscaled);
			exponent = unscaled - 1536;
			if (exponent < -1074)
			{
				x.value *= 0.0;
				inexact = 1;
			}
			else
			{
				negative = x.value < 0.0;
				x.words[3] = (x.words[3] & 0xf) | 0x10;
				for (; exponent < -1021; exponent++)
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
			_set_statfp(0x10);
		left &= ~RAISED_UNDERFLOW;
	}
	if ((flags & RAISED_INEXACT) && (control & MASK_INEXACT))
	{
		_set_statfp(0x20);
		left &= ~RAISED_INEXACT;
	}
	return left == 0;
}

extern "C" void __cdecl _set_errno(int kind)
{
	switch (kind)
	{
	case _DOMAIN:
		*function_3250e5() = EDOM;
		break;
	case _SING:
	case _OVERFLOW:
		*function_3250e5() = ERANGE;
		break;
	}
}

extern "C" int __cdecl _errcode(unsigned int flags)
{
	int kind;
	if (flags & 0x20)
		kind = _TLOSS;
	else if (flags & RAISED_INVALID)
		kind = _DOMAIN;
	else if (flags & RAISED_ZERO_DIVIDE)
		kind = _SING;
	else if (flags & RAISED_OVERFLOW)
		kind = _OVERFLOW;
	else if (flags & RAISED_UNDERFLOW)
		kind = _UNDERFLOW;
	else
		kind = 0;
	return kind;
}

extern "C" double __cdecl _umatherr(int kind, int operation, double first, double second, double result,
	unsigned int control)
{
	struct _exception exception;
	if ((exception.name = function_name(operation)) != 0)
	{
		exception.type = kind;
		*(__int64 *)&exception.arg1 = *(__int64 *)&first;
		*(__int64 *)&exception.arg2 = *(__int64 *)&second;
		*(__int64 *)&exception.retval = *(__int64 *)&result;
		_ctrlfp(control, 0xffff);
		if (!function_333108(&exception))
			_set_errno(kind);
		return exception.retval;
	}
	_ctrlfp(control, 0xffff);
	_set_errno(kind);
	return result;
}

// the argument is not a number
extern "C" double __cdecl _handle_qnan1(int operation, double x, unsigned int control)
{
	if (data_462770 == 0)
		return _umatherr(_DOMAIN, operation, x, 0.0, x, control);
	*function_3250e5() = EDOM;
	_ctrlfp(control, 0xffff);
	return x;
}

// the end of a function with one argument that raised something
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
	if (data_462770 == 0 && kind != 0)
		return _umatherr(kind, operation, x, 0.0, result, control);
	_set_errno(kind);
	_ctrlfp(control, 0xffff);
	return result;
}

// ---- parts of a number

extern "C" double __cdecl _frnd(double x)
{
	double result;
	__asm
	{
		fld x
		frndint
		fstp result
	}
	return result;
}

extern "C" double __cdecl _set_exp(double x, int exponent)
{
	double result = x;
	((unsigned short *)&result)[3] = (((unsigned short *)&x)[3] & 0x800f) | ((exponent + 1022) << 4);
	return result;
}

// 1: infinity, 2: minus infinity, 3: a quiet NaN, 4: a signaling one, 0: a number
extern "C" int __cdecl _sptype(double x)
{
	if (((u_double_parts *)&x)->high == 0x7ff00000 && ((u_double_parts *)&x)->low == 0)
		return 1;
	if (((u_double_parts *)&x)->high == 0xfff00000 && ((u_double_parts *)&x)->low == 0)
		return 2;
	if ((((unsigned short *)&x)[3] & 0x7ff8) == 0x7ff8)
		return 3;
	if ((((unsigned short *)&x)[3] & 0x7ff8) == 0x7ff0
		&& ((((u_double_parts *)&x)->high & 0x7ffff) || ((u_double_parts *)&x)->low))
		return 4;
	return 0;
}

// splits x into a number of 0.5 or more, but less than 1, and an exponent of 2
extern "C" double __cdecl _decomp(double x, int *result)
{
	int exponent;
	double mantissa;
	if (x == 0.0)
	{
		mantissa = 0.0;
		exponent = 0;
	}
	else if ((((unsigned short *)&x)[3] & 0x7ff0) == 0
		&& ((((u_double_parts *)&x)->high & 0xfffff) || ((u_double_parts *)&x)->low))
	{
		int negative;
		exponent = -1021;
		negative = x < 0.0;
		while (!(((unsigned short *)&x)[3] & 0x10))
		{
			((u_double_parts *)&x)->high <<= 1;
			if (((u_double_parts *)&x)->low & 0x80000000)
				((u_double_parts *)&x)->high |= 1;
			((u_double_parts *)&x)->low <<= 1;
			exponent--;
		}
		((unsigned short *)&x)[3] &= ~0x10;
		if (negative)
			((unsigned short *)&x)[3] |= 0x8000;
		mantissa = _set_exp(x, 0);
	}
	else
	{
		mantissa = _set_exp(x, 0);
		exponent = ((((unsigned short *)&x)[3] >> 4) & 0x7ff) - 1022;
	}
	*result = exponent;
	return mantissa;
}
