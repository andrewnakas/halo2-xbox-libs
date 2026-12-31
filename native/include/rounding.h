// For programs that use a library of native/ which calculates with floating point numbers.
#pragma once

// Has the coprocessor of an x86 round as the libraries need it. A program calls this once in each thread: which rounding a thread begins with is another
// matter on each system.
//
// gcc calculates on the coprocessor, which then rounds to 53 bits, those of a double, as the console does (WITH_53_BITS in native/build.py). clang only uses it for
// a `long double`, as the mathematics of the C library does, and there all 64 bits count. Around the original, in the emulator, the test sets it.
static inline void round_as_the_console(void)
{
#if (defined(__i386__) || defined(__x86_64__)) && !defined(k_around_the_original)
#ifdef __clang__
	const unsigned short control = 0x37f;
#else
	const unsigned short control = 0x27f;
#endif

	__asm__ __volatile__("fldcw %0" : : "m"(control));
#endif
}
