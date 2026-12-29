// Calculations: vectors and matrices, the specular power, and the sizes and formats of surfaces and textures. Begin with d3d_level_size, and
// for how a texture lies in memory with d3d_find_level: all levels of a face one behind the other, then the next face at a multiple of 128 bytes.
//
// The sizes of swizzled and compressed textures are kept as logarithms (to the base 2). Compressed ones are stored in blocks of 4 x 4 pixels: a level
// can be smaller than that, but it takes the memory of a whole block. So where bytes are counted, no logarithm of a width or a height is less than 2
// (`least_log`).
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

float __stdcall d3d_exponential(float value);
float __stdcall d3d_logarithm(float value);
float __stdcall d3d_inverse_square_root(float value);

// Gives a vector the length 1, about: see d3d_inverse_square_root. A vector of three zeros stays as it is.
// @retail 0x3fcfe0
void __stdcall d3d_normalize(float *vector)
{
	float scale = d3d_inverse_square_root(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
	vector[0] = scale * vector[0];
	vector[1] = scale * vector[1];
	vector[2] = scale * vector[2];
}

// Multiplies a vector, with `w` as its fourth component, with a matrix, which must be aligned to 16 bytes. The result has three components.
// @asm 0x3fd020
// @retail 0x3fd020
ASSEMBLY void __stdcall d3d_transform_vector(float *result, const float *vector, float w, const float *matrix)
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

// Multiplies two matrices. All three must be aligned to 16 bytes; `result` may be one of the others.
// @asm 0x3fd080
// @retail 0x3fd080
ASSEMBLY void __stdcall d3d_multiply_matrices(float *result, const float *a, const float *b)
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

// Inverts a matrix. Without `exact` the result is only right up to a positive factor, which is enough for normals that the chip normalizes. Returns
// 0, or -1 if there is no inverse; `result` is not written then.
// @retail 0x3fd180
dword __stdcall d3d_invert_matrix(float *result, const float *matrix, dword exact)
{
	// Each element of the inverse is a determinant of 3 x 3 elements of the matrix, with its sign, divided by the determinant of the matrix. Those of
	// 3 x 3 are put together from those of 2 x 2: d01 to d23, the two numbers being the rows. The variables are used again for other things on the way,
	// only for the compiler, because that decides the registers: y0 to y3 also hold the column w, and at the end z0 to z3 are the first row of the
	// inverse and y0 to y3 the second.

	// the determinants of 2 x 2 elements in the columns x and y; from them the rows 2 and 3 of the inverse, a20 to a33
	float x0 = matrix[0], y0 = matrix[1];
	float x1 = matrix[4], y1 = matrix[5];
	float x2 = matrix[8], y2 = matrix[9];
	float x3 = matrix[12], y3 = matrix[13];
	float d01 = y1 * x0 - x1 * y0;
	float d02 = y2 * x0 - x2 * y0;
	float d03 = y3 * x0 - x3 * y0;
	float d12 = y2 * x1 - x2 * y1;
	float d13 = y3 * x1 - x3 * y1;
	float d23 = y3 * x2 - x3 * y2;
	float z0 = matrix[2];
	y0 = matrix[3];
	float z1 = matrix[6];
	y1 = matrix[7];
	float z2 = matrix[10];
	y2 = matrix[11];
	float z3 = matrix[14];
	y3 = matrix[15];
	float a33 = z0 * d12 - z1 * d02 + z2 * d01;
	float a32 = z1 * d03 - z3 * d01 - z0 * d13;
	float a31 = z0 * d23 - z2 * d03 + z3 * d02;
	float a30 = z2 * d13 - z3 * d12 - z1 * d23;
	float a23 = d02 * y1 - d01 * y2 - y0 * d12;
	float a22 = y0 * d13 - d03 * y1 + d01 * y3;
	float a21 = d03 * y2 - d02 * y3 - y0 * d23;
	float a20 = d23 * y1 - d13 * y2 + d12 * y3;
	// the same with the columns z and w for the rows 0 and 1
	d01 = z0 * y1 - z1 * y0;
	d02 = z0 * y2 - z2 * y0;
	d03 = z0 * y3 - z3 * y0;
	d12 = z1 * y2 - z2 * y1;
	d13 = z1 * y3 - z3 * y1;
	d23 = z2 * y3 - z3 * y2;
	x0 = matrix[0];
	x1 = matrix[4];
	x2 = matrix[8];
	x3 = matrix[12];
	y0 = matrix[1];
	y1 = matrix[5];
	y2 = matrix[9];
	y3 = matrix[13];
	z3 = d02 * y1 - d01 * y2 - d12 * y0;
	z2 = d13 * y0 - d03 * y1 + d01 * y3;
	z1 = d03 * y2 - d02 * y3 - d23 * y0;
	z0 = d23 * y1 - d13 * y2 + d12 * y3;
	y3 = d12 * x0 - d02 * x1 + d01 * x2;
	y2 = x1 * d03 - d01 * x3 - d13 * x0;
	y1 = d23 * x0 - d03 * x2 + d02 * x3;
	y0 = d13 * x2 - d12 * x3 - d23 * x1;
	// the determinant of the whole matrix; then the division by it, or without `exact` only its sign
	float determinant = z3 * x3 + z2 * x2 + z1 * x1 + z0 * x0;
	if (determinant == 0.0f)
		return 0xffffffff;
	if (exact != 0)
	{
		float scale = d3d_inverse_square_root(determinant * determinant);      // one through its absolute value; the sign comes back below
		determinant = as_float(as_dword(determinant) & 0x80000000 | as_dword(scale));
		result[0] = determinant * z0;
		result[4] = determinant * y0;
		result[1] = determinant * z1;
		result[8] = determinant * a20;
		result[2] = determinant * z2;
		result[12] = determinant * a30;
		result[3] = determinant * z3;
		result[5] = determinant * y1;
		result[9] = determinant * a21;
		result[6] = determinant * y2;
		result[13] = determinant * a31;
		result[7] = determinant * y3;
		result[10] = determinant * a22;
		result[14] = determinant * a32;
		result[11] = determinant * a23;
		result[15] = determinant * a33;
	}
	else
	{
		dword sign = *(dword *)&determinant & 0x80000000;
		*(dword *)&z0 ^= sign;
		result[0] = z0;
		*(dword *)&y0 ^= sign;
		result[4] = y0;
		*(dword *)&z1 ^= sign;
		result[1] = z1;
		*(dword *)&a20 ^= sign;
		result[8] = a20;
		*(dword *)&z2 ^= sign;
		result[2] = z2;
		*(dword *)&a30 ^= sign;
		result[12] = a30;
		*(dword *)&z3 ^= sign;
		result[3] = z3;
		*(dword *)&y1 ^= sign;
		result[5] = y1;
		*(dword *)&a21 ^= sign;
		result[9] = a21;
		*(dword *)&y2 ^= sign;
		result[6] = y2;
		*(dword *)&a31 ^= sign;
		result[13] = a31;
		*(dword *)&y3 ^= sign;
		result[7] = y3;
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

// Both tables are read by the logarithm of the power: three entries for each factor of 2.
extern const float g_specular_offsets[], g_specular_slopes[];
#define k_entries_per_e 4.328084946f            // 3 / ln 2
#define k_logarithm_of_64 4.158883095f          // to the base e

// Finds the two numbers that stand for a specular power in the chip: from tables, between whose entries it interpolates, or for a power
// below 1 by a formula.
// @retail 0x3fd6b0
void __stdcall d3d_specular_factors(float power, float *offset, float *slope)
{
	if (power < 1.0f)
	{
		float value = power == 0.0f ? 0.0f : d3d_exponential(-k_logarithm_of_64 / power);
		*offset = -value;
		*slope = 1.0f - (1.0f - value) * power;
	}
	else
	{
		power = d3d_logarithm(power) * k_entries_per_e;
		int index = d3d_float_to_int(power);
		float part = power - (float)index;
		float rest = 1.0f - part;
		*offset = rest * g_specular_offsets[index] + part * g_specular_offsets[index + 1];
		*slope = rest * g_specular_slopes[index] + part * g_specular_slopes[index + 1];
	}
}

// Returns the number of the lowest bit that is set, which is the logarithm of a power of 2. For 0 the result means nothing.
// @retail 0x3fd770
dword __fastcall d3d_lowest_bit(dword value)
{
	__asm
	{
		mov ecx, value
		bsf eax, ecx
	}
}

// Returns the format with the same pixels that is stored line by line; others come back as they are.
// @retail 0x3fd780
dword __stdcall d3d_linear_format(dword format)
{
	switch (format)
	{
	case k_format_a8r8g8b8:
		format = k_format_linear_a8r8g8b8;
		break;
	case k_format_x8r8g8b8:
		format = k_format_linear_x8r8g8b8;
		break;
	case k_format_r5g6b5:
		format = k_format_linear_r5g6b5;
		break;
	case k_format_x1r5g5b5:
		format = k_format_linear_x1r5g5b5;
		break;
	case k_format_a1r5g5b5:
		format = k_format_linear_a1r5g5b5;
		break;
	case k_format_d16:
		format = k_format_linear_d16;
		break;
	case k_format_d24s8:
		format = k_format_linear_d24s8;
		break;
	case k_format_f16:
		format = k_format_linear_f16;
		break;
	case k_format_f24s8:
		format = k_format_linear_f24s8;
		break;
	}
	return format;
}

#define k_tile_pitch_count 26
extern const dword g_tile_pitches[k_tile_pitch_count];    // the pitches that a tile can have, in bytes, the smallest first

// Returns the smallest pitch that a tile can have for a surface of `width` pixels, in bytes; if none is large enough, the plain
// pitch, rounded up to 64.
// @retail 0x3fd820
dword __stdcall d3d_tile_pitch(dword format, dword width)
{
	dword pitch = ((g_format_properties[format] & k_property_bits) * width >> 3) + 63 & ~63;
	for (dword i = 0; i < k_tile_pitch_count; i++)
	{
		if (pitch <= g_tile_pitches[i])
			return g_tile_pitches[i];
	}
	return pitch;
}

// the sizes of a swizzled surface: its logarithms at the places that NV097_SET_SURFACE_FORMAT wants, and NV097_SET_SURFACE_FORMAT_SWIZZLE
#define SWIZZLED_SIZE(surface) (((surface)->format & 0xf00000 | 0x2000) >> 4 | (surface)->format & 0xf000000)

// Returns formats and arrangement of render target and depth buffer in the chip's form. Without a depth buffer it takes one
// that fits the target's pixel size.
// @retail 0x3fd860
dword __stdcall d3d_target_format(s_surface *target, s_surface *depth)
{
	dword mode;
	bool swizzled;
	int code = target->format_code();
	switch (code)
	{
	case k_format_a8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8;
		swizzled = true;
		break;
	case k_format_linear_a8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8;
		swizzled = false;
		break;
	case k_format_x8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X8R8G8B8_Z8R8G8B8;
		swizzled = true;
		break;
	case k_format_linear_x8r8g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X8R8G8B8_Z8R8G8B8;
		swizzled = false;
		break;
	case k_format_r5g6b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_R5G6B5;
		swizzled = true;
		break;
	case k_format_linear_r5g6b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_R5G6B5;
		swizzled = false;
		break;
	case k_format_x1r5g5b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X1R5G5B5_Z1R5G5B5;
		swizzled = true;
		break;
	case k_format_linear_x1r5g5b5:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_X1R5G5B5_Z1R5G5B5;
		swizzled = false;
		break;
	case k_format_linear_l8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_B8;
		swizzled = false;
		break;
	case k_format_linear_g8b8:
		mode = NV097_SET_SURFACE_FORMAT_COLOR_LE_G8B8;
		swizzled = false;
		break;
	default:
		__assume(0);
	}
	if (swizzled)
		mode |= SWIZZLED_SIZE(target);
	else
		mode |= NV097_SET_SURFACE_FORMAT_PITCH;
	if (depth != 0)
	{
		switch (depth->format_code())
		{
		case k_format_d24s8:
		case k_format_f24s8:
		case k_format_linear_d24s8:
		case k_format_linear_f24s8:
			mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z24S8;
			return mode;
		case k_format_d16:
		case k_format_f16:
		case k_format_linear_d16:
		case k_format_linear_f16:
			mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z16;
			return mode;
		}
		return mode;
	}
	if ((g_format_properties[code] & k_property_bits) == 32)
		mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z24S8;
	else
		mode |= NV097_SET_SURFACE_FORMAT_ZETA_Z16;
	return mode;
}

// Finds the largest value that a depth buffer of this format can hold, as a float.
// @retail 0x3fd970
void __stdcall d3d_depth_scale(float *scale, s_surface *depth)
{
	switch (depth->format_code())
	{
	case k_format_d16:
	case k_format_linear_d16:
		*scale = k_highest_d16;
		break;
	case k_format_d24s8:
	case k_format_linear_d24s8:
		*scale = k_highest_d24;
		break;
	case k_format_f16:
	case k_format_linear_f16:
		*scale = k_highest_f16;
		break;
	case k_format_f24s8:
	case k_format_linear_f24s8:
		*scale = k_highest_f24;
		break;
	default:
		__assume(0);
	}
}

// The pitch in bytes and the height in lines of a linear surface, out of the `size` in its header.
__forceinline dword linear_pitch(dword size) { return ((size >> 24) + 1) * 64; }
__forceinline dword linear_height(dword size) { return (size >> 12 & 0xfff) + 1; }

// The larger one of two numbers with a sign.
__forceinline int maximum(int a, int b) { return a > b ? a : b; }

// Calculates size, pitch and bytes of one level of a surface; of a volume the bytes of one slice. A linear surface has only one level, so `level` is
// not looked at.
// @retail 0x3fd9c0
void __stdcall d3d_level_size(const s_surface *surface, int level, dword *out_width, dword *out_height, dword *out_depth, dword *out_pitch,
	dword *out_bytes)
{
	dword size = surface->size;
	if (size == 0)
	{
		dword format = surface->format;
		int log_width = (int)(format >> 20 & 0xf) - level;
		int log_height = (int)(format >> 24 & 0xf) - level;
		int log_depth = (int)(format >> 28) - level;
		dword bits = g_format_properties[surface->format_code()] & k_property_bits;
		*out_height = 1 << (log_height <= 0 ? 0 : log_height);
		*out_depth = 1 << (log_depth <= 0 ? 0 : log_depth);
		*out_width = 1 << (log_width <= 0 ? 0 : log_width);
		int code = surface->format_code();
		int least_log = is_compressed(code) ? 2 : 0;
		dword columns = 1 << maximum(least_log, log_width);
		dword rows = 1 << maximum(least_log, log_height);
		switch (code)
		{
		case k_format_dxt1:
			*out_pitch = columns * 2;
			break;
		case k_format_dxt3:
		case k_format_dxt5:
			*out_pitch = columns * 4;
			break;
		default:
			*out_pitch = columns * bits >> 3;
		}
		*out_bytes = rows * columns * bits >> 3;
	}
	else
	{
		*out_width = (size & 0xfff) + 1;
		*out_height = linear_height(size);
		*out_depth = 1;
		*out_pitch = linear_pitch(size);
		*out_bytes = *out_height * *out_pitch;
	}
}

// the public D3DUSAGE_ numbers
#define k_usage_render_target 1
#define k_usage_depth_buffer 2

struct s_description { dword format, type, usage, bytes, multisample, width, height; };
CHECK_SIZE(s_description, 0x1c);

// Fills in the title's description of one level of a surface. The samples are those of the device if it is the back buffer, else one.
// @retail 0x3fdb20
void __stdcall d3d_describe_level(const s_surface *surface, dword level, s_description *description)
{
	description->format = surface->format_code();
	description->type = d3d_resource_type(surface);
	description->usage = 0;
	if (level == 0)
	{
		byte properties = g_format_properties[surface->format_code()];
		if (properties & k_property_target)
			description->usage = k_usage_render_target;
		else if (properties & k_property_depth)
			description->usage = k_usage_depth_buffer;
	}
	s_device *device = g_current_device;
	if (surface->data == device->back_buffer->data)
		description->multisample = device->multisample;
	else
		description->multisample = k_multisample_none;
	dword width, height, bytes, depth, pitch;
	d3d_level_size(surface, level, &width, &height, &depth, &pitch, &bytes);
	description->width = width;
	description->height = height;
	description->bytes = bytes;
}

// Goes on to the next smaller level: halves the three sizes, which are given as logarithms. None gets smaller than one pixel.
__forceinline void halve(dword &log_width, dword &log_height, dword &log_depth)
{
	if (log_width > 0)
		log_width--;
	if (log_height > 0)
		log_height--;
	if (log_depth > 0)
		log_depth--;
}

// Returns the bytes of a line that is 1 << `log_width` pixels wide, at `bits` for each pixel; for the compressed formats of a line of blocks.
__forceinline dword line_bytes(int format, dword log_width, dword bits)
{
	switch (format)
	{
	case k_format_dxt1:
		return (1 << log_width) * 2;
	case k_format_dxt3:
	case k_format_dxt5:
		return (1 << log_width) * 4;
	default:
		return (1 << log_width) * bits >> 3;
	}
}

// Finds one level of one face of a texture: its address for the processor, pitch and bytes (of a volume those of one slice), and the header words
// of a surface for it. A linear one has only one level and face, so the two numbers are not looked at.
// @retail 0x3fdbc0
void __stdcall d3d_find_level(const s_surface *surface, dword face, dword level, dword *out_data, dword *out_pitch, dword *out_bytes,
	dword *out_format, dword *out_size)
{
	dword data = surface->data | k_cached_address;
	dword bits = g_format_properties[surface->format_code()] & k_property_bits;
	dword size = surface->size;
	dword pitch, bytes;
	if (size == 0)
	{
		dword format = surface->format;
		dword log_width = format >> 20 & 0xf;
		dword log_height = format >> 24 & 0xf;
		dword log_depth = format >> 28;
		dword least_log = is_compressed(surface->format_code()) ? 2 : 0;
		if (face != 0)
		{
			dword w = log_width;
			dword h = log_height;
			dword d = log_depth;      // is counted down but not used, as in the original: a cube has no depth
			dword i = (surface->format & k_header_levels) >> 16;
			dword total = 0;
			for (; i != 0; i--)
			{
				total += (1 << (larger(w, least_log) + larger(h, least_log))) * bits >> 3;
				halve(w, h, d);
			}
			data += (total + 127 & ~127) * face;
		}
		for (dword i = level; i != 0; i--)
		{
			data += (1 << (larger(log_width, least_log) + larger(log_height, least_log) + log_depth)) * bits >> 3;
			halve(log_width, log_height, log_depth);
		}
		dword new_format = ((log_depth << 4 | log_height) << 4 | log_width) << 20 | surface->format & 0xfffff;
		log_width = larger(log_width, least_log);
		log_height = larger(log_height, least_log);
		pitch = line_bytes(surface->format_code(), log_width, bits);
		bytes = (1 << (log_height + log_width)) * bits >> 3;
		*out_format = new_format;
		*out_size = surface->size;
	}
	else
	{
		pitch = linear_pitch(size);
		bytes = linear_height(size) * pitch;
		*out_format = surface->format;
		*out_size = surface->size;
	}
	*out_data = data;
	*out_pitch = pitch;
	*out_bytes = bytes;
}

// Makes the two header words of a new texture, and returns its size in bytes. With `levels` 0 it gets all levels, a linear one a single level.
// `pitch` counts only for linear ones; with 0 it is the bytes of a line, rounded up to a multiple of 64. Sizes of swizzled and compressed ones must
// be powers of 2, which is not checked.
// @retail 0x3fde00
dword __stdcall d3d_make_format(dword width, dword height, dword depth, dword levels, dword format, dword pitch, dword cube, dword volume,
	dword *out_format, dword *out_size)
{
	byte properties = g_format_properties[format];
	dword bits = properties & k_property_bits;
	dword bytes = 0;
	dword log_width, log_height, log_depth, line_width, line_height;
	// swizzled or compressed, with sizes as logarithms. `> k_format_dxt3 - 1` and not `>= k_format_dxt3` only for the compiler
	if ((properties & k_property_swizzled) || (int)format == k_format_dxt1 || (int)format > k_format_dxt3 - 1 && (int)format <= k_format_dxt5)
	{
		log_width = d3d_lowest_bit(width);
		log_height = d3d_lowest_bit(height);
		log_depth = d3d_lowest_bit(depth);
		line_width = 0;
		line_height = 0;
		dword least_log = is_compressed(format) ? 2 : 0;
		if (levels == 0)
			levels = MAXIMUM(log_width, MAXIMUM(log_height, log_depth)) + 1;
		dword w = log_width;
		dword h = log_height;
		dword d = log_depth;
		for (dword i = levels; i != 0; i--)
		{
			bytes += (1 << (MAXIMUM(w, least_log) + MAXIMUM(h, least_log) + d)) * bits >> 3;
			halve(w, h, d);
		}
		if (cube != 0)
			bytes = (bytes + 127 & ~127) * 6;
	}
	else
	{
		log_width = log_height = log_depth = 0;
		if (levels == 0)
			levels = 1;
		if (pitch == 0)
			pitch = (bits * width >> 3) + 63 & ~63;
		line_width = width;
		line_height = height;
		bytes = height * pitch;
	}
	// from the highest bits down: the logarithms, levels, format, dimensions, k_header_ bits
	*out_format = (((((log_depth << 4 | log_height) << 4 | log_width) << 4 | levels) << 8 | format) << 4 | (volume != 0
		? 3 : 2)) << 4 | (cube != 0 ? k_header_cube : 0) | k_header_no_border | k_header_object_a;
	if (line_width != 0)
		*out_size = (((pitch >> 6) - 1) << 12 | line_height - 1) << 12 | line_width - 1;
	else
		*out_size = 0;
	return bytes;
}
