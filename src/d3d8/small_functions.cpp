// Room in the push buffer, single vertices, some render states, constants of the vertex programs, and stipples: small public functions that the
// executable has both as separate functions and in line in the game. This file, inlined.cpp and palette.cpp omit /Ob1 so that the linker
// can put short functions in place of calls. The other files use /Ob1.
// @flags /O2 /Gz
#include "d3d8_lib.h"

extern "C"
{

// Asks for at least half a segment and returns the write position. A fence can take part of that space. While recording see
// d3d_make_space. The functions in assembly call it.
// @retail 0x3fac20
push_dword *__stdcall D3DDevice_MakeSpace()
{
	return d3d_make_space(g_segment_size >> 1, g_segment_size);
}

// Sets two floats of a vertex element. Element 0, the position, finishes the vertex.
// @retail 0x3fb280
void __stdcall D3DDevice_SetVertexData2f(dword index, float a, float b)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(2, NV097_SET_VERTEX_DATA2F_M) + index * 8;
	((float *)push)[1] = a;
	((float *)push)[2] = b;
	device->put = push + 3;
}

// Sets four floats of a vertex element. Index -1 is the position too, but goes by a method of its own; it finishes the vertex as well.
// @retail 0x3fb2d0
void __stdcall D3DDevice_SetVertexData4f(int index, float a, float b, float c, float d)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	dword method = index == -1 ? NV097_SET_VERTEX4F : NV097_SET_VERTEX_DATA4F_M + index * 16;
	push[0] = method + METHOD(4, 0);
	((float *)push)[1] = a;
	((float *)push)[2] = b;
	((float *)push)[3] = c;
	((float *)push)[4] = d;
	device->put = push + 5;
}

// Sends two signed 16-bit components of a vertex element, with the first in the low half of the pair.
// @retail 0x3fb330
void __stdcall D3DDevice_SetVertexData2s(dword index, short a, short b)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_VERTEX_DATA2S) + index * 4;
	push[1] = b << 16 | (word)a;
	device->put = push + 2;
}

// Sends four bytes for a vertex element in low-to-high order, without the color setter's red and blue swap.
// @retail 0x3fb380
void __stdcall D3DDevice_SetVertexData4ub(dword index, byte a, byte b, byte c, byte d)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_VERTEX_DATA4UB) + index * 4;
	push[1] = ((d << 8 | c) << 8 | b) << 8 | a;
	device->put = push + 2;
}

// Sets a vertex element from a color; the chip wants red and blue exchanged.
// @retail 0x3fb3e0
void __stdcall D3DDevice_SetVertexDataColor(dword index, dword color)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_VERTEX_DATA4UB) + index * 4;
	push[1] = EXCHANGE_RED_BLUE(color);
	device->put = push + 2;
}

// Begins primitives whose vertices the title gives one by one.
// @retail 0x3fb440
void __stdcall D3DDevice_Begin(dword type)
{
	begin_drawing(type);
}

// Ends the primitives that D3DDevice_Begin has begun. If a new segment of the push buffer began in between, its fence is set now.
// @retail 0x3fb480
void __stdcall D3DDevice_End()
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_BEGIN_END);
	push[1] = 0;
	device->put = push + 2;
	end_drawing(device);
}

// Sets the depth test. 0 turns it off, 1 tests z and 2 tests w. Without a depth buffer it stays off in the chip. The projection
// is updated if either the old or the new test uses w.
// @retail 0x3f54f0
void __stdcall D3DDevice_SetRenderState_ZEnable(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_DEPTH_TEST_ENABLE), value != 0 && device->depth_buffer != 0 ? 1 : 0);
	push_1(push + 2, METHOD(1, NV097_SET_ZMIN_MAX_CONTROL), g_render_states[_rs_depth_clip]);
	device->put = push + 4;
	dword old = g_render_states[_rs_depth_test];
	g_render_states[_rs_depth_test] = value;
	if (old == k_depth_test_by_w || value == k_depth_test_by_w)
	{
		d3d_update_projection();
		d3d_load_pass_through_program(device);
		push = begin_push(device);
		push = d3d_push_control(push, device);
		push = d3d_push_viewport(device, push);
		device->put = push;
	}
}

// Sets how the backs of polygons are filled. Without two-sided lighting they are filled like the fronts.
// @retail 0x3f5bf0
void __stdcall D3DDevice_SetRenderState_BackFillMode(dword value)
{
	g_render_states[_rs_back_fill_mode] = value;
	D3DDevice_SetRenderState_FillMode(g_render_states[_rs_fill_mode]);
}

// Sets which program (k_program_) each texture stage of the pixel shader runs, 5 bits for each stage. If the shader asks for it,
// d3d_send_texture_programs fits them to the textures before the next draw.
// @retail 0x3f5cc0
void __stdcall d3d_set_state_texture_programs(dword value)
{
	g_current_device->texture_programs = value;
	g_changes |= k_changed_texture_programs;
	g_render_states[_rs_texture_programs] = value;
}

// Sets any number of constants, and keeps a copy unless the title has asked for a device without copies. `count` counts dwords.
// @retail 0x3f7410
void __fastcall d3d_set_vertex_constants(dword index, const float *values, dword count)
{
	if (!(g_device.flags & k_device_no_copies))
		memcpy(g_shader_constants[index], values, count * 4);
	D3DDevice_SetVertexShaderConstants_3f7330(index, values, count);
}

// Sets the pattern of 32 x 32 bits for stippled polygons.
// @retail 0x3f8cc0
void __stdcall D3DDevice_SetStipple(const dword *pattern)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	if (!(device->flags & k_device_no_copies))
		memcpy(device->stipple, pattern, sizeof(device->stipple));
	push[0] = METHOD(32, NV097_SET_STIPPLE_PATTERN);
	memcpy((dword *)push + 1, pattern, 32 * 4);
	device->put = push + 33;
}

}
