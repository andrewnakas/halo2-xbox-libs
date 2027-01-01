// How _output and _woutput take the next one of the arguments behind a format string: with va_arg, which here gets another meaning for a double.
//
// The original takes a double as s_double_bits, two whole numbers. Most processors pass a double in other registers than whole numbers, so for them it is taken
// as a double here. An x86 with 32 bits has all arguments on the stack and keeps the original's way: the coprocessor would make a signaling NaN a quiet one.
#pragma once
#include "crt_format.h"
#undef va_arg

// For each type that the sources ask for: the type that the caller has passed, and how to make one of the other.
template <class type> struct s_argument
{
	typedef type passed;
	static type from(type value) { return value; }
};

#ifndef __i386__
template <> struct s_argument<s_double_bits>
{
	typedef double passed;
	static s_double_bits from(double value)
	{
		s_double_bits bits;
		__builtin_memcpy(&bits, &value, sizeof(bits));
		return bits;
	}
};
#endif
#define va_arg(arguments, type) s_argument<type>::from(__builtin_va_arg(arguments, s_argument<type>::passed))
