// MulDiv, a function of Windows, written by hand. For each combination of signs there is a piece of code that works with positive
// numbers: it multiplies, adds half of c, divides, and sets the sign.
//
// The quotient has no sign and up to 32 bits. If the result is to be positive, `js` finds those that are too large. If it is to be negative,
// `neg` changes the sign, and `jg` finds the ones that were larger than 2^31, which are above 0 now. It also jumps for 2^31 itself, because
// `neg` sets the overflow flag then.
// @flags /O1

// Divide edx:eax by c, which is in ecx too, after adding half of c for the rounding. Go to `too_large` if the quotient would have more than
// 32 bits; the first also if c is 0.
#define DIVIDE_BY_POSITIVE(too_large) \
	__asm sar ecx, 1 \
	__asm add eax, ecx \
	__asm adc edx, 0 \
	__asm cmp edx, [esp + 12] \
	__asm jae too_large \
	__asm div dword ptr [esp + 12]
#define DIVIDE_BY_NEGATIVE(too_large) \
	__asm neg ecx \
	__asm push ecx \
	__asm sar ecx, 1 \
	__asm add eax, ecx \
	__asm adc edx, 0 \
	__asm pop ecx \
	__asm cmp edx, ecx \
	__asm jae too_large \
	__asm div ecx

// Returns a * b / c with 64 bits in between, rounded to the nearest number, from the middle away from 0. Returns -1 if the result does
// not fit or c is 0. As in the original MulDiv takes a result of -2147483648 as one that does not fit, although it does; and as c this
// number spoils the rounding, because its half comes out wrong: MulDiv(0, 1, -2147483648) is -1 and not 0.
// @asm 0x373a40
extern "C" __declspec(naked) int __stdcall MulDiv(int a, int b, int c)
{
	__asm
	{
		mov eax, [esp + 4]             // a
		or eax, eax
		js a_negative
		mov edx, [esp + 8]             // b
		or edx, edx
		js b_negative
		mul edx
		mov ecx, [esp + 12]            // c
		or ecx, ecx
		js c_negative
		DIVIDE_BY_POSITIVE(too_large_1)
		or eax, eax
		js too_large_1
		ret 12
	too_large_1:
		xor eax, eax
		dec eax
		ret 12

	a_negative:
		neg eax
		mov edx, [esp + 8]
		or edx, edx
		js a_b_negative
		mul edx
		mov ecx, [esp + 12]
		or ecx, ecx
		js a_c_negative
		DIVIDE_BY_POSITIVE(too_large_2)
		neg eax
		jg too_large_2
		ret 12
	a_b_negative:
		neg edx
		mul edx
		mov ecx, [esp + 12]
		or ecx, ecx
		js all_negative
		DIVIDE_BY_POSITIVE(too_large_2)
		or eax, eax
		js too_large_2
		ret 12
	too_large_2:
		xor eax, eax
		dec eax
		ret 12
	a_c_negative:
		DIVIDE_BY_NEGATIVE(too_large_2)
		or eax, eax
		js too_large_2
		ret 12
	all_negative:
		DIVIDE_BY_NEGATIVE(too_large_2)
		neg eax
		jg too_large_2
		ret 12

	b_negative:
		neg edx
		mul edx
		mov ecx, [esp + 12]
		or ecx, ecx
		js b_c_negative
		DIVIDE_BY_POSITIVE(too_large_3)
		neg eax
		jg too_large_3
		ret 12
	too_large_3:
		xor eax, eax
		dec eax
		ret 12
	b_c_negative:
		DIVIDE_BY_NEGATIVE(too_large_3)
		or eax, eax
		js too_large_2
		ret 12

	c_negative:
		DIVIDE_BY_NEGATIVE(too_large_3)
		neg eax
		jg too_large_3
		ret 12
	}
}
