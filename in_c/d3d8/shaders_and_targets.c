// Writes the constants of the vertex programs into the push buffer.
//
// The C version of the assembly in src/d3d8/shaders_and_targets.cpp. d3d_end_mmx_and_stop (0x3f7400) stops in the debugger and has no counterpart
// here.
#include <string.h>
#include "d3d.h"

// The head of a command: how many values follow, and the register. The names are the public ones.
#define METHOD(count, method) ((uint32_t)(count) << 18 | (method))
#define NV097_SET_TRANSFORM_CONSTANT 0xb80
#define NV097_SET_TRANSFORM_CONSTANT_LOAD 0x1ea4        // the index of the first constant that the next command sets

#define k_most_at_once 16                // values that one command for constants can have

// Sets one or four constants, four floats each, from `index` on, and keeps a copy if `keep_copy` is not 0.
// Stands for D3DDevice_SetVertexShaderConstant1_3f71d0 (0x3f71d0), one constant with a copy; D3DDevice_SetVertexShaderConstant1_3f7230 (0x3f7230),
// one without; and D3DDevice_SetVertexShaderConstant4_3f7280 (0x3f7280), four with a copy.
void set_vertex_constants(uint32_t index, const void *values, uint32_t constants, int keep_copy)
{
	uint32_t count = constants * 4, *push;

	while (g_push_buffer.put + 3 + count >= g_push_buffer.limit)
	{
		push_make_space();
	}
	push = g_push_buffer.put;
	push[0] = METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD);
	push[1] = index;
	push[2] = METHOD(count, NV097_SET_TRANSFORM_CONSTANT);
	memcpy(push + 3, values, count * sizeof *push);
	if (keep_copy)
	{
		memcpy(g_shader_constants[index], values, count * sizeof *push);
	}
	g_push_buffer.put = push + 3 + count;
}

// Sets any number of constants from `index` on without keeping a copy. `count` counts dwords, not constants. The chip takes 16 in one command. Room
// is asked for at the beginning and before each further command of 16; a last one of fewer goes behind `limit`, if need be.
// Stands for D3DDevice_SetVertexShaderConstants_3f7330 (0x3f7330).
void set_many_vertex_constants(uint32_t index, const void *values, uint32_t count)
{
	const unsigned char *from = (const unsigned char *)values;
	uint32_t *push = g_push_buffer.put;

	if (push >= g_push_buffer.limit)
	{
		push = push_make_space();
	}
	*push++ = METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD);
	*push++ = index;
	do
	{
		uint32_t now = count < k_most_at_once ? count : k_most_at_once;

		*push++ = METHOD(now, NV097_SET_TRANSFORM_CONSTANT);
		memcpy(push, from, now * sizeof *push);
		push += now;
		from += now * sizeof *push;
		count -= now;
		if (count >= k_most_at_once && push >= g_push_buffer.limit)
		{
			g_push_buffer.put = push;
			push = push_make_space();
		}
	} while (count > 0);
	g_push_buffer.put = push;
}
