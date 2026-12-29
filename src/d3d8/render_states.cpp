// Creating the device; then the render states and the texture stage states. Most functions for one state write a command with its value into the push
// buffer at once: begin with D3DDevice_SetRenderState_FogColor, the pattern for these. Others only mark in g_changes what has to be sent before the
// next draw: d3d_set_stage_state does both. All keep a copy of the value in g_render_states or g_stage_states, except
// D3DDevice_SetRenderState_Simple, which leaves that to its caller. Where nothing else is said, `value` goes to the chip as it is. d3d_push_viewport
// and d3d_update_scale are here because some states change what they send: where the picture lies in the render target, and how large one of the
// title's pixels is there.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include "layout_checks.h"

#define k_widest_line 511           // eighths of a pixel, the 9 bits that the chip has for it

HRESULT __stdcall d3d_open_device(s_device *device, const s_parameters *parameters);    // device.cpp

// Makes the only device: chooses the usual sizes of the push buffer if the title has set none, and opens the device. On failure
// everything is closed again, except in the one case that d3d_open_device tells of, and the error is returned; `*result` is then null. `result`
// itself may be null. Of `flags` only k_device_no_copies counts; `adapter`, `type` and `window` are not looked at.
// @retail 0x3f5240
HRESULT __stdcall Direct3D_CreateDevice(dword adapter, dword type, void *window, dword flags, const s_parameters *parameters, s_device **result)
{
	if (g_push_buffer_size == 0)
		g_push_buffer_size = 512 * 1024;
	if (g_segment_size == 0)
		g_segment_size = 32 * 1024;
	g_current_device = &g_device;
	g_device.reference_count = 1;
	g_device.flags |= flags & k_device_no_copies;
	HRESULT hr = d3d_open_device(&g_device, parameters);
	if (FAILED(hr))
	{
		g_device.close();
		if (result != 0)
			*result = 0;
		g_current_device = 0;
		memset(&g_device, 0, sizeof(g_device));
		return hr;
	}
	if (result != 0)
		*result = &g_device;
	return 0;
}

// Switches the smoothing of edges on or off, for lines and polygons.
// @retail 0x3f52f0
void __stdcall D3DDevice_SetRenderState_EdgeAntiAlias(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_2(push, METHOD(2, NV097_SET_LINE_SMOOTH_ENABLE), value, value);
	device->put = push + 3;
	g_render_states[_rs_edge_antialias] = value;
}

// Sets how depths are compared when a depth texture is read as a shadow. The title's numbers begin at 0x200, those of the chip at 0.
// @retail 0x3f5330
void __stdcall D3DDevice_SetRenderState_ShadowFunc(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_SHADOW_DEPTH_FUNC), value - 0x200);
	device->put = push + 2;
	g_render_states[_rs_shadow_function] = value;
}

// Sets the color of the fog; the chip wants red and blue exchanged.
// @retail 0x3f5370
void __stdcall D3DDevice_SetRenderState_FogColor(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_FOG_COLOR), EXCHANGE_RED_BLUE(value));
	device->put = push + 2;
	g_render_states[_rs_fog_color] = value;
}

// Sets which side of the triangles is not drawn: 0 = both are drawn, else the winding of those that are left out. The chip takes front or back
// instead, and which winding is the front depends on _rs_front_face.
// @retail 0x3f53d0
void __stdcall D3DDevice_SetRenderState_CullMode(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_CULL_FACE_ENABLE);
	if (value == 0)
	{
		push[1] = value;
		push += 2;
	}
	else
	{
		push[1] = 1;
		push_1(push + 2, METHOD(1, NV097_SET_CULL_FACE), NV097_SET_CULL_FACE_V_FRONT + (value != g_render_states[_rs_front_face]));
		push += 4;
	}
	device->put = push;
	g_render_states[_rs_cull_mode] = value;
}

// Sets which winding is the front, and sends the cull mode again, which depends on it.
// @retail 0x3f5450
void __stdcall D3DDevice_SetRenderState_FrontFace(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_FRONT_FACE), value);
	device->put = push + 2;
	g_render_states[_rs_front_face] = value;
	D3DDevice_SetRenderState_CullMode(g_render_states[_rs_cull_mode]);
}

// Lets the chip normalize the normals after they were transformed. The matrices are sent again, because their inverse needs no
// scale then.
// @retail 0x3f54a0
void __stdcall D3DDevice_SetRenderState_NormalizeNormals(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_NORMALIZATION_ENABLE), value);
	device->put = push + 2;
	g_changes |= k_changed_matrices;
	g_render_states[_rs_normalize] = value;
}

// Sets the depth test: 0 = off, 1 = by z, 2 = by w. Without a depth buffer it stays off in the chip. A change from or to w
// changes the projection too.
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

// Returns by what the chip may skip whole blocks of pixels, for NV097_SET_OCCLUDE_ZSTENCIL_EN. Not by depth if a failed stencil test changes the
// stencil value, because that must happen for the hidden pixels too.
__forceinline dword occlude_bits()
{
	dword bits = 0;
	if (g_render_states[_rs_stencil_cull] != 0)
		bits = k_occlude_by_stencil;
	if (g_render_states[_rs_occlusion_cull] != 0
		&& (g_render_states[_rs_stencil] == 0 || g_render_states[_rs_stencil_fail] == NV097_SET_STENCIL_OP_V_KEEP))
		bits |= k_occlude_by_depth;
	return bits;
}

// Switches the stencil test, which stays off in the chip without a depth buffer.
// @retail 0x3f5590
void __stdcall D3DDevice_SetRenderState_StencilEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_stencil] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), occlude_bits());
	push_1(push + 2, METHOD(1, NV097_SET_STENCIL_TEST_ENABLE), value != 0 && device->depth_buffer != 0 ? 1 : 0);
	device->put = push + 4;
}

// Sets what happens to the stencil value where the test fails. Occlusion culling depends on it.
// @retail 0x3f5640
void __stdcall D3DDevice_SetRenderState_StencilFail(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_stencil_fail] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), occlude_bits());
	push_1(push + 2, METHOD(1, NV097_SET_STENCIL_OP_FAIL), value);
	device->put = push + 4;
}

// Sets the constant color of the texture stages. Without a pixel shader it goes into all 16 constants of the combiners; a pixel
// shader has constants of its own.
// @retail 0x3f56c0
void __stdcall D3DDevice_SetRenderState_TextureFactor(dword value)
{
	s_device *device = g_current_device;
	if (device->pixel_shader == 0)
	{
		push_dword *push = begin_push(device);
		*push++ = METHOD(16, NV097_SET_COMBINER_FACTOR0);
		dword i = 16;
		do
			*push++ = value;
		while (--i != 0);
		device->put = push;
	}
	g_render_states[_rs_texture_factor] = value;
}

// Returns the width of lines as the chip wants it, in eighths of a pixel of the target. `width` counts pixels of the target.
__forceinline dword chip_line_width(float width)
{
	dword eighths = d3d_float_to_int(width * 8.0f + 0.5f);
	if (eighths > k_widest_line)
		eighths = k_widest_line;
	return eighths;
}

// Sets the width of lines, a float in the title's pixels. The chip gets eighths of a pixel of the target, at most k_widest_line.
// @retail 0x3f5730
void __stdcall D3DDevice_SetRenderState_LineWidth(dword value)
{
	s_device *device = g_current_device;
	dword width = chip_line_width(as_float(value) * device->scale);
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_LINE_WIDTH), width);
	device->put = push + 2;
	g_render_states[_rs_line_width] = value;
}

// Switches the noise that hides the coarse colors of DXT1 textures. It is used only for targets of 32 bits a pixel, and is
// switched by a software command. `value` must be 0 or 1: it is compared with the bit k_device_noise.
// @retail 0x3f57a0
void __stdcall D3DDevice_SetRenderState_Dxt1NoiseEnable(dword value)
{
	s_device *device = g_current_device;
	dword enable = 0;
	if ((g_format_properties[device->render_target->format_code()] & k_property_bits) == 32)
		enable = value;
	if (enable != (device->flags & k_device_noise))
	{
		device->flags ^= k_device_noise;
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
		push_1(push + 2, METHOD(1, NV097_NO_OPERATION), COMMAND(k_command_noise, enable));
		device->put = push + 4;
	}
	g_render_states[_rs_noise] = value;
}

// Switches the conversion of textures from YUV to RGB.
// @retail 0x3f5830
void __stdcall D3DDevice_SetRenderState_YuvEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_yuv] = value;
	push_dword *push = begin_push(device);
	device->put = d3d_push_control(push, device);
}

// Allows the chip to skip blocks of pixels that lie behind others.
// @retail 0x3f5870
void __stdcall D3DDevice_SetRenderState_OcclusionCullEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_occlusion_cull] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), occlude_bits());
	device->put = push + 2;
}

// Allows the chip to skip blocks of pixels by their stencil values.
// @retail 0x3f58e0
void __stdcall D3DDevice_SetRenderState_StencilCullEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_stencil_cull] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), occlude_bits());
	device->put = push + 2;
}

// Switches the debug bit k_debug_depth_2_always_read of the chip, by d3d_send_depth_bits. What the chip does with it is known only from the public
// name of this function; the same is true of the next two.
// @retail 0x3f5950
void __stdcall D3DDevice_SetRenderState_RopZCmpAlwaysRead(dword value)
{
	g_render_states[_rs_depth_always_read] = value;
	d3d_send_depth_bits();
}

// Switches the debug bit k_debug_depth_2_read of the chip.
// @retail 0x3f5970
void __stdcall D3DDevice_SetRenderState_RopZRead(dword value)
{
	g_render_states[_rs_depth_read] = value;
	d3d_send_depth_bits();
}

// Switches the debug bit k_debug_depth_keep_uncompressed of the chip.
// @retail 0x3f5990
void __stdcall D3DDevice_SetRenderState_DoNotCullUncompressed(dword value)
{
	g_render_states[_rs_keep_uncompressed] = value;
	d3d_send_depth_bits();
}

// Sets a state below k_first_marked_state whose command header the caller knows.
__forceinline void set_simple(dword state, dword header, dword value)
{
	D3DDevice_SetRenderState_Simple(header, value);
	g_render_states[state] = value;
}

// Moves polygons toward the viewer, so that something flat on a surface (a decal) is not hidden by it; 0 = off. `value` says how far, in steps of
// the depth buffer. Steep polygons are moved farther: by a quarter of `value` times the change of depth from one pixel to the next.
// @retail 0x3f59b0
void __stdcall D3DDevice_SetRenderState_ZBias(dword value)
{
	dword enable = value != 0;
	float units = -(float)value;
	float slope = units * 0.25f;
	set_simple(_rs_offset_slope, METHOD(1, NV097_SET_POLYGON_OFFSET_SCALE_FACTOR), as_dword(slope));
	set_simple(_rs_offset_units, METHOD(1, NV097_SET_POLYGON_OFFSET_BIAS), as_dword(units));
	set_simple(_rs_offset_points, METHOD(1, NV097_SET_POLY_OFFSET_POINT_ENABLE), enable);
	set_simple(_rs_offset_lines, METHOD(1, NV097_SET_POLY_OFFSET_LINE_ENABLE), enable);
	set_simple(_rs_offset_areas, METHOD(1, NV097_SET_POLY_OFFSET_FILL_ENABLE), enable);
	g_render_states[_rs_z_bias] = value;
}

// Sets how many samples the back buffer has for a pixel (a k_samples_ number); see d3d_update_scale.
// @retail 0x3f5a60
void __stdcall D3DDevice_SetRenderState_MultiSampleMode(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_multisample_mode] = value;
	if (device->render_target == device->back_buffer)
		d3d_update_scale(device, 0);
}

// Sets how many samples every other render target has for a pixel (a k_samples_ number). A swizzled one always has one, whatever is set.
// @retail 0x3f5a90
void __stdcall D3DDevice_SetRenderState_MultiSampleRenderTargetMode(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_target_multisample_mode] = value;
	if (device->render_target != device->back_buffer)
		d3d_update_scale(device, 0);
}

// Switches antialiasing. If the target has several samples for a pixel, the viewport moves by half a pixel with it.
// @retail 0x3f5ac0
void __stdcall D3DDevice_SetRenderState_MultiSampleAntiAlias(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_antialias] = value;
	d3d_load_pass_through_program(device);
	d3d_send_antialiasing(device);
	push_dword *push = begin_push(device);
	device->put = d3d_push_viewport(device, push);
}

// Sets which samples are written.
// @retail 0x3f5b00
void __stdcall D3DDevice_SetRenderState_MultiSampleMask(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_multisample_mask] = value;
	d3d_send_antialiasing(device);
}

// Sets how alpha becomes a mask of samples.
// @retail 0x3f5b20
void __stdcall D3DDevice_SetRenderState_SampleAlpha(dword value)
{
	s_device *device = g_current_device;
	g_render_states[_rs_sample_alpha] = value;
	d3d_send_antialiasing(device);
}

// Sets the logic operation between old and new pixel; 0 = none.
// @retail 0x3f5b40
void __stdcall D3DDevice_SetRenderState_LogicOp(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	if (value == 0)
	{
		push_1(push, METHOD(1, NV097_SET_LOGIC_OP_ENABLE), value);
		push += 2;
	}
	else
	{
		push_2(push, METHOD(2, NV097_SET_LOGIC_OP_ENABLE), 1, value);
		push += 3;
	}
	device->put = push;
	g_render_states[_rs_logic_operation] = value;
}

// Sets how polygons are filled: points, lines or area. The back gets its own mode only with two-sided lighting.
// @retail 0x3f5ba0
void __stdcall D3DDevice_SetRenderState_FillMode(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	dword back = g_render_states[_rs_back_fill_mode];
	if (g_render_states[_rs_two_sided] == 0)
		back = value;
	push_2(push, METHOD(2, NV097_SET_FRONT_POLYGON_MODE), value, back);
	device->put = push + 3;
	g_render_states[_rs_fill_mode] = value;
}

// Sets how the backs of polygons are filled.
// @retail 0x3f5bf0
void __stdcall D3DDevice_SetRenderState_BackFillMode(dword value)
{
	g_render_states[_rs_back_fill_mode] = value;
	D3DDevice_SetRenderState_FillMode(g_render_states[_rs_fill_mode]);
}

// Switches the lighting of the backs, with material and colors of their own.
// @retail 0x3f5c10
void __stdcall D3DDevice_SetRenderState_TwoSidedLighting(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_LIGHT_TWO_SIDE_ENABLE), value);
	device->put = push + 2;
	if (value != 0)
		g_changes |= k_changed_lighting | k_changed_light_colors;
	g_render_states[_rs_two_sided] = value;
	D3DDevice_SetRenderState_FillMode(g_render_states[_rs_fill_mode]);
}

// Sets how many matrices a vertex is blended from.
// @retail 0x3f5c70
void __stdcall D3DDevice_SetRenderState_VertexBlend(dword value)
{
	s_device *device = g_current_device;
	g_changes |= k_changed_matrices;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_SKIN_MODE), value);
	device->put = push + 2;
	g_render_states[_rs_vertex_blend] = value;
}

// Sets which program (k_program_) each texture stage of the pixel shader runs, 5 bits for each stage.
// @retail 0x3f5cc0
void __stdcall d3d_set_state_texture_programs(dword value)
{
	g_current_device->texture_programs = value;
	g_changes |= k_changed_texture_programs;
	g_render_states[_rs_texture_programs] = value;
}

// Sets a render state that is one command with one value. The caller keeps the copy in g_render_states.
// @asm 0x3f5cf0
// @retail 0x3f5cf0
ASSEMBLY void __fastcall D3DDevice_SetRenderState_Simple(dword header, dword value)
{
	__asm
	{
again:
		mov eax, [g_device]
		add eax, 8          // two dwords from `put` on
		cmp eax, [g_device + 4]     // `limit`
		jae full
		mov [g_device], eax
		mov [eax - 8], ecx
		mov [eax - 4], edx
		ret
full:
		push edx
		push ecx
		call D3DDevice_MakeSpace
		pop ecx
		pop edx
		jmp again
	}
}

// Sets where a stage gets its coordinates: from a set of the vertex, whose number is the low half, or generated ones (k_coordinates_from_..), which
// the high half chooses.
// @retail 0x3f5d20
void __stdcall D3DDevice_SetTextureStageState_TexCoordIndex(dword stage, dword value)
{
	s_device *device = g_current_device;
	g_stage_states[stage][_ts_coordinates] = value;
	int uses_normal = 0;
	dword generated = 0;
	dword source = value;
	push_dword *push = begin_push(device);
	dword mode = value & k_coordinates_generated;
	if (mode != 0)
	{
		push[0] = METHOD(1, NV097_SET_VERTEX_DATA4UB + _element_coordinates * 4) + stage * 4;
		push[1] = 0xff000000;      // 0, 0, 0, 1 as long as no stream gives the coordinates
		push += 2;
		source = stage;
		switch (mode)
		{
		case k_coordinates_from_normal:
			uses_normal = 1;
			generated = NV097_SET_TEXGEN_NORMAL_MAP;
			break;
		case k_coordinates_from_reflection:
			uses_normal = 1;
			generated = NV097_SET_TEXGEN_REFLECTION_MAP;
			break;
		case k_coordinates_from_position:
			generated = NV097_SET_TEXGEN_EYE_LINEAR;
			break;
		case k_coordinates_from_object:
			generated = NV097_SET_TEXGEN_OBJECT_LINEAR;
			break;
		default:
			NOT_REACHED;
		}
	}
	g_vertex_elements[_element_coordinates + stage] = source + _element_coordinates;
	push[0] = METHOD(3, NV097_SET_TEXGEN_S) + stage * 16;
	push[1] = generated;
	push[2] = generated;
	push[3] = generated;
	device->put = push + 4;
	if (device->normal_stages == 0 && uses_normal != 0)
		g_changes |= k_changed_matrices;      // from now on the chip needs the matrix for normals too, see d3d_send_matrices
	dword bit = 1 << stage;
	device->normal_stages = (device->normal_stages & ~bit) | uses_normal << stage;
	g_changes |= k_changed_textures | k_changed_shader | k_changed_texture_matrices;
}

// Sets a value of a stage's bump environment (matrix, scale, offset). Without a pixel shader the stage after it uses the
// value, so it goes there; the first unit of the chip has none. What belongs to no unit (stage 0 with a pixel shader, stage 3 without) is only kept.
// @retail 0x3f5e30
void __stdcall D3DDevice_SetTextureStageState_BumpEnv(dword stage, dword state, dword value)
{
	s_device *device = g_current_device;
	dword unit = device->pixel_shader != 0 ? stage : stage + 1;
	if (unit & 3)       // neither 0 nor 4
	{
		push_dword *push = begin_push(device);
		push[0] = METHOD(1, NV097_SET_TEXTURE_SET_BUMP_ENV_MAT - _ts_bump_matrix * 4) + STAGE_METHODS(unit) + state * 4;
		push[1] = value;
		device->put = push + 2;
	}
	g_stage_states[stage][state] = value;
}

// Sets the color outside of a texture. It goes to the chip as it is.
// @retail 0x3f5ea0
void __stdcall D3DDevice_SetTextureStageState_BorderColor(dword stage, dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_TEXTURE_BORDER_COLOR) + STAGE_METHODS(stage);
	push[1] = value;
	device->put = push + 2;
	g_stage_states[stage][_ts_border_color] = value;
}

// Sets the color that counts as transparent.
// @retail 0x3f5ef0
void __stdcall D3DDevice_SetTextureStageState_ColorKeyColor(dword stage, dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_COLOR_KEY_COLOR) + stage * 4;
	push[1] = value;
	device->put = push + 2;
	g_stage_states[stage][_ts_color_key] = value;
}

// Sets any texture stage state by number: most are only kept and marked for the next draw, four kinds go to the chip at once. Number 31, which no
// state has, does nothing.
// @retail 0x3f5f30
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value)
{
	if ((int)state < _ts_color_operation)
	{
		g_changes |= CHANGED_TEXTURE(stage);
		g_stage_states[stage][state] = value;
	}
	else if (state == _ts_color_operation)
	{
		g_changes |= value < _op_bump ? k_changed_combiners : k_changed_combiners | k_changed_texture_programs | k_changed_textures;
		g_stage_states[stage][_ts_color_operation] = value;
	}
	else if ((int)state < _ts_bump_matrix)
	{
		g_changes |= g_changes_of_stage_states[state];
		g_stage_states[stage][state] = value;
	}
	else if (state == _ts_coordinates)
		D3DDevice_SetTextureStageState_TexCoordIndex(stage, value);
	else if (state == _ts_border_color)
		D3DDevice_SetTextureStageState_BorderColor(stage, value);
	else if (state == _ts_color_key)
		D3DDevice_SetTextureStageState_ColorKeyColor(stage, value);
	else if ((int)state <= _ts_bump_offset)
		D3DDevice_SetTextureStageState_BumpEnv(stage, state, value);
}

struct s_bump_environment { dword values[6]; };     // the four of the matrix, scale, offset
CHECK_SIZE(s_bump_environment, 0x18);

// Writes the bump environments of three stages again, because a pixel shader shifts them by one unit. Returns the next free
// place.
// @retail 0x3f5ff0
push_dword *__stdcall d3d_push_bump_environments(push_dword *push, s_device *device)
{
	dword stage = device->pixel_shader != 0;
	for (dword i = 0; i <= 2; i++)
	{
		push[0] = METHOD(6, NV097_SET_TEXTURE_SET_BUMP_ENV_MAT + STAGE_METHODS(1)) + STAGE_METHODS(i);
		*(s_bump_environment *)(push + 1) = *(s_bump_environment *)&g_stage_states[stage][_ts_bump_matrix];
		push += 7;
		stage++;
	}
	return push;
}

struct s_vector4 { float x, y, z, w; };
CHECK_SIZE(s_vector4, 0x10);

// Finds where the viewport begins in the target, in the target's pixels; with antialiasing half a pixel earlier.
__forceinline void viewport_origin(const s_device *device, float &x, float &y)
{
	x = (float)device->viewport_x * device->scale_x + device->offset_x;
	y = (float)device->viewport_y * device->scale_y + device->offset_y;
	if (is_antialiased(device))
	{
		x -= 0.5f;
		y -= 0.5f;
	}
}

// Calculates offset and scale that turn the projected position into pixels of the target and values of the depth buffer.
// @retail 0x3f6060
void __stdcall d3d_viewport_transform(s_vector4 *offset, s_vector4 *scale)
{
	s_device *device = g_current_device;
	float x, y;
	viewport_origin(device, x, y);
	float half_width = (float)device->viewport_width * device->scale_x * 0.5f;
	float half_height = (float)device->viewport_height * device->scale_y * -0.5f;
	float depth = (device->viewport_far - device->viewport_near) * device->depth_scale;
	float near_depth = device->viewport_near * device->depth_scale;
	offset->x = half_width + x;
	float upper = -half_height;      // the scale is negative: y goes down on the screen
	offset->y = upper + y;
	offset->z = near_depth;
	offset->w = 0.0f;
	scale->x = half_width;
	scale->y = half_height;
	scale->z = depth;
	scale->w = 0.0f;
}

// Calculates the range of depths that is drawn when the depth test goes by w.
__forceinline void clip_by_w(const s_device *device, float &near_z, float &far_z)
{
	near_z = device->inverse_far_w * device->near_w * device->depth_scale;
	far_z = device->depth_scale;
}

// Writes the viewport and the range of depths outside of which is clipped, which it calculates if the title has not set one. For programs and
// transformed vertices the viewport is an offset and a scale (nothing if the title does not want them: k_constants_no_viewport); for the fixed
// pipeline only an offset, because d3d_update_projection puts the scale into the matrix. Returns the next free place.
// @retail 0x3f6190
push_dword *__stdcall d3d_push_viewport(s_device *device, push_dword *push)
{
	if (device->vertex_shader->flags & (k_shader_transformed | k_shader_program))
	{
		// programs and transformed vertices
		s_vector4 scale, offset;
		d3d_viewport_transform(&offset, &scale);
		if (!(device->flags & k_device_no_viewport_constants))
		{
			push_vector(push, METHOD(4, NV097_SET_VIEWPORT_OFFSET), &offset.x);
			push_vector(push + 5, METHOD(4, NV097_SET_VIEWPORT_SCALE), &scale.x);
			push += 10;
		}
		if (!(device->clip_flags & k_clip_program_given))
		{
			if (g_render_states[_rs_depth_test] == k_depth_test_by_w)
			{
				clip_by_w(device, device->program_clip_near, device->program_clip_far);
			}
			else
			{
				device->program_clip_near = 0.0f;
				device->program_clip_far = device->depth_scale;
			}
		}
		return push_2_floats(push, METHOD(2, NV097_SET_CLIP_MIN), device->program_clip_near, device->program_clip_far);
	}
	else
	{
		// the fixed pipeline
		float x, y;
		viewport_origin(device, x, y);
		push[0] = METHOD(4, NV097_SET_VIEWPORT_OFFSET);
		((float *)push)[1] = x;
		((float *)push)[2] = y;
		((float *)push)[3] = 0.0f;
		((float *)push)[4] = 0.0f;
		push += 5;
		if (!(device->clip_flags & k_clip_fixed_given))
		{
			if (g_render_states[_rs_depth_test] == k_depth_test_by_w)
			{
				clip_by_w(device, device->fixed_clip_near, device->fixed_clip_far);
			}
			else
			{
				device->fixed_clip_near = device->viewport_near * device->depth_scale;
				device->fixed_clip_far = device->viewport_far * device->depth_scale;
			}
		}
		return push_2_floats(push, METHOD(2, NV097_SET_CLIP_MIN), device->fixed_clip_near, device->fixed_clip_far);
	}
}

// Writes the 3-D control word: depth as float, depth by w, conversion from YUV. Returns the next free place.
// @retail 0x3f6390
push_dword *__stdcall d3d_push_control(push_dword *push, s_device *device)
{
	dword mode = NV097_SET_CONTROL0_TEXTURE_PERSPECTIVE | NV097_SET_CONTROL0_STENCIL_WRITE;
	if (g_render_states[_rs_yuv] != 0)
		mode |= NV097_SET_CONTROL0_CRYCB_TO_RGB;
	if (g_render_states[_rs_depth_test] == k_depth_test_by_w)
		mode |= NV097_SET_CONTROL0_Z_PERSPECTIVE;
	if (device->depth_buffer != 0)
	{
		dword format = device->depth_buffer->format_code();
		if (format == k_format_f16 || format == k_format_f24s8 || format == k_format_linear_f16 || format == k_format_linear_f24s8)
			mode |= NV097_SET_CONTROL0_Z_FORMAT_FLOAT;
	}
	push_1(push, METHOD(1, NV097_SET_CONTROL0), mode);
	return push + 2;
}

// Sends the switch of antialiasing, the use of alpha and the mask of samples.
// @retail 0x3f63f0
void __stdcall d3d_send_antialiasing(s_device *device)
{
	dword mode = g_render_states[_rs_multisample_mask] << 16 | g_render_states[_rs_sample_alpha];
	if (is_antialiased(device))
		mode |= NV097_SET_ANTI_ALIASING_CONTROL_ENABLE;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_ANTI_ALIASING_CONTROL), mode);
	device->put = push + 2;
}

// Writes three render states into two debug registers of the chip. The push buffer waits until the chip is idle; then two software commands
// write one register each.
// @retail 0x3f6440
void __stdcall d3d_send_depth_bits()
{
	s_device *device = g_current_device;
	device->miniport.debug_registers[k_debug_depth] &= ~k_debug_depth_keep_uncompressed;
	if (g_render_states[_rs_keep_uncompressed] != 0)
		device->miniport.debug_registers[k_debug_depth] |= k_debug_depth_keep_uncompressed;
	// 0x10000000 goes too, though nothing sets it
	device->miniport.debug_registers[k_debug_depth_2] &= ~(k_debug_depth_2_read | k_debug_depth_2_always_read | 0x10000000);
	if (g_render_states[_rs_depth_always_read] != 0)
		device->miniport.debug_registers[k_debug_depth_2] |= k_debug_depth_2_always_read;
	if (g_render_states[_rs_depth_read] != 0)
		device->miniport.debug_registers[k_debug_depth_2] |= k_debug_depth_2_read;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
	push_2(push + 2, METHOD(2, NV097_SET_ZSTENCIL_CLEAR_VALUE), k_register_debug_depth, device->miniport.debug_registers[k_debug_depth]);
	push_1(push + 5, METHOD(1, NV097_NO_OPERATION), k_command_write_register);
	push_2(push + 7, METHOD(2, NV097_SET_ZSTENCIL_CLEAR_VALUE), k_register_debug_depth_2, device->miniport.debug_registers[k_debug_depth_2]);
	push_1(push + 10, METHOD(1, NV097_NO_OPERATION), k_command_write_register);
	device->put = push + 12;
}

// Calculates scale and size of the render target again, after another target, sample mode or back buffer scale, and sends what depends on them. Then
// sets the viewport; with null the old one stays, but even then the scissors are taken away.
// @retail 0x3f6520
void __stdcall d3d_update_scale(s_device *device, const s_viewport *viewport)
{
	float scale_x, scale_y;
	dword width, height, samples;
	// the part of the target that is used, and its scale: of the back buffer what D3DDevice_SetBackBufferScale says, else all of it
	if (device->render_target == device->back_buffer)
	{
		float x = device->buffer_scale_x;
		float y = device->buffer_scale_y;
		samples = g_render_states[_rs_multisample_mode];
		dword wanted_width = d3d_float_to_int((float)device->front_buffer->width() * x + 0.5f);
		dword wanted_height = d3d_float_to_int((float)device->front_buffer->height() * y + 0.5f);
		scale_x = x;
		scale_y = y;
		dword w = MIN(wanted_width, device->back_buffer->width());
		width = w;
		dword h = MIN(wanted_height, device->back_buffer->height());
		height = h;
	}
	else
	{
		scale_x = 1.0f;
		scale_y = 1.0f;
		samples = g_render_states[_rs_target_multisample_mode];
		s_surface *target = device->render_target;
		dword w = target->width();
		width = w;
		dword h = target->height();
		height = h;
	}
	// Until here sizes and scale count samples. With two samples for a pixel the chip counts pairs side by side, so the scale is halved, and the
	// width too, rounded up; with four samples the same goes for the height. A swizzled target has no more than one
	dword format = device->target_format;
	dword flags = device->flags;
	flags &= ~k_device_samples;
	device->flags = flags;
	if (samples != k_samples_one && !(format & NV097_SET_SURFACE_FORMAT_SWIZZLE))
	{
		device->flags = flags | k_device_samples;
		scale_x *= 0.5f;
		width = (width + 1) >> 1;
		if (samples == k_samples_four)
		{
			scale_y *= 0.5f;
			height = (height + 1) >> 1;
			format |= NV097_SET_SURFACE_FORMAT_FOUR_SAMPLES;
		}
		else
			format |= NV097_SET_SURFACE_FORMAT_TWO_SAMPLES;
	}
	device->scale_x = scale_x;
	device->scale_y = scale_y;
	device->target_width = width;
	device->target_height = height;
	float scale = scale_x < scale_y ? scale_x : scale_y;
	push_dword *start = begin_push(device);
	push_1(start, METHOD(1, NV097_SET_SURFACE_FORMAT), format);
	push_dword *push = start + 2;
	// the level of detail, the points and the width of lines depend on the scale
	if (device->scale != scale)
	{
		device->scale = scale;
		device->detail_bias = g_detail_biases[d3d_float_to_int(scale + scale + 0.5f)];
		g_changes |= k_changed_textures | k_changed_points;
		dword line = chip_line_width(as_float(g_render_states[_rs_line_width]) * scale);
		push_1(push, METHOD(1, NV097_SET_LINE_WIDTH), line);
		push += 2;
	}
	device->put = push;
	d3d_send_antialiasing(device);
	if (device->vertex_shader->flags & k_shader_transformed)
		d3d_load_pass_through_program(device);
	D3DDevice_SetViewport(viewport);
}

// The render states that have a function of their own, from k_first_function_state on.
extern void (__stdcall *const g_render_state_functions[])(dword) =
{
	d3d_set_state_texture_programs, D3DDevice_SetRenderState_VertexBlend, D3DDevice_SetRenderState_FogColor,
		D3DDevice_SetRenderState_FillMode, D3DDevice_SetRenderState_BackFillMode, D3DDevice_SetRenderState_TwoSidedLighting,
	D3DDevice_SetRenderState_NormalizeNormals, D3DDevice_SetRenderState_ZEnable, D3DDevice_SetRenderState_StencilEnable,
		D3DDevice_SetRenderState_StencilFail, D3DDevice_SetRenderState_FrontFace, D3DDevice_SetRenderState_CullMode,
	D3DDevice_SetRenderState_TextureFactor, D3DDevice_SetRenderState_ZBias, D3DDevice_SetRenderState_LogicOp,
		D3DDevice_SetRenderState_EdgeAntiAlias, D3DDevice_SetRenderState_MultiSampleAntiAlias, D3DDevice_SetRenderState_MultiSampleMask,
	D3DDevice_SetRenderState_MultiSampleMode, D3DDevice_SetRenderState_MultiSampleRenderTargetMode, D3DDevice_SetRenderState_ShadowFunc,
		D3DDevice_SetRenderState_LineWidth, D3DDevice_SetRenderState_SampleAlpha, D3DDevice_SetRenderState_Dxt1NoiseEnable,
	D3DDevice_SetRenderState_YuvEnable, D3DDevice_SetRenderState_OcclusionCullEnable, D3DDevice_SetRenderState_StencilCullEnable,
		D3DDevice_SetRenderState_RopZCmpAlwaysRead, D3DDevice_SetRenderState_RopZRead, D3DDevice_SetRenderState_DoNotCullUncompressed,
};
