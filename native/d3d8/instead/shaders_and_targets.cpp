//== in front
// The C versions of the four that write constants stand in in_c/d3d8/shaders_and_targets.c, but for a push buffer of their own. Here they write into that
// of the device.
#include "d3d8_lib.h"
void debugger_stops();                   // native/d3d8/console/others.cpp

// Writes one or four constants, four floats each, and copies them if `copies` is not null.
static void set_constants(dword index, const float *values, dword constants, void *copies)
{
	dword count = constants * 4;
	while (g_device.put + 3 + count >= g_device.limit)
		D3DDevice_MakeSpace();
	push_dword *push = g_device.put;
	push[0] = METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD);
	push[1] = index;
	push[2] = METHOD(count, NV097_SET_TRANSFORM_CONSTANT);
	memcpy((void *)(push + 3), values, count * 4);
	if (copies)
		memcpy(copies, values, count * 4);
	g_device.put = push + 3 + count;
}
//== D3DDevice_SetVertexShaderConstant1_3f71d0, all of it
	set_constants(index, value, 1, g_shader_constants[index]);
//== D3DDevice_SetVertexShaderConstant1_3f7230, all of it
	set_constants(index, value, 1, 0);
//== D3DDevice_SetVertexShaderConstant4_3f7280, all of it
	set_constants(index, matrix, 4, g_shader_constants[index]);
//== D3DDevice_SetVertexShaderConstants_3f7330, all of it
	const dword *from = (const dword *)values;
	push_dword *push = g_device.put;
	if (push >= g_device.limit)
		push = D3DDevice_MakeSpace();
	*push++ = METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD);
	*push++ = index;
	do
	{
		dword now = count < 16 ? count : 16;
		*push++ = METHOD(now, NV097_SET_TRANSFORM_CONSTANT);
		memcpy((void *)push, from, now * 4);
		push += now;
		from += now;
		count -= now;
		if (count >= 16 && push >= g_device.limit)
		{
			g_device.put = push;
			push = D3DDevice_MakeSpace();
		}
	}
	while (count > 0);
	g_device.put = push;
//== d3d_end_mmx_and_stop, all of it
	debugger_stops();
