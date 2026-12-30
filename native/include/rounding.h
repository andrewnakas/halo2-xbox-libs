// For programs that use a library of native/ which calculates with floating point numbers.
#pragma once

// Has the coprocessor of an x86 round its results to 53 bits, those of a double, as the console does. Linux begins with 64, and so does a program of MinGW
// on Windows. It only matters to a library that is built with gcc (WITH_53_BITS in native/build.py); every thread of a port has to do it then. Around the
// original, in the emulator, the test does it.
static inline void round_as_the_console(void)
{
#if (defined(__i386__) || defined(__x86_64__)) && !defined(k_around_the_original)
	unsigned short control = 0x27f;

	__asm__ __volatile__("fldcw %0" : : "m"(control));
#endif
}
