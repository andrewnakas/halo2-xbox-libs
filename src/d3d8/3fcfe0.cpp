// Direct3D: vectors and matrices, specular power, facts about surface formats.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

float __stdcall function_3fcf10(float value);
float __stdcall function_3fcf70(float value);
float __stdcall function_3fcf80(float value);

void __stdcall function_3fcfe0(float *vector)
{
	float scale = function_3fcf80(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
	vector[0] = scale * vector[0];
	vector[1] = scale * vector[1];
	vector[2] = scale * vector[2];
}

// a vector with a given fourth component times a matrix
// @asm 0x3fd020
__declspec(naked) void __stdcall function_3fd020(float *result, const float *vector, float w, const float *matrix)
{
	__asm
	{
		mov eax, [esp + 8]
		mov ecx, [esp + 10h]
		movss xmm2, [eax]
		shufps xmm2, xmm2, 0
		mulps xmm2, [ecx]
		movss xmm1, [eax + 4]
		shufps xmm1, xmm1, 0
		mulps xmm1, [ecx + 10h]
		addps xmm2, xmm1
		movss xmm1, [eax + 8]
		shufps xmm1, xmm1, 0
		mulps xmm1, [ecx + 20h]
		addps xmm2, xmm1
		mov eax, [esp + 4]
		movss xmm1, [esp + 0ch]
		shufps xmm1, xmm1, 0
		mulps xmm1, [ecx + 30h]
		addps xmm2, xmm1
		movlps [eax], xmm2
		shufps xmm2, xmm2, 2
		movss [eax + 8], xmm2
		ret 10h
	}
}

// @asm 0x3fd080
__declspec(naked) void __stdcall function_3fd080(float *result, const float *a, const float *b)
{
	__asm
	{
		mov eax, [esp + 8]
		mov ecx, [esp + 0ch]
		movaps xmm2, [eax]
		shufps xmm2, xmm2, 0
		mulps xmm2, [ecx]
		movaps xmm1, [eax]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm2, xmm1
		movaps xmm1, [eax]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		addps xmm2, xmm0
		movaps xmm3, [eax + 10h]
		shufps xmm3, xmm3, 0
		addps xmm2, xmm1
		mulps xmm3, [ecx]
		movaps xmm1, [eax + 10h]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax + 10h]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm3, xmm1
		movaps xmm1, [eax + 10h]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		addps xmm3, xmm0
		movaps xmm4, [eax + 20h]
		shufps xmm4, xmm4, 0
		addps xmm3, xmm1
		mulps xmm4, [ecx]
		movaps xmm1, [eax + 20h]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax + 20h]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm4, xmm1
		movaps xmm1, [eax + 20h]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		addps xmm4, xmm0
		movaps xmm5, [eax + 30h]
		shufps xmm5, xmm5, 0
		addps xmm4, xmm1
		mulps xmm5, [ecx]
		movaps xmm1, [eax + 30h]
		shufps xmm1, xmm1, 55h
		mulps xmm1, [ecx + 10h]
		movaps xmm0, [eax + 30h]
		shufps xmm0, xmm0, 0aah
		mulps xmm0, [ecx + 20h]
		addps xmm5, xmm1
		movaps xmm1, [eax + 30h]
		shufps xmm1, xmm1, 0ffh
		mulps xmm1, [ecx + 30h]
		mov ecx, [esp + 4]
		addps xmm5, xmm0
		addps xmm5, xmm1
		movaps [ecx], xmm2
		movaps [ecx + 10h], xmm3
		movaps [ecx + 20h], xmm4
		movaps [ecx + 30h], xmm5
		ret 0ch
	}
}

extern const float data_4042b8[], data_404238[];

// the two factors that stand for a specular power
void __stdcall function_3fd6b0(float power, float *a, float *b)
{
	if (power < 1.0f)
	{
		float value = power == 0.0f ? 0.0f : function_3fcf10(-4.158883095f / power);
		*a = -value;
		*b = 1.0f - (1.0f - value) * power;
	}
	else
	{
		power = function_3fcf70(power) * 4.328084946f;
		int index = function_3fcf00(power);
		float part = power - (float)index;
		float rest = 1.0f - part;
		*a = rest * data_4042b8[index] + part * data_4042b8[index + 1];
		*b = rest * data_404238[index] + part * data_404238[index + 1];
	}
}

// number of the lowest bit
dword __stdcall function_3fd770(dword value)
{
	__asm
	{
		mov ecx, value
		bsf eax, ecx
	}
}

// the format with lines in place of twiddled order
dword __stdcall function_3fd780(dword format)
{
	switch (format)
	{
	case 2:
		format = 0x10;
		break;
	case 3:
		format = 0x1c;
		break;
	case 5:
		format = 0x11;
		break;
	case 6:
		format = 0x12;
		break;
	case 7:
		format = 0x1e;
		break;
	case 0x2a:
		format = 0x2e;
		break;
	case 0x2b:
		format = 0x2f;
		break;
	case 0x2c:
		format = 0x30;
		break;
	case 0x2d:
		format = 0x31;
		break;
	}
	return format;
}

extern const dword data_4039e8[26];    // the pitches a tile can have

dword __stdcall function_3fd820(dword format, dword width)
{
	dword pitch = ((data_403a50[format] & 0x3c) * width >> 3) + 0x3f & ~0x3f;
	for (dword i = 0; i < 26; i++)
	{
		if (pitch <= data_4039e8[i])
			return data_4039e8[i];
	}
	return pitch;
}

__forceinline dword twiddled(const s_surface *target)
{
	return (target->format & 0xf00000 | 0x2000) >> 4 | target->format & 0xf000000;
}

// the format of the picture and of the depth buffer, as the graphics chip wants it
dword __stdcall function_3fd860(s_surface *target, s_surface *depth)
{
	dword mode;
	switch (target->format_code())
	{
	case 0:
	case 1:
	case 2:
	case 3:
		mode = 1 | twiddled(target);
		break;
	case 5:
		mode = 3 | twiddled(target);
		break;
	case 6:
		mode = 8 | twiddled(target);
		break;
	case 0x11:
		mode = 4 | twiddled(target);
		break;
	case 7:
		mode = 0x103;
		break;
	}
	return mode;
}

void __stdcall function_3fd970(float *scale, s_surface *depth)
{
	switch (depth->format_code())
	{
	case 0x2c:
	case 0x30:
		*scale = 65535.0f;
		break;
	case 0x2a:
	case 0x2e:
		*scale = 16777215.0f;
		break;
	case 0x2d:
	case 0x31:
		*scale = 511.9375f;
		break;
	case 0x2b:
	case 0x2f:
		*scale = 1e30f;
		break;
	default:
		__assume(0);
	}
}

void __stdcall function_3f9f00(s_surface *target, s_surface *texture, float scale);

// these two stand for the later callers, which make the linker start with these functions
void __stdcall later_caller_2(s_surface *surface)
{
	function_3f9f00(surface, surface, 1.0f);
}

void __stdcall later_caller()
{
	function_3fa970(1, 2);
}
