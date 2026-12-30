// Runs one instruction of the coprocessor on the processor of the computer that runs the tests. Unicorn calculates a few of them with the 53 bits
// of a double only, where the coprocessor has 64; original.py gives those to this function. Only for the tests, and only for an x86.
//
// second: the byte after D9h that names the instruction. st: st(0) and st(1), 10 bytes each; the first 10 bytes get the result. control: the control
// word. Returns the status word.
unsigned short run_on_host(unsigned char second, unsigned char st[20], unsigned short control)
{
	unsigned short kept, status;

	__asm__ volatile("fnstcw %0; fninit; fldcw %1" : "=m"(kept) : "m"(control));
	__asm__ volatile("fldt %0; fldt %1" : : "m"(*(unsigned char (*)[10])(st + 10)), "m"(*(unsigned char (*)[10])st));
	switch (second)
	{
	case 0xf0: __asm__ volatile("f2xm1; fnstsw %0; fstpt %1; fstp %%st(0)" : "=m"(status), "=m"(*(unsigned char (*)[10])st)); break;
	case 0xf1: __asm__ volatile("fyl2x; fnstsw %0; fstpt %1" : "=m"(status), "=m"(*(unsigned char (*)[10])st)); break;
	case 0xf3: __asm__ volatile("fpatan; fnstsw %0; fstpt %1" : "=m"(status), "=m"(*(unsigned char (*)[10])st)); break;
	case 0xf8: __asm__ volatile("fprem; fnstsw %0; fstpt %1; fstp %%st(0)" : "=m"(status), "=m"(*(unsigned char (*)[10])st)); break;
	case 0xfa: __asm__ volatile("fsqrt; fnstsw %0; fstpt %1; fstp %%st(0)" : "=m"(status), "=m"(*(unsigned char (*)[10])st)); break;
	case 0xfe: __asm__ volatile("fsin; fnstsw %0; fstpt %1; fstp %%st(0)" : "=m"(status), "=m"(*(unsigned char (*)[10])st)); break;
	case 0xff: __asm__ volatile("fcos; fnstsw %0; fstpt %1; fstp %%st(0)" : "=m"(status), "=m"(*(unsigned char (*)[10])st)); break;
	default: status = 0; __asm__ volatile("fstp %%st(0); fstp %%st(0)" : : : "memory"); break;
	}
	__asm__ volatile("fninit; fldcw %0" : : "m"(kept));
	return status;
}
