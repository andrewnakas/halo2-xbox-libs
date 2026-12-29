// MulDiv, a function of Windows, written by hand. For each combination of signs there is a piece of code that works with positive
// numbers: it multiplies, adds half of c, divides, and sets the sign.
// @flags /O1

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
		sar ecx, 1                     // half of c is added, for the rounding
		add eax, ecx
		adc edx, 0
		cmp edx, [esp + 12]            // the quotient would have more than 32 bits; also if c is 0
		jae too_large_1
		div dword ptr [esp + 12]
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
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		cmp edx, [esp + 12]
		jae too_large_2
		div dword ptr [esp + 12]
		neg eax
		jg too_large_2
		ret 12
	a_b_negative:
		neg edx
		mul edx
		mov ecx, [esp + 12]
		or ecx, ecx
		js all_negative
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		cmp edx, [esp + 12]
		jae too_large_2
		div dword ptr [esp + 12]
		or eax, eax
		js too_large_2
		ret 12
	too_large_2:
		xor eax, eax
		dec eax
		ret 12
	a_c_negative:
		neg ecx
		push ecx
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		pop ecx
		cmp edx, ecx
		jae too_large_2
		div ecx
		or eax, eax
		js too_large_2
		ret 12
	all_negative:
		neg ecx
		push ecx
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		pop ecx
		cmp edx, ecx
		jae too_large_2
		div ecx
		neg eax
		jg too_large_2
		ret 12

	b_negative:
		neg edx
		mul edx
		mov ecx, [esp + 12]
		or ecx, ecx
		js b_c_negative
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		cmp edx, [esp + 12]
		jae too_large_3
		div dword ptr [esp + 12]
		neg eax
		jg too_large_3
		ret 12
	too_large_3:
		xor eax, eax
		dec eax
		ret 12
	b_c_negative:
		neg ecx
		push ecx
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		pop ecx
		cmp edx, ecx
		jae too_large_3
		div ecx
		or eax, eax
		js too_large_2
		ret 12

	c_negative:
		neg ecx
		push ecx
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		pop ecx
		cmp edx, ecx
		jae too_large_3
		div ecx
		neg eax
		jg too_large_3
		ret 12
	}
}
