// The control word and the status word of the floating point unit, which crt_math.h explains. Begin with _control87. The functions for the
// program use the bits of float.h (_EM_.., _RC_.., _PC_..), which are not those of the unit (_x87_.., k_x87_..); those for the library
// itself use the bits of the unit. At the end is the preparation of floating point at the start of the program.
// @flags /O1
#include "crt_format.h"
#include "crt_math.h"

extern "C"
{
	// two numbers with 80 bits, lowest byte first: the first is too large for the other formats, the second too small
	extern const unsigned char g_too_large_for_double[10];
	extern const unsigned char g_too_small_for_double[10];

	void __cdecl _cfltcvt();
	void __cdecl _cropzeros();
	void __cdecl _fassign();
	void __cdecl _forcdecpt();
	void __cdecl _positive();
}

// ---- in the bits of float.h

// Turns a control word of the unit into the bits of float.h.
// @retail 0x32116c
static unsigned int control_from_x87(unsigned short control)
{
	unsigned int result = 0;
	if (control & _x87_invalid) result |= _EM_INVALID;
	if (control & _x87_zero_divide) result |= _EM_ZERODIVIDE;
	if (control & _x87_overflow) result |= _EM_OVERFLOW;
	if (control & _x87_underflow) result |= _EM_UNDERFLOW;
	if (control & _x87_inexact) result |= _EM_INEXACT;
	if (control & _x87_denormal) result |= _EM_DENORMAL;
	switch (control & k_x87_rounding)
	{
	case k_x87_nearest: result |= _RC_NEAR; break;
	case k_x87_down: result |= _RC_DOWN; break;
	case k_x87_up: result |= _RC_UP; break;
	case k_x87_toward_zero: result |= _RC_CHOP; break;
	}
	switch (control & k_x87_precision)
	{
	case k_x87_24_bits: result |= _PC_24; break;
	case k_x87_53_bits: result |= _PC_53; break;
	}
	if (control & k_x87_affine) result |= _IC_AFFINE;
	return result;
}

// Turns the bits of float.h into a control word of the unit.
// @retail 0x3211fe
static unsigned int control_to_x87(unsigned int control)
{
	unsigned int result = 0;
	if (control & _EM_INVALID) result |= _x87_invalid;
	if (control & _EM_ZERODIVIDE) result |= _x87_zero_divide;
	if (control & _EM_OVERFLOW) result |= _x87_overflow;
	if (control & _EM_UNDERFLOW) result |= _x87_underflow;
	if (control & _EM_INEXACT) result |= _x87_inexact;
	if (control & _EM_DENORMAL) result |= _x87_denormal;
	switch (control & _MCW_RC)
	{
	case _RC_NEAR: result |= k_x87_nearest; break;
	case _RC_DOWN: result |= k_x87_down; break;
	case _RC_UP: result |= k_x87_up; break;
	case _RC_CHOP: result |= k_x87_toward_zero; break;
	}
	switch (control & _MCW_PC)
	{
	case _PC_64: result |= k_x87_64_bits; break;
	case _PC_53: result |= k_x87_53_bits; break;
	}
	if (control & _IC_AFFINE) result |= k_x87_affine;
	return result;
}

// Turns the exceptions in a status word of the unit into the bits of float.h (_SW_..).
// @retail 0x32128c
unsigned int status_from_x87(unsigned short status)
{
	unsigned int result = 0;
	if (status & _x87_invalid) result |= _SW_INVALID;
	if (status & _x87_zero_divide) result |= _SW_ZERODIVIDE;
	if (status & _x87_overflow) result |= _SW_OVERFLOW;
	if (status & _x87_underflow) result |= _SW_UNDERFLOW;
	if (status & _x87_inexact) result |= _SW_INEXACT;
	if (status & _x87_denormal) result |= _SW_DENORMAL;
	return result;
}

// Clears the exceptions in the status word. Returns those that were set, in the bits of float.h (_SW_..).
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

// Sets those bits of the control word that are set in `mask` to what they are in `value`. Returns the new control word. All three are in
// the bits of float.h.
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

// Sets selected floating-point controls and returns the new control word. Leaves the denormal exception mask unchanged.
// @retail 0x321308
extern "C" unsigned int __cdecl _controlfp(unsigned int value, unsigned int mask)
{
	return _control87(value, mask & ~_EM_DENORMAL);
}

// ---- in the bits of the unit

// Returns the x87 status word as a signed integer.
// @retail 0x324bd2
extern "C" int __cdecl _statfp()
{
	short status;
	__asm fstsw status
	return status;
}

// Clears the exceptions in the status word. Returns what the status word was.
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

// Sets those bits of the control word that are set in `mask` to what they are in `control`. Returns the old control word.
// @retail 0x324be9
extern "C" int __cdecl _ctrlfp(unsigned int control, unsigned int mask)
{
	unsigned int old, now;
	__asm fstcw word ptr old
	now = (control & mask) | (old & ~mask);
	__asm fldcw word ptr now
	return (short)old;
}

// Sets exceptions (_x87_..) in the status word, by calculations that have them: an instruction for that does not exist. The caller has
// tested that they are masked. _x87_denormal has no such calculation here.
// @retail 0x324c0d
extern "C" void __cdecl _set_statfp(unsigned int flags)
{
	int integer;
	double number;
	if (flags & _x87_invalid)
	{
		__asm
		{
			fld tbyte ptr g_too_large_for_double
			fistp integer
			fwait
		}
	}
	if (flags & _x87_overflow)
	{
		__asm
		{
			fstsw ax               // nothing looks at ax, here and below
			fld tbyte ptr g_too_large_for_double
			fstp number
			fwait
			fstsw ax
		}
	}
	if (flags & _x87_underflow)
	{
		__asm
		{
			fld tbyte ptr g_too_small_for_double
			fstp number
			fwait
		}
	}
	if (flags & _x87_zero_divide)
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
	if (flags & _x87_inexact)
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

// Sets the precision to 53 bits, that of a double.
// @retail 0x324c63
extern "C" void __cdecl _setdefaultprecision()
{
	_controlfp(_PC_53, _MCW_PC);
}

// Sets the pointers through which printf and scanf reach the conversions of floating point numbers. By this way a program that needs no
// such numbers can do without the conversions.
// @retail 0x322ac0
void install_float_conversions()
{
	void (__cdecl **functions)() = (void (__cdecl **)())&g_float_functions;      // the six pointers in their order
	functions[0] = _cfltcvt;
	functions[1] = _cropzeros;
	functions[2] = _fassign;
	functions[3] = _forcdecpt;
	functions[4] = _positive;
	functions[5] = _cfltcvt;
}

// Prepares floating point at the start of the program: installs the conversions, sets the precision to 53 bits if `set_precision` is not
// 0, and clears old exceptions. As in the original its caller, _cinit in src/xapilib/startup.cpp, passes nothing for `set_precision`: at
// its place on the stack is the return address of _cinit, and because that is not 0, the precision is always set.
// @retail 0x322af8
extern "C" void __cdecl _fpmath(int set_precision)
{
	install_float_conversions();
	if (set_precision)
		_setdefaultprecision();
	__asm fnclex
}
