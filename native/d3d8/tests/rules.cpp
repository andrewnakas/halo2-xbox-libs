// Send the commands of a small picture to the test. The device has a linear target and room for every command.
#include "d3d8_lib.h"
#include "values.h"
#include <assert.h>
#include <xboxkrnl/xboxkrnl.h>

extern "C" void D3DDevice_FlushVertexCache();
void d3d_send_texture_matrices(s_device *device);

// The scissor edges are exclusive in the call and inclusive in the chip's window registers.
static void rectangles(s_surface &target)
{
	const s_rectangle boxes[] = { { 13, 21, 77, 65 }, { 200, 99, 320, 175 } };
	g_device.target_width = 640;
	g_device.target_height = 480;
	D3DDevice_SetScissors(2, 1, boxes);
	D3DDevice_SetScissors(1, 0, boxes);

	// Only the intersection with the viewport is cleared. A linear RGB565 target uses 5, 6 and 5 bits.
	g_device.viewport_x = 20;
	g_device.viewport_y = 12;
	g_device.viewport_width = 200;
	g_device.viewport_height = 120;
	target.format = k_format_linear_r5g6b5 << 8;
	D3DDevice_Clear(2, boxes, k_clear_color | k_clear_depth, 0xffa05cf8, 1, 0);
}

// Matrix columns become rows. A projected three-component result puts the divisor in W.
static void transforms()
{
	dword matrix[4][4];
	for (int i = 0; i < 16; i++)
	{
		float value = i + 1;
		memcpy(&matrix[i / 4][i % 4], &value, sizeof(value));
		g_device.matrices[k_matrix_texture + 2][i] = value;
	}
	d3d_push_matrix(g_device.put, METHOD(16, NV097_SET_COMPOSITE_MATRIX), matrix);
	g_device.put += 17;
	s_shader shader = {};
	g_device.vertex_shader = &shader;
	D3DDevice_SetTextureStageState_TexCoordIndex(2, k_coordinates_from_object);
	g_stage_states[2][_ts_transform] = 3 | k_transform_projected;
	d3d_send_texture_matrices(&g_device);
	g_device.vertex_shader = 0;
}

extern "C"
{
	void Direct3D_SetPushBufferSize(dword, dword);
	void D3DDevice_SetIndices(s_resource *, dword);
	void D3DDevice_SetPixelShaderProgram(const dword *);
	void D3DDevice_SetVerticalBlankCallback(void (*)(void *));
	void D3DDevice_InsertCallback(dword, title_callback, dword);
	void D3DDevice_SetDepthClipPlanes(float, float, dword);
	HRESULT D3DDevice_GetDepthStencilSurface(s_surface **);
	s_surface *d3d_take_depth_buffer();
	void D3DDevice_GetBackBuffer(int, dword, s_surface **);
	s_surface *D3DDevice_GetBackBuffer2(int);
	void D3DDevice_GetViewport(s_viewport *);
	void D3DDevice_SetRenderStateNotInline(int, dword);
}
void LazySetState();
void d3d_set_vertex_shader(dword);
void d3d_set_stage_state(dword, dword, dword);
extern "C" void __fastcall d3d_set_vertex_constants(dword, const float *, dword);

// Compare the saved state with the caller's value and inspect the words sent to the chip separately.
static void states(s_surface &target)
{
	g_device.scale = 1;
	auto push = g_device.put;
	D3DDevice_SetRenderState_FogColor(0x12345678);
	assert(push[0] == METHOD(1, NV097_SET_FOG_COLOR) && push[1] == 0x12785634 && g_render_states[_rs_fog_color] == 0x12345678);
	D3DDevice_SetRenderState_EdgeAntiAlias(1);
	D3DDevice_SetRenderState_ShadowFunc(0x203);
	assert(push[3] == 1 && push[4] == 1 && push[6] == 3);
	D3DDevice_SetRenderState_FrontFace(0x901);
	D3DDevice_SetRenderState_CullMode(0x900);
	assert(g_device.put[-1] == 0x405);
	D3DDevice_SetRenderState_CullMode(0x901);
	assert(g_device.put[-1] == 0x404);
	D3DDevice_SetRenderState_CullMode(0);
	assert(!g_device.put[-1]);
	D3DDevice_SetRenderState_LineWidth(as_dword(1.0625f));
	assert(g_device.put[-1] == 9);
	D3DDevice_SetRenderState_LineWidth(as_dword(64.f));
	assert(g_device.put[-1] == 511);
	D3DDevice_SetRenderState_LogicOp(0x1506);
	assert(g_device.put[-2] == 1 && g_device.put[-1] == 0x1506);
	D3DDevice_SetRenderState_LogicOp(0);
	assert(!g_device.put[-1]);
	D3DDevice_SetRenderState_FillMode(0x1b02);
	D3DDevice_SetRenderState_BackFillMode(0x1b01);
	assert(g_device.put[-2] == 0x1b02 && g_device.put[-1] == 0x1b02);
	D3DDevice_SetRenderState_TwoSidedLighting(1);
	assert(g_device.put[-2] == 0x1b02 && g_device.put[-1] == 0x1b01);
	D3DDevice_SetRenderState_RopZRead(1);
	assert(g_device.put[-3] == k_debug_depth_2_read);
	D3DDevice_SetRenderState_RopZCmpAlwaysRead(1);
	D3DDevice_SetRenderState_DoNotCullUncompressed(1);
	assert(g_device.put[-8] == k_debug_depth_keep_uncompressed);
	assert(g_device.put[-3] == (k_debug_depth_2_always_read | k_debug_depth_2_read));
	D3DDevice_SetRenderState_RopZRead(0);
	assert(g_device.put[-3] == k_debug_depth_2_always_read);
	D3DDevice_SetRenderState_ZBias(8);
	assert(as_float(g_render_states[_rs_offset_units]) == -8 && as_float(g_render_states[_rs_offset_slope]) == -2);
	D3DDevice_SetRenderState_ZBias(0);
	assert(!g_render_states[_rs_offset_areas] && !g_render_states[_rs_offset_lines]);
	D3DDevice_SetRenderState_OcclusionCullEnable(1);
	D3DDevice_SetRenderState_StencilCullEnable(1);
	assert(g_device.put[-1] == 3);
	D3DDevice_SetRenderState_StencilEnable(1);
	assert(!g_device.put[-1]);
	D3DDevice_SetRenderState_ZEnable(1);
	assert(!g_device.put[-3]);

	s_surface depth = {};
	depth.format = k_format_linear_d24s8 << 8;
	g_device.depth_buffer = &depth;
	D3DDevice_SetRenderState_StencilEnable(1);
	assert(g_device.put[-1] == 1);
	D3DDevice_SetRenderState_StencilFail(0x1e00);
	assert(g_device.put[-3] == 3);
	D3DDevice_SetRenderState_ZEnable(1);
	assert(g_device.put[-3] == 1);
	D3DDevice_Clear(0, 0, k_clear_depth | k_clear_stencil, 0, 1, 0xab);
	assert(g_device.put[-3] == 0xffffffab && g_device.put[-1] == 3);
	g_device.depth_buffer = 0;
	D3DDevice_SetRenderState_YuvEnable(1);
	assert(g_device.put[-1] & NV097_SET_CONTROL0_CRYCB_TO_RGB);
	D3DDevice_SetRenderState_Dxt1NoiseEnable(1);
	assert(!(g_device.flags & k_device_noise));
	target.format = k_format_linear_a8r8g8b8 << 8;
	D3DDevice_SetRenderState_Dxt1NoiseEnable(1);
	assert(g_device.flags & k_device_noise);
	D3DDevice_SetRenderState_Dxt1NoiseEnable(0);
	assert(!(g_device.flags & k_device_noise));
	D3DDevice_SetRenderState_VertexBlend(1);
	assert(g_device.put[-1] == 1);
	D3DDevice_SetRenderState_NormalizeNormals(1);
	assert(g_device.put[-1] == 1 && (g_changes & k_changed_matrices));
	D3DDevice_SetTextureStageState_BorderColor(3, 0xfedc1234);
	assert(g_device.put[-2] == METHOD(1, NV097_SET_TEXTURE_BORDER_COLOR + 192) && g_device.put[-1] == 0xfedc1234);
	d3d_set_stage_state(1, _ts_bump_matrix, as_dword(2.f));
	assert(g_stage_states[1][_ts_bump_matrix] == as_dword(2.f) && g_device.put[-1] == as_dword(2.f));
}

static void programs()
{
	dword pattern[32], code[37] = { 9 << 16 };
	for (unsigned i = 0; i < 32; i++)
		pattern[i] = 1u << i;
	D3DDevice_SetStipple(pattern);
	assert(!memcmp(g_device.stipple, pattern, 128));
	for (int i = 0; i < 32; i++)
		assert(g_device.put[i - 32] == pattern[i]);

	// Nine instructions cross the eight-instruction packet boundary.
	for (int i = 1; i <= 36; i++)
		code[i] = i;
	code[36] |= 1;
	auto begin = g_device.put;
	D3DDevice_LoadVertexShaderProgram(code, 5);
	assert(!memcmp(g_device.program[5], code + 1, 144));
	assert(begin[1] == 5 && begin[2] == METHOD(32, NV097_SET_TRANSFORM_PROGRAM));
	assert(begin[35] == METHOD(4, NV097_SET_TRANSFORM_PROGRAM) && g_device.put[-1] == 37);
	float constants[20];
	for (int i = 0; i < 20; i++)
		constants[i] = i + 1;
	D3DDevice_SetVertexShaderConstant1_3f71d0(3, constants);
	D3DDevice_SetVertexShaderConstant1_3f7230(3, constants + 4);
	assert(!memcmp(g_shader_constants[3], constants, 16) && g_device.put[-1] == as_dword(8.f));
	D3DDevice_SetVertexShaderConstant4_3f7280(10, constants);
	assert(!memcmp(g_shader_constants[10], constants, 64));
	d3d_set_vertex_constants(20, constants, 20);
	assert(!memcmp(g_shader_constants[20], constants, 80) && g_device.put[-1] == as_dword(20.f));
	g_device.flags |= k_device_no_copies;
	d3d_set_vertex_constants(20, constants + 4, 4);
	assert(!memcmp(g_shader_constants[20], constants, 80) && g_device.put[-1] == as_dword(8.f));
	g_device.flags &= ~k_device_no_copies;

	// A custom shader owns the combiner colors until it is removed.
	dword definition[60] = {};
	definition[10] = 0xff112233;
	s_pixel_shader pixel = { 0, 0, definition };
	dword custom[60] = {};
	custom[_rs_final_combiner] = 0x04010000;
	D3DDevice_SetPixelShaderProgram(custom);
	assert(g_device.final_combiner == 0x04010000);
	g_changes &= ~k_changed_fog;
	D3DDevice_SetPixelShader(&pixel);
	assert(!g_device.final_combiner && (g_changes & k_changed_fog));
	assert(g_device.pixel_shader == &pixel && g_render_states[10] == definition[10]);
	D3DDevice_SetRenderStateNotInline(_rs_texture_programs, 1);
	assert(g_device.texture_programs == 1);
	begin = g_device.put;
	D3DDevice_SetRenderState_TextureFactor(0xffabcdef);
	assert(begin == g_device.put);
	D3DDevice_SetPixelShaderProgram(0);
	assert(!g_device.pixel_shader);
	for (int i = 1; i <= 16; i++)
		assert(begin[i] == 0xffabcdef);
}

// Read a method from the nonrepeating state packets between two draws.
static dword value_at(const push_dword *p, dword method)
{
	while (p < g_device.put)
	{
		unsigned first = *p & 0x1fff, count = *p++ >> 18;
		assert(count && count <= (unsigned)(g_device.put - p));
		if (method >= first && method < first + 4 * count)
			return p[(method - first) / 4];
		p += count;
	}
	abort();
}

extern "C" void D3DDevice_EndPush(dword *);
extern "C" void D3DDevice_SetVertexShaderInputDirect(const s_shader::s_slot *, dword, const s_stream *);

// D3DLIGHT8 followed by the prepared direction and spot parameters.
struct s_light
{
	dword kind;
	float diffuse[4], specular[4], ambient[4], position[3], direction[3];
	float range, falloff, attenuation[3], theta, phi;
	dword unknown_68;
	float back_direction[3], spot_falloff[3], cone_scale, cone_offset;
};

// Draw with fixed lighting, diffuse color times a constant and a different address mode on each axis.
static void drawing(s_surface &target)
{
	D3DDevice_SetShaderConstantMode(k_constants_fixed);
	const float identity[] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
	d3d_set_matrix(k_matrix_view, identity);
	d3d_set_matrix(k_matrix_world, identity);
	D3DDevice_SetRenderState_VertexBlend(0);
	D3DDevice_SetRenderState_TwoSidedLighting(0);
	s_light sun = {};
	sun.kind = 3;
	sun.direction[2] = 1;
	sun.back_direction[2] = -1;
	sun.diffuse[0] = 1;
	g_device.lights[0] = &sun;
	g_device.light_kinds = 1;
	g_device.materials[0].power = 1;
	g_changes |= CHANGED_LIGHT(0);
	D3DDevice_SetRenderStateNotInline(_rs_lighting, 1);
	D3DDevice_SetRenderStateNotInline(_rs_specular, 1);
	D3DDevice_SetRenderStateNotInline(_rs_point_size, as_dword(3.f));
	D3DDevice_SetRenderStateNotInline(_rs_point_size_most, as_dword(10.f));
	for (int i = 0; i < 4; i++)
	{
		d3d_set_stage_state(i, _ts_minify, k_filter_point);
		d3d_set_stage_state(i, _ts_magnify, k_filter_linear);
		d3d_set_stage_state(i, _ts_color_operation, _op_disable);
		d3d_set_stage_state(i, _ts_alpha_operation, _op_disable);
	}
	d3d_set_stage_state(0, _ts_color_operation, _op_modulate);
	d3d_set_stage_state(0, _ts_color_argument_1, _argument_diffuse);
	d3d_set_stage_state(0, _ts_color_argument_2, _argument_factor);
	d3d_set_stage_state(0, _ts_alpha_operation, _op_argument_1);
	d3d_set_stage_state(0, _ts_alpha_argument_1, _argument_diffuse);
	d3d_set_stage_state(0, _ts_address_u, 1);
	d3d_set_stage_state(0, _ts_address_v, 2);
	d3d_set_stage_state(0, _ts_address_w, 3);

	target.common = k_type_surface | k_resource_use | 1;
	s_surface depth = {};
	depth.common = k_type_surface | 1;
	depth.format = k_format_linear_d24s8 << 8;
	depth.size = target.size;
	depth.data = 0x200000;
	auto start = g_device.put;
	D3DDevice_SetRenderTarget(&target, &depth);
	assert(value_at(start, NV097_SET_SURFACE_PITCH) == (2560u << 16 | 2560));
	assert(value_at(start, NV097_SET_SURFACE_ZETA_OFFSET) == depth.data);
	assert(g_device.depth_scale == 16777215.f);
	s_surface *saved;
	assert(!D3DDevice_GetDepthStencilSurface(&saved) && saved == &depth);
	assert(d3d_take_depth_buffer() == &depth);
	assert(D3DResource_Release(saved) == 2 && D3DResource_Release(saved) == 1);
	D3DDevice_GetBackBuffer(0, 0, &saved);
	assert(saved == &target && D3DDevice_GetBackBuffer2(0) == saved);
	assert(D3DResource_Release(saved) == 2 && D3DResource_Release(saved) == 1);
	D3DDevice_SetRenderTargetFast(&target, 0, 0);
	assert(!g_device.depth_buffer && !D3DResource_IsBusy(&depth));
	assert(D3DDevice_GetDepthStencilSurface(&saved) == k_error_not_found && !saved);
	assert(!d3d_take_depth_buffer());
	start = g_device.put;
	LazySetState();
	((D3D::CDevice *)&g_device)->LazySetStateVB(0);
	D3DDevice_Begin(k_draw_triangles);
	D3DDevice_End();
	assert(value_at(start, NV097_SET_TEXTURE_ADDRESS) == 0x30201);
	assert(value_at(start, NV097_SET_POINT_SIZE) == 24);
	assert(value_at(start, NV097_SET_LIGHT_ENABLE_MASK) == 1);
	float z = as_float(value_at(start, NV097_SET_LIGHT_INFINITE_HALF_VECTOR + 20));
	assert(z < -0.999f && z > -1.001f);
	assert(as_float(value_at(start, NV097_SET_SPECULAR_PARAMS)) == 0);
	// At half power the zero of the approximation is (1/64) squared.
	float zero = -as_float(value_at(start, NV097_SET_SPECULAR_PARAMS + 12));
	assert(zero > 0.000244f && zero < 0.000245f);
	// NV097 selects primary color (4) and constant zero (1) as A and B. The seven unused stages are clear.
	assert(value_at(start, NV097_SET_COMBINER_COLOR_ICW) == 0x04010000);
	for (int i = 1; i < 8; i++)
		assert(!value_at(start, NV097_SET_COMBINER_COLOR_ICW + 4 * i));
	assert(!(g_changes & (k_changed_matrices | k_changed_combiners | k_changed_textures)));

	D3DDevice_SetRenderStateNotInline(_rs_fog, 1);
	D3DDevice_SetRenderStateNotInline(_rs_fog_mode, k_fog_linear);
	D3DDevice_SetRenderStateNotInline(_rs_fog_start, as_dword(4.f));
	D3DDevice_SetRenderStateNotInline(_rs_fog_end, as_dword(12.f));
	start = g_device.put;
	auto push = D3DDevice_BeginPush(2);
	assert(push == g_device.put && value_at(start, NV097_SET_FOG_MODE) == NV097_SET_FOG_MODE_V_LINEAR);
	assert(value_at(start, NV097_SET_FOG_PARAMS) == as_dword(2.5f));
	push[0] = METHOD(1, NV097_SET_POINT_SIZE);
	push[1] = 32;
	D3DDevice_EndPush((dword *)(push + 2));
	assert(g_device.put == push + 2);

	s_resource indices = { k_type_index_buffer | 1, 0x4000, 0 };
	D3DDevice_SetIndices(&indices, 17);
	assert(D3DResource_IsBusy(&indices) && g_device.indices == &indices && g_device.base_index == 17);
	D3DDevice_SetIndices(0, 0);
	assert(!D3DResource_IsBusy(&indices) && !g_device.indices);
	s_resource vertices = { 1, 0x8000, 0 };
	s_stream stream = { &vertices, 32, 64 };
	D3DDevice_SetVertexShaderInputDirect(g_device.vertex_shader->slots, 1, &stream);
	assert(D3DResource_IsBusy(&vertices));
	D3DDevice_SetVertexShaderInputDirect(0, 0, 0);
	assert(!D3DResource_IsBusy(&vertices));
	g_device.lights[0] = 0;
}

static void viewport(s_surface &target)
{
	s_shader shader = {};
	g_device.vertex_shader = &shader;
	g_device.front_buffer = g_device.back_buffer = &target;
	target.size = 639 | 479 << 12 | 39 << 24;
	g_device.depth_scale = 1;
	g_device.multisample = k_multisample_none;
	g_device.buffer_scale_x = g_device.buffer_scale_y = 1;
	// D3DFVF_XYZ, NORMAL, DIFFUSE, TEX1. The first two elements have three floats each.
	auto defaults = g_device.put;
	d3d_set_vertex_shader(0x152);
	assert(!value_at(defaults, NV097_SET_VERTEX_DATA4UB + _element_specular * 4));
	auto slots = g_device.vertex_shader->slots;
	assert(slots[_element_normal].offset == 12 && slots[_element_diffuse].offset == 24 && slots[_element_coordinates].offset == 28);
	s_viewport view = { 600, 450, 50, 60, 0.25f, 0.75f }, read;
	D3DDevice_SetViewport(&view);
	D3DDevice_GetViewport(&read);
	assert(read.x == 600 && read.y == 450 && read.width == 40 && read.height == 30);
	assert(read.near_z == 0.25f && read.far_z == 0.75f && !g_device.scissor_count);
	D3DDevice_SetRenderState_MultiSampleMode(k_samples_four);
	assert(g_device.target_width == 320 && g_device.target_height == 240);
	D3DDevice_SetRenderState_MultiSampleMask(5);
	D3DDevice_SetRenderState_SampleAlpha(2);
	assert(g_device.put[-1] == 0x50002);
	D3DDevice_SetRenderState_MultiSampleAntiAlias(1);
	assert(g_device.flags & k_device_samples);
	D3DDevice_SetRenderState_MultiSampleRenderTargetMode(k_samples_two);
	assert(g_render_states[_rs_target_multisample_mode] == k_samples_two);
	D3DDevice_SetRenderState_MultiSampleMode(k_samples_one);
	D3DDevice_SetBackBufferScale(0.5f, 1.f);
	assert(g_device.target_width == 320 && g_device.target_height == 480);
	D3DDevice_SetBackBufferScale(1.f, 1.f);
	assert(g_device.target_width == 640);

	const float identity[] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
	d3d_set_matrix(k_matrix_projection, identity);
	assert(!memcmp(g_device.matrices[k_matrix_projection], identity, sizeof(identity)));
	D3DDevice_SetShaderConstantMode(k_constants_all | k_constants_no_viewport);
	assert(g_device.constant_mode == k_constants_all && (g_device.flags & k_device_no_viewport_constants));
	drawing(target);
	// A shader handle is the aligned address plus one. Load one instruction and a four-float constant.
	struct { s_shader shader; dword tail[12]; } custom = {};
	const dword commands[] = { METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD), 6,
		METHOD(4, NV097_SET_TRANSFORM_CONSTANT), 10, 20, 30, 40, METHOD(4, NV097_SET_TRANSFORM_PROGRAM), 1, 2, 3, 5 };
	custom.shader.flags = k_shader_program;
	custom.shader.program_size = sizeof(commands) / 4;
	memcpy((byte *)&custom + sizeof(s_shader) - 4, commands, sizeof(commands));
	d3d_set_vertex_shader(SHORT_ADDRESS(&custom.shader) + 1);
	assert(g_device.vertex_shader == &custom.shader && !memcmp(g_device.program[0], commands + 8, 16));
	assert(!memcmp(g_shader_constants[6], commands + 3, 16));
	D3DDevice_SetViewport(&read);
	D3DDevice_SetDepthClipPlanes(12, 80, 1);
	assert((g_device.clip_flags & k_clip_program_given) && g_device.program_clip_near == 12 && g_device.program_clip_far == 80);
	D3DDevice_SetDepthClipPlanes(0, 0, 0);
	assert(!(g_device.clip_flags & k_clip_program_given));
	g_device.vertex_shader = 0;
}

static void retrace(void *) {}
static void finished(dword) {}

// Submitting a position completes one vertex. The next draw takes its vertices from arrays.
int main()
{
	values_read_or_end();
	static dword buffer[8192];
	Direct3D_SetPushBufferSize(32768, 4096);
	assert(g_push_buffer_size == 32768 && g_segment_size == 4096);
	g_current_device = &g_device;
	g_device.put = buffer;
	g_device.limit = buffer + 4096;
	s_surface target = {};
	target.format = k_format_linear_a8r8g8b8 << 8;
	g_device.render_target = &target;
	g_device.viewport_width = 640;
	g_device.viewport_height = 480;
	g_device.scale_x = g_device.scale_y = 1;
	D3DDevice_Clear(0, 0, k_clear_color, 0xff183060, 1, 0);
	D3DDevice_Begin(k_draw_triangles);
	D3DDevice_SetVertexData2s(9, -32768, 32767);
	D3DDevice_SetVertexDataColor(3, 0xff804020);
	D3DDevice_SetVertexData2f(0, 20, 30);
	D3DDevice_SetVertexData4ub(3, 0x12, 0x34, 0x56, 0xff);
	D3DDevice_SetVertexData2f(0, 120, 90);
	D3DDevice_SetVertexDataColor(3, 0xffabcd01);
	D3DDevice_SetVertexData4f(-1, 20, 90, 0, 1);
	D3DDevice_End();
	D3DDevice_FlushVertexCache();
	D3DDevice_DrawVertices(k_draw_triangles, 17, 513);
	const word indices[] = { 3, 7, 2 };
	D3DDevice_DrawIndexedVertices(k_draw_triangles, 3, indices);
	// With no new vertex layout, selecting a program changes only its starting instruction.
	D3DDevice_SelectVertexShaderDirect(0, 7);
	rectangles(target);
	transforms();
	fwrite(buffer, sizeof(dword), g_device.put - buffer, stdout);
	D3DDevice_SetVerticalBlankCallback(retrace);
	assert(g_device.miniport.retrace_callback == retrace);
	D3DDevice_SetVerticalBlankCallback(0);
	auto at = g_device.put;
	D3DDevice_InsertCallback(1, finished, 1234);
	assert(at[2] == 1234 && g_device.put[-1] == k_command_callback_idle);
	g_device.back_buffer = &target;
	extern void resources();
	resources();
	states(target);
	programs();
	viewport(target);
}

// No command should kick the chip or wait for a fence while filling this buffer.
extern "C" NTSTATUS NTAPI KeWaitForSingleObject(PVOID, KWAIT_REASON, KPROCESSOR_MODE, BOOLEAN, PLARGE_INTEGER) { abort(); }
