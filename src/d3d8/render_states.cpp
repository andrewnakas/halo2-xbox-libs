// Creating the device; then the render states and the texture stage states, each of which writes its method and value to the push buffer and keeps
// a copy. Begin with D3DDevice_SetRenderState_FogColor, the pattern of all others. d3d_push_viewport and d3d_update_scale stand here because
// some states change them: where the picture lies in the render target, and how large one of the title's pixels is there.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

HRESULT __stdcall d3d_open_device(s_device *device, const s_parameters *parameters);

// Makes the only device: chooses the usual sizes of the push buffer if the title has set none, and opens the device. On failure
// everything is closed again and the error is returned; `result` is then null.
// @retail 0x3f5240
HRESULT __stdcall Direct3D_CreateDevice(dword adapter, dword type, void *window, dword flags, const s_parameters *parameters, s_device **result)
{
	if (g_push_buffer_size == 0)
		g_push_buffer_size = 512 * 1024;
	if (g_segment_size == 0)
		g_segment_size = 32 * 1024;
	g_current_device = &g_device;
	g_device_created = 1;
	g_device.flags |= flags & DEVICE_NO_COPIES;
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
	g_render_states[RS_EDGE_ANTIALIAS] = value;
}

// Sets how depths are compared when a depth texture is read as a shadow.
// @retail 0x3f5330
void __stdcall D3DDevice_SetRenderState_ShadowFunc(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_SHADOW_DEPTH_FUNC), value - 0x200);     // the public numbers begin at 0x200, those of the chip at 0
	device->put = push + 2;
	g_render_states[RS_SHADOW_FUNCTION] = value;
}

// Sets the color of the fog; the chip wants red and blue exchanged.
// @retail 0x3f5370
void __stdcall D3DDevice_SetRenderState_FogColor(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_FOG_COLOR), EXCHANGE_RED_BLUE(value));
	device->put = push + 2;
	g_render_states[RS_FOG_COLOR] = value;
}

// Sets which side of the triangles is not drawn: 0 = both are drawn, else the winding of those that are left out. The chip
// wants to hear front or back, which depends on the front face.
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
		push_1(push + 2, METHOD(1, NV097_SET_CULL_FACE), NV097_SET_CULL_FACE_V_FRONT + (value != g_render_states[RS_FRONT_FACE]));
		push += 4;
	}
	device->put = push;
	g_render_states[RS_CULL_MODE] = value;
}

// Sets which winding is the front, and sends the cull mode again, which depends on it.
// @retail 0x3f5450
void __stdcall D3DDevice_SetRenderState_FrontFace(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_FRONT_FACE), value);
	device->put = push + 2;
	g_render_states[RS_FRONT_FACE] = value;
	D3DDevice_SetRenderState_CullMode(g_render_states[RS_CULL_MODE]);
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
	g_changes |= CHANGED_MATRICES;
	g_render_states[RS_NORMALIZE] = value;
}

// Sets the depth test: 0 = off, 1 = by z, 2 = by w. Without a depth buffer it stays off in the chip. A change from or to w
// changes the projection too.
// @retail 0x3f54f0
void __stdcall D3DDevice_SetRenderState_ZEnable(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_DEPTH_TEST_ENABLE), value != 0 && device->depth_buffer != 0 ? 1 : 0);
	push_1(push + 2, METHOD(1, NV097_SET_ZMIN_MAX_CONTROL), g_render_states[RS_DEPTH_CLIP]);
	device->put = push + 4;
	dword old = g_render_states[RS_DEPTH_TEST];
	g_render_states[RS_DEPTH_TEST] = value;
	if (old == DEPTH_TEST_BY_W || value == DEPTH_TEST_BY_W)
	{
		d3d_update_projection();
		d3d_load_pass_through_program(device);
		push = begin_push(device);
		push = d3d_push_control(push, device);
		push = d3d_push_viewport(device, push);
		device->put = push;
	}
}

// what lets the chip skip whole blocks of pixels. Not by depth if a failed stencil test changes the stencil value, which must not be skipped.
__forceinline dword stencil_mode()
{
	dword mode = 0;
	if (g_render_states[RS_STENCIL_CULL] != 0)
		mode = OCCLUDE_BY_STENCIL;
	if (g_render_states[RS_OCCLUSION_CULL] != 0 && (g_render_states[RS_STENCIL] == 0 || g_render_states[RS_STENCIL_FAIL] == NV097_SET_STENCIL_OP_V_KEEP))
		mode |= OCCLUDE_BY_DEPTH;
	return mode;
}

// Switches the stencil test, which stays off in the chip without a depth buffer.
// @retail 0x3f5590
void __stdcall D3DDevice_SetRenderState_StencilEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_STENCIL] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), stencil_mode());
	push_1(push + 2, METHOD(1, NV097_SET_STENCIL_TEST_ENABLE), value != 0 && device->depth_buffer != 0 ? 1 : 0);
	device->put = push + 4;
}

// Sets what happens to the stencil value where the test fails. Occlusion culling depends on it.
// @retail 0x3f5640
void __stdcall D3DDevice_SetRenderState_StencilFail(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_STENCIL_FAIL] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), stencil_mode());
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
	g_render_states[RS_TEXTURE_FACTOR] = value;
}

// Sets the width of lines, a float in pixels. The chip gets eighths of a pixel, at most 511.
// @retail 0x3f5730
void __stdcall D3DDevice_SetRenderState_LineWidth(dword value)
{
	s_device *device = g_current_device;
	dword width = d3d_float_to_int(as_float(value) * device->scale * 8.0f + 0.5f);
	if (width > 511)
		width = 511;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_LINE_WIDTH), width);
	device->put = push + 2;
	g_render_states[RS_LINE_WIDTH] = value;
}

// Switches the noise that hides the coarse colors of DXT1 textures. It is used only for targets of 32 bits a pixel, and is
// switched by a software command.
// @retail 0x3f57a0
void __stdcall D3DDevice_SetRenderState_Dxt1NoiseEnable(dword value)
{
	s_device *device = g_current_device;
	dword enable = 0;
	if ((g_format_properties[device->render_target->format_code()] & PROPERTY_BITS) == 32)
		enable = value;
	if (enable != (device->flags & DEVICE_NOISE))
	{
		device->flags ^= DEVICE_NOISE;
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
		push_1(push + 2, METHOD(1, NV097_NO_OPERATION), COMMAND(COMMAND_NOISE, enable));
		device->put = push + 4;
	}
	g_render_states[RS_NOISE] = value;
}

// Switches the conversion of textures from YUV to RGB.
// @retail 0x3f5830
void __stdcall D3DDevice_SetRenderState_YuvEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_YUV] = value;
	push_dword *push = begin_push(device);
	device->put = d3d_push_control(push, device);
}

// Allows the chip to skip blocks of pixels that lie behind others.
// @retail 0x3f5870
void __stdcall D3DDevice_SetRenderState_OcclusionCullEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_OCCLUSION_CULL] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), stencil_mode());
	device->put = push + 2;
}

// Allows the chip to skip blocks of pixels by their stencil values.
// @retail 0x3f58e0
void __stdcall D3DDevice_SetRenderState_StencilCullEnable(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_STENCIL_CULL] = value;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_OCCLUDE_ZSTENCIL_EN), stencil_mode());
	device->put = push + 2;
}

// Sets one of three debug bits of the depth unit; see d3d_send_depth_bits. What the chip does with them is known only by the public names.
// @retail 0x3f5950
void __stdcall D3DDevice_SetRenderState_RopZCmpAlwaysRead(dword value)
{
	g_render_states[RS_DEPTH_ALWAYS_READ] = value;
	d3d_send_depth_bits();
}

// Sets the second of these bits.
// @retail 0x3f5970
void __stdcall D3DDevice_SetRenderState_RopZRead(dword value)
{
	g_render_states[RS_DEPTH_READ] = value;
	d3d_send_depth_bits();
}

// Sets the third of these bits.
// @retail 0x3f5990
void __stdcall D3DDevice_SetRenderState_DoNotCullUncompressed(dword value)
{
	g_render_states[RS_KEEP_UNCOMPRESSED] = value;
	d3d_send_depth_bits();
}

// a state below FIRST_MARKED_STATE whose method the caller knows
__forceinline void set_simple(dword state, dword method, dword value)
{
	D3DDevice_SetRenderState_Simple(method, value);
	g_render_states[state] = value;
}

// Moves polygons towards the viewer, so that decals win over the surface below them; 0 = off. Slope and distance of the offset
// follow from the one number.
// @retail 0x3f59b0
void __stdcall D3DDevice_SetRenderState_ZBias(dword value)
{
	dword enable = value != 0;
	float units = -(float)value;
	float slope = units * 0.25f;
	set_simple(RS_OFFSET_SLOPE, METHOD(1, NV097_SET_POLYGON_OFFSET_SCALE_FACTOR), as_dword(slope));
	set_simple(RS_OFFSET_UNITS, METHOD(1, NV097_SET_POLYGON_OFFSET_BIAS), as_dword(units));
	set_simple(RS_OFFSET_POINTS, METHOD(1, NV097_SET_POLY_OFFSET_POINT_ENABLE), enable);
	set_simple(RS_OFFSET_LINES, METHOD(1, NV097_SET_POLY_OFFSET_LINE_ENABLE), enable);
	set_simple(RS_OFFSET_AREAS, METHOD(1, NV097_SET_POLY_OFFSET_FILL_ENABLE), enable);
	g_render_states[RS_Z_BIAS] = value;
}

// Sets how many samples the back buffer has for a pixel (a SAMPLES_ number).
// @retail 0x3f5a60
void __stdcall D3DDevice_SetRenderState_MultiSampleMode(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_MULTISAMPLE_MODE] = value;
	if (device->render_target == device->back_buffer)
		d3d_update_scale(device, 0);
}

// The same for all other render targets.
// @retail 0x3f5a90
void __stdcall D3DDevice_SetRenderState_MultiSampleRenderTargetMode(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_TARGET_MULTISAMPLE_MODE] = value;
	if (device->render_target != device->back_buffer)
		d3d_update_scale(device, 0);
}

// Switches antialiasing. The viewport moves by half a pixel with it.
// @retail 0x3f5ac0
void __stdcall D3DDevice_SetRenderState_MultiSampleAntiAlias(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_ANTIALIAS] = value;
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
	g_render_states[RS_MULTISAMPLE_MASK] = value;
	d3d_send_antialiasing(device);
}

// Sets how alpha becomes a mask of samples.
// @retail 0x3f5b20
void __stdcall D3DDevice_SetRenderState_SampleAlpha(dword value)
{
	s_device *device = g_current_device;
	g_render_states[RS_SAMPLE_ALPHA] = value;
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
	g_render_states[RS_LOGIC_OPERATION] = value;
}

// Sets how polygons are filled: points, lines or area. The back gets its own mode only with two-sided lighting.
// @retail 0x3f5ba0
void __stdcall D3DDevice_SetRenderState_FillMode(dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	dword back = g_render_states[RS_BACK_FILL_MODE];
	if (g_render_states[RS_TWO_SIDED] == 0)
		back = value;
	push_2(push, METHOD(2, NV097_SET_FRONT_POLYGON_MODE), value, back);
	device->put = push + 3;
	g_render_states[RS_FILL_MODE] = value;
}

// Sets how the backs of polygons are filled.
// @retail 0x3f5bf0
void __stdcall D3DDevice_SetRenderState_BackFillMode(dword value)
{
	g_render_states[RS_BACK_FILL_MODE] = value;
	D3DDevice_SetRenderState_FillMode(g_render_states[RS_FILL_MODE]);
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
		g_changes |= CHANGED_LIGHTING | CHANGED_LIGHT_COLORS;
	g_render_states[RS_TWO_SIDED] = value;
	D3DDevice_SetRenderState_FillMode(g_render_states[RS_FILL_MODE]);
}

// Sets how many matrices a vertex is blended from.
// @retail 0x3f5c70
void __stdcall D3DDevice_SetRenderState_VertexBlend(dword value)
{
	s_device *device = g_current_device;
	g_changes |= CHANGED_MATRICES;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_SKIN_MODE), value);
	device->put = push + 2;
	g_render_states[RS_VERTEX_BLEND] = value;
}

// Sets which program (PROGRAM_) each texture stage of the pixel shader runs, 5 bits for each stage.
// @retail 0x3f5cc0
void __stdcall d3d_set_state_texture_programs(dword value)
{
	g_current_device->texture_programs = value;
	g_changes |= CHANGED_TEXTURE_PROGRAMS;
	g_render_states[RS_TEXTURE_PROGRAMS] = value;
}

// Sets a render state that is one method and one value for the chip; `method` is the whole header. The caller keeps the copy.
// @asm 0x3f5cf0
// @retail 0x3f5cf0
ASSEMBLY void __fastcall D3DDevice_SetRenderState_Simple(dword method, dword value)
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

// Sets where a stage gets its coordinates: one of the vertex, or generated ones (normal, position or reflection), which the
// high half chooses.
// @retail 0x3f5d20
void __stdcall D3DDevice_SetTextureStageState_TexCoordIndex(dword stage, dword value)
{
	s_device *device = g_current_device;
	g_texture_coordinate_indices[stage][0] = value;
	int uses_normal = 0;
	dword generated = 0;
	dword source = value;
	push_dword *push = begin_push(device);
	dword mode = value & 0xffff0000;
	if (mode != 0)
	{
		push[0] = METHOD(1, NV097_SET_VERTEX_DATA4UB + ELEMENT_COORDINATES * 4) + stage * 4;
		push[1] = 0xff000000;      // 0, 0, 0, 1 as long as no stream gives the coordinates
		push += 2;
		source = stage;
		switch (mode)
		{
		case COORDINATES_FROM_NORMAL:
			uses_normal = 1;
			generated = NV097_SET_TEXGEN_NORMAL_MAP;
			break;
		case COORDINATES_FROM_REFLECTION:
			uses_normal = 1;
			generated = NV097_SET_TEXGEN_REFLECTION_MAP;
			break;
		case COORDINATES_FROM_POSITION:
			generated = NV097_SET_TEXGEN_EYE_LINEAR;
			break;
		case COORDINATES_FROM_OBJECT:
			generated = NV097_SET_TEXGEN_OBJECT_LINEAR;
			break;
		default:
			__assume(0);
		}
	}
	g_texture_vertex_elements[stage] = source + ELEMENT_COORDINATES;
	push[0] = METHOD(3, NV097_SET_TEXGEN_S) + stage * 16;
	push[1] = generated;
	push[2] = generated;
	push[3] = generated;
	device->put = push + 4;
	if (device->normal_stages == 0 && uses_normal != 0)
		g_changes |= CHANGED_MATRICES;
	dword bit = 1 << stage;
	device->normal_stages = (device->normal_stages & ~bit) | uses_normal << stage;
	g_changes |= CHANGED_TEXTURES | CHANGED_SHADER | CHANGED_TEXTURE_MATRICES;
}

// Sets a value of a stage's bump environment (matrix, scale, offset). Without a pixel shader the stage behind it uses the
// value, so it goes there; the first unit of the chip has none.
// @retail 0x3f5e30
void __stdcall D3DDevice_SetTextureStageState_BumpEnv(dword stage, dword state, dword value)
{
	s_device *device = g_current_device;
	dword unit = device->pixel_shader != 0 ? stage : stage + 1;
	if (unit & 3)       // neither 0 nor 4
	{
		push_dword *push = begin_push(device);
		push[0] = METHOD(1, NV097_SET_TEXTURE_SET_BUMP_ENV_MAT - TS_BUMP_MATRIX * 4) + (unit * 16 + state) * 4;
		push[1] = value;
		device->put = push + 2;
	}
	g_stage_states[stage][state] = value;
}

// Sets the color outside of a texture.
// @retail 0x3f5ea0
void __stdcall D3DDevice_SetTextureStageState_BorderColor(dword stage, dword value)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_TEXTURE_BORDER_COLOR) + stage * 64;
	push[1] = value;
	device->put = push + 2;
	g_stage_states[stage][TS_BORDER_COLOR] = value;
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
	g_stage_states[stage][TS_COLOR_KEY] = value;
}

// Sets any texture stage state by number: most are only kept and marked for the next draw, four kinds go to the chip at once.
// @retail 0x3f5f30
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value)
{
	if ((int)state < TS_COLOR_OPERATION)
	{
		g_changes |= CHANGED_TEXTURE(stage);
		g_stage_states[stage][state] = value;
	}
	else if (state == TS_COLOR_OPERATION)
	{
		g_changes |= value < OP_BUMP ? CHANGED_COMBINERS : CHANGED_COMBINERS | CHANGED_TEXTURE_PROGRAMS | CHANGED_TEXTURES;
		g_stage_states[stage][TS_COLOR_OPERATION] = value;
	}
	else if ((int)state < TS_BUMP_MATRIX)
	{
		g_changes |= g_changes_of_stage_states[state];
		g_stage_states[stage][state] = value;
	}
	else if (state == TS_COORDINATES)
		D3DDevice_SetTextureStageState_TexCoordIndex(stage, value);
	else if (state == TS_BORDER_COLOR)
		D3DDevice_SetTextureStageState_BorderColor(stage, value);
	else if (state == TS_COLOR_KEY)
		D3DDevice_SetTextureStageState_ColorKeyColor(stage, value);
	else if ((int)state <= TS_BUMP_OFFSET)
		D3DDevice_SetTextureStageState_BumpEnv(stage, state, value);
}

struct s_six { dword values[6]; };     // the four of the matrix, scale, offset

// Writes the bump environments of three stages again, because a pixel shader shifts them by one unit. Returns the next free
// place.
// @retail 0x3f5ff0
push_dword *__stdcall d3d_push_bump_environments(push_dword *push, s_device *device)
{
	dword stage = device->pixel_shader != 0;
	for (dword i = 0; i <= 2; i++)
	{
		push[0] = METHOD(6, NV097_SET_TEXTURE_SET_BUMP_ENV_MAT + 1 * 64) + i * 64;
		*(s_six *)(push + 1) = *(s_six *)&g_stage_states[stage][TS_BUMP_MATRIX];
		push += 7;
		stage++;
	}
	return push;
}

struct s_vector4 { float x, y, z, w; };

// Calculates offset and scale that turn the projected position into pixels and depth.
// @retail 0x3f6060
void __stdcall d3d_viewport_transform(s_vector4 *offset, s_vector4 *scale)
{
	s_device *device = g_current_device;
	float x = (float)device->viewport_x * device->scale_x + device->offset_x;
	float y = (float)device->viewport_y * device->scale_y + device->offset_y;
	if ((device->flags & DEVICE_SAMPLES) && g_render_states[RS_ANTIALIAS] != 0)
	{
		x -= 0.5f;
		y -= 0.5f;
	}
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

// Writes the viewport and the range of depths outside of which is clipped. Returns the next free place.
// @retail 0x3f6190
push_dword *__stdcall d3d_push_viewport(s_device *device, push_dword *push)
{
	if (device->vertex_shader->flags & (SHADER_TRANSFORMED | SHADER_PROGRAM))
	{
		s_vector4 scale, offset;
		d3d_viewport_transform(&offset, &scale);
		if (!(device->flags & DEVICE_OWN_CONSTANTS))
		{
			push_vector(push, METHOD(4, NV097_SET_VIEWPORT_OFFSET), &offset.x);
			push_vector(push + 5, METHOD(4, NV097_SET_VIEWPORT_SCALE), &scale.x);
			push += 10;
		}
		if (!(device->clip_flags & CLIP_PROGRAM_GIVEN))
		{
			if (g_render_states[RS_DEPTH_TEST] == DEPTH_TEST_BY_W)
			{
				device->program_clip_near = device->inverse_far_w * device->near_w * device->depth_scale;
				device->program_clip_far = device->depth_scale;
			}
			else
			{
				device->program_clip_near = 0.0f;
				device->program_clip_far = device->depth_scale;
			}
		}
		return push_two(push, METHOD(2, NV097_SET_CLIP_MIN), device->program_clip_near, device->program_clip_far);
	}
	else
	{
		float x = (float)device->viewport_x * device->scale_x + device->offset_x;
		float y = (float)device->viewport_y * device->scale_y + device->offset_y;
		if ((device->flags & DEVICE_SAMPLES) && g_render_states[RS_ANTIALIAS] != 0)
		{
			x -= 0.5f;
			y -= 0.5f;
		}
		push[0] = METHOD(4, NV097_SET_VIEWPORT_OFFSET);
		((float *)push)[1] = x;
		((float *)push)[2] = y;
		((float *)push)[3] = 0.0f;
		((float *)push)[4] = 0.0f;
		push += 5;
		if (!(device->clip_flags & CLIP_FIXED_GIVEN))
		{
			if (g_render_states[RS_DEPTH_TEST] == DEPTH_TEST_BY_W)
			{
				device->fixed_clip_near = device->inverse_far_w * device->near_w * device->depth_scale;
				device->fixed_clip_far = device->depth_scale;
			}
			else
			{
				device->fixed_clip_near = device->viewport_near * device->depth_scale;
				device->fixed_clip_far = device->viewport_far * device->depth_scale;
			}
		}
		return push_two(push, METHOD(2, NV097_SET_CLIP_MIN), device->fixed_clip_near, device->fixed_clip_far);
	}
}

// Writes the 3-D control word: depth as float, depth by w, conversion from YUV. Returns the next free place.
// @retail 0x3f6390
push_dword *__stdcall d3d_push_control(push_dword *push, s_device *device)
{
	dword mode = NV097_SET_CONTROL0_TEXTURE_PERSPECTIVE | NV097_SET_CONTROL0_STENCIL_WRITE;
	if (g_render_states[RS_YUV] != 0)
		mode = NV097_SET_CONTROL0_CRYCB_TO_RGB | NV097_SET_CONTROL0_TEXTURE_PERSPECTIVE | NV097_SET_CONTROL0_STENCIL_WRITE;
	if (g_render_states[RS_DEPTH_TEST] == DEPTH_TEST_BY_W)
		mode |= NV097_SET_CONTROL0_Z_PERSPECTIVE;
	if (device->depth_buffer != 0)
	{
		dword format = device->depth_buffer->format_code();
		if (format == FORMAT_F16 || format == FORMAT_F24S8 || format == FORMAT_LINEAR_F16 || format == FORMAT_LINEAR_F24S8)
			mode |= NV097_SET_CONTROL0_Z_FORMAT_FLOAT;
	}
	push_1(push, METHOD(1, NV097_SET_CONTROL0), mode);
	return push + 2;
}

// Sends the switch of antialiasing, the use of alpha and the mask of samples.
// @retail 0x3f63f0
void __stdcall d3d_send_antialiasing(s_device *device)
{
	dword mode = g_render_states[RS_MULTISAMPLE_MASK] << 16 | g_render_states[RS_SAMPLE_ALPHA];
	if ((device->flags & DEVICE_SAMPLES) && g_render_states[RS_ANTIALIAS] != 0)
		mode |= NV097_SET_ANTI_ALIASING_CONTROL_ENABLE;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_ANTI_ALIASING_CONTROL), mode);
	device->put = push + 2;
}

// Writes three render states into two debug registers of the chip. The push buffer does it by a software command, with the chip
// idle before and after.
// @retail 0x3f6440
void __stdcall d3d_send_depth_bits()
{
	s_device *device = g_current_device;
	device->miniport.debug_registers[DEBUG_DEPTH] &= ~DEBUG_DEPTH_KEEP_UNCOMPRESSED;
	if (g_render_states[RS_KEEP_UNCOMPRESSED] != 0)
		device->miniport.debug_registers[DEBUG_DEPTH] |= DEBUG_DEPTH_KEEP_UNCOMPRESSED;
	device->miniport.debug_registers[DEBUG_DEPTH_2] &= ~(DEBUG_DEPTH_2_READ | DEBUG_DEPTH_2_ALWAYS_READ | 0x10000000);
	if (g_render_states[RS_DEPTH_ALWAYS_READ] != 0)
		device->miniport.debug_registers[DEBUG_DEPTH_2] |= DEBUG_DEPTH_2_ALWAYS_READ;
	if (g_render_states[RS_DEPTH_READ] != 0)
		device->miniport.debug_registers[DEBUG_DEPTH_2] |= DEBUG_DEPTH_2_READ;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
	push_2(push + 2, METHOD(2, NV097_SET_ZSTENCIL_CLEAR_VALUE), REGISTER_DEBUG_DEPTH, device->miniport.debug_registers[DEBUG_DEPTH]);
	push_1(push + 5, METHOD(1, NV097_NO_OPERATION), COMMAND_WRITE_REGISTER);
	push_2(push + 7, METHOD(2, NV097_SET_ZSTENCIL_CLEAR_VALUE), REGISTER_DEBUG_DEPTH_2, device->miniport.debug_registers[DEBUG_DEPTH_2]);
	push_1(push + 10, METHOD(1, NV097_NO_OPERATION), COMMAND_WRITE_REGISTER);
	device->put = push + 12;
}

// Calculates scale and size of the render target anew, after another target, sample mode or back buffer scale, and sends what
// depends on them. `viewport` may be null, then the old one stays.
// @retail 0x3f6520
void __stdcall d3d_update_scale(s_device *device, void *viewport)
{
	float scale_x, scale_y;
	dword width, height, samples;
	if (device->render_target == device->back_buffer)
	{
		float x = device->buffer_scale_x;
		float y = device->buffer_scale_y;
		samples = g_render_states[RS_MULTISAMPLE_MODE];
		dword wanted_width = d3d_float_to_int((float)device->front_buffer->width() * x + 0.5f);
		dword wanted_height = d3d_float_to_int((float)device->front_buffer->height() * y + 0.5f);
		scale_x = x;
		scale_y = y;
		dword w = MINIMUM(wanted_width, device->back_buffer->width());
		width = w;
		dword h = MINIMUM(wanted_height, device->back_buffer->height());
		height = h;
	}
	else
	{
		scale_x = 1.0f;
		scale_y = 1.0f;
		samples = g_render_states[RS_TARGET_MULTISAMPLE_MODE];
		s_surface *target = device->render_target;
		dword w = target->width();
		width = w;
		dword h = target->height();
		height = h;
	}
	dword format = device->target_format;
	dword flags = device->flags;
	flags &= ~DEVICE_SAMPLES;
	device->flags = flags;
	if (samples != SAMPLES_ONE && !(format & NV097_SET_SURFACE_FORMAT_SWIZZLE))
	{
		device->flags = flags | DEVICE_SAMPLES;
		scale_x *= 0.5f;
		width = (width + 1) >> 1;
		if (samples == SAMPLES_FOUR)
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
	if (device->scale != scale)
	{
		device->scale = scale;
		device->detail_bias = g_detail_biases[d3d_float_to_int(scale + scale + 0.5f)];
		g_changes |= CHANGED_TEXTURES | CHANGED_POINTS;
		dword line = d3d_float_to_int(as_float(g_render_states[RS_LINE_WIDTH]) * scale * 8.0f + 0.5f);
		if (line > 511)
			line = 511;
		push_1(push, METHOD(1, NV097_SET_LINE_WIDTH), line);
		push += 2;
	}
	device->put = push;
	d3d_send_antialiasing(device);
	if (device->vertex_shader->flags & SHADER_TRANSFORMED)
		d3d_load_pass_through_program(device);
	D3DDevice_SetViewport(viewport);
}

// the render states that have a function of their own, from number 136 on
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
