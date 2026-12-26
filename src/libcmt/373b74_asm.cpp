// C runtime: the remainder of two numbers on the floating point stack, repeated until the coprocessor has finished it.
// @asm 0x373b74
void __declspec(naked) function_373b74()
{
	__asm
	{
		fxch st(1)
	again:
		fprem
		fstsw ax
		fwait
		sahf
		jp again
		fstp st(1)
		ret
	}
}
