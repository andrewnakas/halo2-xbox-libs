// How _output and _woutput take the next one of the arguments behind a format string: with va_arg, which here gets another meaning.
//
// They take a floating point argument as s_double_bits, two whole numbers. That works where all arguments are on the stack; other processors pass a double in
// other registers than whole numbers. So here it is taken as what it is.
#pragma once
#include "crt_format.h"
#undef va_arg

// Says for each type as what the caller has passed it, and makes the type of that again.
template <class type> struct s_argument
{
	typedef type passed;
	static type from(type value) { return value; }
};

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
#define va_arg(arguments, type) s_argument<type>::from(__builtin_va_arg(arguments, s_argument<type>::passed))
