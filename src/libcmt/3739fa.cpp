// The sound settings of the console, and MulDiv, which is written by hand.
// @flags /O1
extern "C"
{
	long __stdcall ExQueryNonVolatileSetting_2d6f9c(unsigned long index, unsigned long *type, void *data, unsigned long size,
		unsigned long *result_size);                    // ExQueryNonVolatileSetting
	unsigned long __cdecl video_cable_kind();            // the video cable
}

extern "C" unsigned long __stdcall XGetAudioFlags()
{
	unsigned long flags, type;
	if (ExQueryNonVolatileSetting_2d6f9c(9, &type, &flags, sizeof(flags), 0) < 0)
		flags = 0;
	switch (video_cable_kind())
	{
	case 3:
		flags = 1;
		break;
	case 6:
		flags &= 0xffff;
		break;
	}
	return flags;
}

// int MulDiv(int a, int b, int c) = a * b / c, rounded to the nearest number; -1 if it does not fit
// @asm 0x373a40
extern "C" __declspec(naked) int __stdcall MulDiv(int, int, int)
{
	__asm
	{
		mov eax, [esp + 4]
		or eax, eax
		js a_negative
		mov edx, [esp + 8]
		or edx, edx
		js b_negative
		mul edx
		mov ecx, [esp + 12]
		or ecx, ecx
		js c_negative
		sar ecx, 1
		add eax, ecx
		adc edx, 0
		cmp edx, [esp + 12]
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
