// The control word (rounding, precision, which exceptions are masked) and the status word (exceptions that have happened) of
// the floating point unit. Begin with _control87. The bits of float.h (_EM_, _RC_, _PC_) are not those of the unit (X87_). At
// the end stands the preparation of floating point at the start of the program.
// @flags /O1
#include "crt_format.h"
#include "crt_math.h"

extern "C"
{
	extern const unsigned char g_too_large_for_double[10];
	extern const unsigned char g_too_small_for_double[10];

	void __cdecl _cfltcvt();
	void __cdecl _cropzeros();
	void __cdecl _fassign();
	void __cdecl _forcdecpt();
	void __cdecl _positive();
}

// ---- in the bits of float.h

// The control word of the floating point unit in the bits of float.h (_EM_, _RC_, _PC_, _IC_).
// @retail 0x32116c
static unsigned int control_from_x87(unsigned short control)
{
	unsigned int result = 0;
	if (control & X87_INVALID) result |= _EM_INVALID;
	if (control & X87_ZERO_DIVIDE) result |= _EM_ZERODIVIDE;
	if (control & X87_OVERFLOW) result |= _EM_OVERFLOW;
	if (control & X87_UNDERFLOW) result |= _EM_UNDERFLOW;
	if (control & X87_INEXACT) result |= _EM_INEXACT;
	if (control & X87_DENORMAL) result |= _EM_DENORMAL;
	switch (control & X87_ROUNDING)
	{
	case X87_NEAREST: result |= _RC_NEAR; break;
	case X87_DOWN: result |= _RC_DOWN; break;
	case X87_UP: result |= _RC_UP; break;
	case X87_TOWARDS_ZERO: result |= _RC_CHOP; break;
	}
	switch (control & X87_PRECISION)
	{
	case X87_24_BITS: result |= _PC_24; break;
	case X87_53_BITS: result |= _PC_53; break;
	}
	if (control & X87_AFFINE) result |= _IC_AFFINE;
	return result;
}

// The bits of float.h as a control word.
// @retail 0x3211fe
static unsigned int control_to_x87(unsigned int control)
{
	unsigned int result = 0;
	if (control & _EM_INVALID) result |= X87_INVALID;
	if (control & _EM_ZERODIVIDE) result |= X87_ZERO_DIVIDE;
	if (control & _EM_OVERFLOW) result |= X87_OVERFLOW;
	if (control & _EM_UNDERFLOW) result |= X87_UNDERFLOW;
	if (control & _EM_INEXACT) result |= X87_INEXACT;
	if (control & _EM_DENORMAL) result |= X87_DENORMAL;
	switch (control & _MCW_RC)
	{
	case _RC_NEAR: result |= X87_NEAREST; break;
	case _RC_DOWN: result |= X87_DOWN; break;
	case _RC_UP: result |= X87_UP; break;
	case _RC_CHOP: result |= X87_TOWARDS_ZERO; break;
	}
	switch (control & _MCW_PC)
	{
	case _PC_64: result |= X87_64_BITS; break;
	case _PC_53: result |= X87_53_BITS; break;
	}
	if (control & _IC_AFFINE) result |= X87_AFFINE;
	return result;
}

// The exceptions in a status word in the bits of float.h (_SW_).
// @retail 0x32128c
unsigned int status_from_x87(unsigned short status)
{
	unsigned int result = 0;
	if (status & X87_INVALID) result |= _SW_INVALID;
	if (status & X87_ZERO_DIVIDE) result |= _SW_ZERODIVIDE;
	if (status & X87_OVERFLOW) result |= _SW_OVERFLOW;
	if (status & X87_UNDERFLOW) result |= _SW_UNDERFLOW;
	if (status & X87_INEXACT) result |= _SW_INEXACT;
	if (status & X87_DENORMAL) result |= _SW_DENORMAL;
	return result;
}

// Clears the exceptions of the floating point unit. Returns those that were set.
// @retail 0x3212c5
extern "C" unsigned int __cdecl _clearfp()
{
	unsigned short status;
	__asm
	{
		fnstsw status
		fnclex
	}
	return status_from_x87(status);
}

// Sets the bits of `mask` in the control word to those of `value`. Returns the new control word, in the bits of float.h.
// @retail 0x3212d6
extern "C" unsigned int __cdecl _control87(unsigned int value, unsigned int mask)
{
	unsigned int control, changed;
	unsigned int result;
	__asm fstcw word ptr control
	result = control_from_x87(control);
	result = (value & mask) | (result & ~mask);
	changed = control_to_x87(result);
	__asm fldcw word ptr changed
	return result;
}

// The same, but the exception for denormal numbers is never changed.
// @retail 0x321308
extern "C" unsigned int __cdecl _controlfp(unsigned int value, unsigned int mask)
{
	return _control87(value, mask & ~_EM_DENORMAL);
}

// ---- in the bits of the unit

// The status word of the floating point unit.
// @retail 0x324bd2
extern "C" int __cdecl _statfp()
{
	short status;
	__asm fstsw status
	return status;
}

// The status word; clears its exceptions.
// @retail 0x324bdd
extern "C" int __cdecl _clrfp()
{
	short status;
	__asm
	{
		fnstsw status
		fnclex
	}
	return status;
}

// Sets the bits of `mask` in the control word, in the unit's own form. Returns the old control word.
// @retail 0x324be9
extern "C" int __cdecl _ctrlfp(unsigned int control, unsigned int mask)
{
	unsigned int old, now;
	__asm fstcw word ptr old
	now = (control & mask) | (old & ~mask);
	__asm fldcw word ptr now
	return (short)old;
}

// Sets exceptions in the status word (X87_) by calculations that have them. For a masked exception nothing else happens.
// @retail 0x324c0d
extern "C" void __cdecl _set_statfp(unsigned int flags)
{
	int integer;
	double number;
	if (flags & X87_INVALID)
	{
		__asm
		{
			fld tbyte ptr g_too_large_for_double
			fistp integer
			fwait
		}
	}
	if (flags & X87_OVERFLOW)
	{
		__asm
		{
			fstsw ax
			fld tbyte ptr g_too_large_for_double
			fstp number
			fwait
			fstsw ax
		}
	}
	if (flags & X87_UNDERFLOW)
	{
		__asm
		{
			fld tbyte ptr g_too_small_for_double
			fstp number
			fwait
		}
	}
	if (flags & X87_ZERO_DIVIDE)
	{
		__asm
		{
			fldz
			fld1
			fdivrp st(1), st
			fstp st(0)
			fwait
		}
	}
	if (flags & X87_INEXACT)
	{
		__asm
		{
			fldpi
			fstp number
			fwait
		}
	}
}

// ---- the start of the program

// Sets the precision to 53 bits.
// @retail 0x324c63
extern "C" void __cdecl _setdefaultprecision()
{
	_controlfp(_PC_53, _MCW_PC);
}

// Sets the pointers through which printf and scanf reach the conversions of floating point numbers. A program that needs none
// links without them.
// @retail 0x322ac0
void install_float_conversions()
{
	void (__cdecl **functions)() = (void (__cdecl **)())&g_format_float;  // six pointers in a row
	functions[0] = _cfltcvt;
	functions[1] = _cropzeros;
	functions[2] = _fassign;
	functions[3] = _forcdecpt;
	functions[4] = _positive;
	functions[5] = _cfltcvt;
}

// Prepares floating point at the start of the program: the conversions, 53 bits of precision if wanted, no old exceptions.
// @retail 0x322af8
extern "C" void __cdecl _fpmath(int set_precision)
{
	install_float_conversions();
	if (set_precision)
		_setdefaultprecision();
	__asm fnclex
}
