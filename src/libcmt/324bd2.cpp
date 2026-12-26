// C runtime: access to the status and control words of the coprocessor.
// @flags /O1
#include <float.h>

extern "C"
{
	extern const unsigned char data_4620e0[10];         // long double: too large for the other formats
	extern const unsigned char data_4620ec[10];         // long double: too small for them
}

extern "C" int __cdecl _statfp()
{
	short status;
	__asm fstsw status
	return status;
}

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

extern "C" int __cdecl _ctrlfp(unsigned int control, unsigned int mask)
{
	unsigned int old, now;
	__asm fstcw word ptr old
	now = (control & mask) | (old & ~mask);
	__asm fldcw word ptr now
	return (short)old;
}

// raises exceptions by calculations that have them
extern "C" void __cdecl _set_statfp(unsigned int flags)
{
	int integer;
	double number;
	if (flags & 1)
	{
		__asm
		{
			fld tbyte ptr data_4620e0
			fistp integer
			fwait
		}
	}
	if (flags & 8)
	{
		__asm
		{
			fstsw ax
			fld tbyte ptr data_4620e0
			fstp number
			fwait
			fstsw ax
		}
	}
	if (flags & 0x10)
	{
		__asm
		{
			fld tbyte ptr data_4620ec
			fstp number
			fwait
		}
	}
	if (flags & 4)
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
	if (flags & 0x20)
	{
		__asm
		{
			fldpi
			fstp number
			fwait
		}
	}
}

extern "C" void __cdecl _setdefaultprecision()
{
	_controlfp(_PC_53, _MCW_PC);
}
