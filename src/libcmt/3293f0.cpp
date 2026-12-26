// C runtime: what follows when a mathematical function finds an error: the exception of the processor, matherr, errno.
// @flags /O1
#include <fpieee.h>
#include <math.h>

extern "C"
{
	int __cdecl _handle_exc(unsigned int flags, double *result, unsigned int control);    // is the exception masked?
	void __cdecl _raise_exc(_FPIEEE_RECORD *, unsigned int *control, int flags, int operation, double *argument,
		double *result);
	unsigned int __cdecl _ctrlfp(unsigned int, unsigned int mask);
	void __cdecl _set_errno(int kind);
	int __cdecl function_333108(struct _exception *);   // calls the handler of the program
	extern int data_462770;                             // do not call it
}

enum { LOSS_OF_PRECISION = 0x10, OP_ATAN2 = 0x10, OP_FMOD = 0x16, OP_POW = 0x1d };

extern "C" void __cdecl _87except(int operation, struct _exception *error, unsigned short *control_word)
{
	unsigned int control = *control_word;
	_FPIEEE_RECORD record;
	int flags;
	switch (error->type)
	{
	case _DOMAIN:
	case _TLOSS:
		flags = 8;
		break;
	case _SING:
		flags = 4;
		break;
	case _OVERFLOW:
		flags = 0x11;
		break;
	case _UNDERFLOW:
		flags = 0x12;
		break;
	case 8:
		flags = LOSS_OF_PRECISION;
		break;
	case 7:
		error->type = _DOMAIN;
	default:
		goto finish;
	}
	if (!_handle_exc(flags, &error->retval, control))
	{
		if (operation == OP_ATAN2 || operation == OP_FMOD || operation == OP_POW)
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
	_ctrlfp(control, 0xffff);
	if (error->type == 8 || data_462770 != 0 || !function_333108(error))
		_set_errno(error->type);
}
