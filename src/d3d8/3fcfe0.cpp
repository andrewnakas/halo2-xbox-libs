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

// the inverse of a matrix; without `normalize` only the direction of the result is right
dword __stdcall function_3fd180(const float *matrix, float *result, dword normalize)
{
	float x0 = matrix[0], y0 = matrix[1];
	float x1 = matrix[4], y1 = matrix[5];
	float x2 = matrix[8], y2 = matrix[9];
	float x3 = matrix[12], y3 = matrix[13];
	float d01 = y1 * x0 - x1 * y0;
	float z0 = matrix[2];
	float w0 = matrix[3];
	float z1 = matrix[6];
	float d02 = y2 * x0 - x2 * y0;
	float d03 = y3 * x0 - x3 * y0;
	float d12 = y2 * x1 - x2 * y1;
	float d13 = y3 * x1 - x3 * y1;
	float w1 = matrix[7];
	float z2 = matrix[10];
	float w2 = matrix[11];
	float d23 = y3 * x2 - x3 * y2;
	float z3 = matrix[14];
	float w3 = matrix[15];
	float a33 = z0 * d12 - z1 * d02 + z2 * d01;
	float a32 = z1 * d03 - z3 * d01 - z0 * d13;
	float a31 = z0 * d23 - z2 * d03 + z3 * d02;
	float a30 = z2 * d13 - z3 * d12 - z1 * d23;
	float a23 = d02 * w1 - d01 * w2 - d12 * w0;
	float a22 = d13 * w0 - d03 * w1 + d01 * w3;
	float a21 = d03 * w2 - d02 * w3 - d23 * w0;
	float a20 = d23 * w1 - d13 * w2 + d12 * w3;
	d01 = z0 * w1 - z1 * w0;
	d02 = z0 * w2 - z2 * w0;
	d03 = z0 * w3 - z3 * w0;
	d12 = z1 * w2 - z2 * w1;
	d13 = z1 * w3 - z3 * w1;
	x0 = matrix[0];
	x1 = matrix[4];
	d23 = z2 * w3 - z3 * w2;
	x2 = matrix[8];
	x3 = matrix[12];
	y0 = matrix[1];
	y1 = matrix[5];
	y2 = matrix[9];
	y3 = matrix[13];
	float a03 = d02 * y1 - d01 * y2 - d12 * y0;
	float a02 = d13 * y0 - d03 * y1 + d01 * y3;
	float a01 = d03 * y2 - d02 * y3 - d23 * y0;
	float a00 = d23 * y1 - d13 * y2 + d12 * y3;
	float a13 = d12 * x0 - d02 * x1 + d01 * x2;
	float a12 = x1 * d03 - d01 * x3 - d13 * x0;
	float a11 = d23 * x0 - d03 * x2 + d02 * x3;
	float a10 = d13 * x2 - d12 * x3 - d23 * x1;
	float determinant = a03 * x3 + a02 * x2 + a01 * x1 + a00 * x0;
	if (determinant == 0.0f)
		return 0xffffffff;
	if (normalize != 0)
	{
		float scale = function_3fcf80(determinant * determinant);
		scale = as_float(as_dword(determinant) & 0x80000000 | as_dword(scale));
		result[0] = scale * a00;
		result[4] = scale * a10;
		result[1] = scale * a01;
		result[8] = scale * a20;
		result[2] = scale * a02;
		result[12] = scale * a30;
		result[3] = scale * a03;
		result[5] = scale * a11;
		result[9] = scale * a21;
		result[6] = scale * a12;
		result[13] = scale * a31;
		result[7] = scale * a13;
		result[10] = scale * a22;
		result[14] = scale * a32;
		result[11] = scale * a23;
		result[15] = scale * a33;
	}
	else
	{
		dword sign = as_dword(determinant) & 0x80000000;
		*(dword *)&a00 ^= sign;
		result[0] = a00;
		*(dword *)&a10 ^= sign;
		result[4] = a10;
		*(dword *)&a01 ^= sign;
		result[1] = a01;
		*(dword *)&a20 ^= sign;
		result[8] = a20;
		*(dword *)&a02 ^= sign;
		result[2] = a02;
		*(dword *)&a30 ^= sign;
		result[12] = a30;
		*(dword *)&a03 ^= sign;
		result[3] = a03;
		*(dword *)&a11 ^= sign;
		result[5] = a11;
		*(dword *)&a21 ^= sign;
		result[9] = a21;
		*(dword *)&a12 ^= sign;
		result[6] = a12;
		*(dword *)&a31 ^= sign;
		result[13] = a31;
		*(dword *)&a13 ^= sign;
		result[7] = a13;
		*(dword *)&a22 ^= sign;
		result[10] = a22;
		*(dword *)&a32 ^= sign;
		result[14] = a32;
		*(dword *)&a23 ^= sign;
		result[11] = a23;
		*(dword *)&a33 ^= sign;
		result[15] = a33;
	}
	return 0;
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
dword __fastcall function_3fd770(dword value)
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
	case 6:
		format = 0x12;
		break;
	case 7:
		format = 0x1e;
		break;
	case 5:
		format = 0x11;
		break;
	case 3:
		format = 0x1c;
		break;
	case 2:
		format = 0x10;
		break;
	case 0x2c:
		format = 0x30;
		break;
	case 0x2a:
		format = 0x2e;
		break;
	case 0x2d:
		format = 0x31;
		break;
	case 0x2b:
		format = 0x2f;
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

// the size bits of a format without lines
#define SWIZZLED_SIZE(surface) (((surface)->format & 0xf00000 | 0x2000) >> 4 | (surface)->format & 0xf000000)

// the format of the picture and of the depth buffer, as the graphics chip wants it
dword __stdcall function_3fd860(s_surface *target, s_surface *depth)
{
	dword mode;
	bool swizzled;
	int code = target->format_code();
	switch (code)
	{
	case 6:
		mode = 8;
		swizzled = true;
		break;
	case 0x12:
		mode = 8;
		swizzled = false;
		break;
	case 7:
		mode = 4;
		swizzled = true;
		break;
	case 0x1e:
		mode = 4;
		swizzled = false;
		break;
	case 5:
		mode = 3;
		swizzled = true;
		break;
	case 0x11:
		mode = 3;
		swizzled = false;
		break;
	case 3:
		mode = 1;
		swizzled = true;
		break;
	case 0x1c:
		mode = 1;
		swizzled = false;
		break;
	case 0x13:
		mode = 9;
		swizzled = false;
		break;
	case 0x17:
		mode = 10;
		swizzled = false;
		break;
	default:
		__assume(0);
	}
	if (swizzled)
		mode |= SWIZZLED_SIZE(target);
	else
		mode |= 0x100;
	if (depth != 0)
	{
		switch (depth->format_code())
		{
		case 0x2a:
		case 0x2b:
		case 0x2e:
		case 0x2f:
			mode |= 0x20;
			return mode;
		case 0x2c:
		case 0x2d:
		case 0x30:
		case 0x31:
			mode |= 0x10;
			return mode;
		}
		return mode;
	}
	if ((data_403a50[code] & 0x3c) == 0x20)
		mode |= 0x20;
	else
		mode |= 0x10;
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

__forceinline bool is_compressed(int format)
{
	bool compressed = false;
	switch (format)
	{
	case 0xc:
	case 0xe:
	case 0xf:
		compressed = true;
	}
	return compressed;
}

__forceinline int maximum(int a, int b) { return a > b ? a : b; }
__forceinline dword larger(dword a, dword b) { return a > b ? a : b; }

__forceinline dword bytes_for(int format, dword width, dword bits)
{
	switch (format)
	{
	case 0xc:
		return width * 2;
	case 0xe:
	case 0xf:
		return width * 4;
	default:
		return width * bits >> 3;
	}
}

// size and pitch of one level of a texture
void __stdcall function_3fd9c0(const s_surface *surface, int level, dword *out_width, dword *out_height, dword *out_depth, dword *out_pitch, dword *out_bytes)
{
	dword size = surface->size;
	if (size == 0)
	{
		dword format = surface->format;
		int width = (int)(format >> 20 & 0xf) - level;
		int height = (int)(format >> 24 & 0xf) - level;
		int depth = (int)(format >> 28) - level;
		dword bits = data_403a50[surface->format_code()] & 0x3c;
		*out_height = 1 << (height <= 0 ? 0 : height);
		*out_depth = 1 << (depth <= 0 ? 0 : depth);
		*out_width = 1 << (width <= 0 ? 0 : width);
		int code = surface->format_code();
		int least = is_compressed(code) ? 2 : 0;
		dword columns = 1 << maximum(least, width);
		dword rows = 1 << maximum(least, height);
		*out_pitch = bytes_for(code, columns, bits);
		*out_bytes = rows * columns * bits >> 3;
	}
	else
	{
		*out_width = (size & 0xfff) + 1;
		*out_height = (size >> 12 & 0xfff) + 1;
		*out_depth = 1;
		*out_pitch = ((size >> 24) + 1) * 64;
		*out_bytes = *out_height * *out_pitch;
	}
}

struct s_description { dword format, type, usage, bytes, multisample, width, height; };

void __stdcall function_3fdb20(const s_surface *surface, dword level, s_description *description)
{
	description->format = surface->format_code();
	description->type = function_3fb690(surface);
	description->usage = 0;
	if (level == 0)
	{
		byte properties = data_403a50[surface->format_code()];
		if (properties & 0x80)
			description->usage = 1;
		else if (properties & 0x40)
			description->usage = 2;
	}
	s_device *device = data_407488;
	if (surface->data == device->back_buffer->data)
		description->multisample = device->field_196c;
	else
		description->multisample = 0x11;
	dword width, height, bytes, depth, pitch;
	function_3fd9c0(surface, level, &width, &height, &depth, &pitch, &bytes);
	description->width = width;
	description->height = height;
	description->bytes = bytes;
}

__forceinline dword level_bytes(int format, dword width, dword bits)
{
	switch (format)
	{
	case 0xc:
		return (1 << width) * 2;
	case 0xe:
	case 0xf:
		return (1 << width) * 4;
	default:
		return (1 << width) * bits >> 3;
	}
}

// where one level of one face of a texture is
void __stdcall function_3fdbc0(const s_surface *surface, dword face, dword level, dword *out_data, dword *out_pitch, dword *out_bytes, dword *out_format,
	dword *out_size)
{
	dword data = surface->data | 0x80000000;
	dword bits = data_403a50[surface->format_code()] & 0x3c;
	dword size = surface->size;
	dword pitch, bytes;
	if (size == 0)
	{
		dword format = surface->format;
		dword width = format >> 20 & 0xf;
		dword height = format >> 24 & 0xf;
		dword depth = format >> 28;
		dword least = is_compressed(surface->format_code()) ? 2 : 0;
		if (face != 0)
		{
			dword w = width;
			dword h = height;
			dword d = depth;
			dword total = 0;
			for (dword i = (surface->format & 0xf0000) >> 16; i != 0; i--)
			{
				total += (1 << (larger(w, least) + larger(h, least))) * bits >> 3;
				if (w > 0)
					w--;
				if (h > 0)
					h--;
				if (d > 0)
					d--;
			}
			data += (total + 0x7f & ~0x7f) * face;
		}
		for (dword i = level; i != 0; i--)
		{
			data += (1 << (larger(width, least) + larger(height, least) + depth)) * bits >> 3;
			if (width > 0)
				width--;
			if (height > 0)
				height--;
			if (depth > 0)
				depth--;
		}
		dword new_format = ((depth << 4 | height) << 4 | width) << 20 | surface->format & 0xfffff;
		width = larger(width, least);
		height = larger(height, least);
		pitch = level_bytes(surface->format_code(), width, bits);
		bytes = (1 << (height + width)) * bits >> 3;
		*out_format = new_format;
		*out_size = surface->size;
	}
	else
	{
		pitch = ((size >> 24) + 1) * 64;
		bytes = ((size >> 12 & 0xfff) + 1) * pitch;
		*out_format = surface->format;
		*out_size = surface->size;
	}
	*out_data = data;
	*out_pitch = pitch;
	*out_bytes = bytes;
}

// the header words of a new texture; returns its size in bytes
dword __stdcall function_3fde00(dword width, dword height, dword depth, dword levels, dword format, dword pitch, dword cube, dword volume, dword *out_format,
	dword *out_size)
{
	byte properties = data_403a50[format];
	dword bits = properties & 0x3c;
	dword bytes = 0;
	dword log_width, log_height, log_depth, line_width, line_height;
	if ((properties & 1) || (int)format == 0xc || (int)format > 0xd && (int)format <= 0xf)
	{
		log_width = function_3fd770(width);
		log_height = function_3fd770(height);
		log_depth = function_3fd770(depth);
		line_width = 0;
		line_height = 0;
		dword least = is_compressed(format) ? 2 : 0;
		if (levels == 0)
			levels = MAXIMUM(log_width, MAXIMUM(log_height, log_depth)) + 1;
		dword w = log_width;
		dword h = log_height;
		dword d = log_depth;
		for (dword i = levels; i != 0; i--)
		{
			bytes += (1 << (MAXIMUM(w, least) + MAXIMUM(h, least) + d)) * bits >> 3;
			if (w > 0)
				w--;
			if (h > 0)
				h--;
			if (d > 0)
				d--;
		}
		if (cube != 0)
			bytes = (bytes + 0x7f & ~0x7f) * 6;
	}
	else
	{
		log_width = log_height = log_depth = 0;
		if (levels == 0)
			levels = 1;
		if (pitch == 0)
			pitch = (bits * width >> 3) + 0x3f & ~0x3f;
		line_width = width;
		line_height = height;
		bytes = height * pitch;
	}
	*out_format = (((((log_depth << 4 | log_height) << 4 | log_width) << 4 | levels) << 8 | format) << 4 | (volume != 0 ? 3 : 2)) << 4 | (cube != 0 ? 4 : 0) | 9;
	if (line_width != 0)
		*out_size = (((pitch >> 6) - 1) << 12 | line_height - 1) << 12 | line_width - 1;
	else
		*out_size = 0;
	return bytes;
}
