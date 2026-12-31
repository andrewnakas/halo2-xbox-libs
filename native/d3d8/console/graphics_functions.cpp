// The functions of the library that the test can name: those that a game calls, and a few inner ones that no function of the executable reaches in the
// way that a test needs. Those of inlined.cpp and palette.cpp have no copy of their own in the executable, because they stand in line in the game's
// functions; around the original the test has them built from the same sources (native/d3d8/tests/game_side.py).
#include "d3d8_miniport.h"
#include "console.h"

struct s_locked;
struct s_locked_box;
struct s_box;
struct s_description;

extern "C"
{
	// inlined.cpp, palette.cpp
	void __stdcall Direct3D_SetPushBufferSize(dword size, dword segment);
	dword __stdcall D3DDevice_Release();
	void __stdcall D3DDevice_KickPushBuffer();
	dword __stdcall D3DDevice_IsBusy();
	void __stdcall D3DDevice_EndPush(dword *push);
	void __stdcall D3DDevice_FlushVertexCache();
	void __stdcall D3DDevice_GetViewport(s_viewport *viewport);
	void __stdcall D3DDevice_SetVerticalBlankCallback(void (__cdecl *callback)(void *));
	void __stdcall D3DDevice_SetIndices(s_resource *indices, dword base);
	void __stdcall D3DDevice_SetPixelShaderProgram(const dword *definition);
	void __stdcall D3DDevice_SetRenderStateNotInline(int state, dword value);
	void __stdcall D3DDevice_SetVertexShaderInputDirect(const s_shader::s_slot *slots, dword count, const s_stream *streams);
	void __stdcall D3DDevice_SetDepthClipPlanes(float near_z, float far_z, dword flags);
	void __stdcall D3DDevice_InsertCallback(dword type, void (__cdecl *callback)(dword), dword context);
	void __stdcall D3DDevice_SetFlickerFilter(dword value);
	void __stdcall D3DDevice_SetGammaRamp(dword flags, const byte *ramp);
	HRESULT __stdcall D3DDevice_GetDepthStencilSurface(s_surface **result);
	void __stdcall D3DDevice_GetBackBuffer(int index, dword type, s_surface **result);
	s_surface *__stdcall D3DDevice_GetBackBuffer2(int index);
	s_resource *__stdcall D3DDevice_CreatePalette2(dword size);
	s_surface *__stdcall D3DDevice_CreateTexture2(dword width, dword height, dword depth, dword levels, dword usage, dword format, dword type);
	void __stdcall D3DResource_Register(s_resource *resource, void *base);
	void __stdcall D3DResource_BlockUntilNotBusy(s_resource *resource);
	void __stdcall D3DSurface_GetDesc(s_surface *surface, s_description *description);
	void __stdcall D3DSurface_LockRect(s_surface *surface, s_locked *locked, const s_rectangle *rectangle, dword flags);
	void __stdcall D3DTexture_LockRect(s_surface *texture, dword level, s_locked *locked, const s_rectangle *rectangle, dword flags);
	void __stdcall D3DCubeTexture_LockRect(s_surface *texture, dword face, dword level, s_locked *locked, const s_rectangle *rectangle, dword flags);
	void __stdcall D3DVolumeTexture_LockBox(s_surface *texture, dword level, s_locked_box *locked, const s_box *box, dword flags);
	s_surface *__stdcall D3DTexture_GetSurfaceLevel2(s_surface *texture, dword level);
	void __stdcall XGSetPaletteHeader(dword size, s_resource *palette, dword data);
	dword *__stdcall D3DPalette_Lock2(s_resource *palette, dword flags);

	void __fastcall d3d_set_vertex_constants(dword index, const float *values, dword count);
}
dword *__stdcall MakeRequestedSpace(dword size, dword wanted);
void __cdecl LazySetState();

void __stdcall d3d_set_vertex_shader(dword handle);
void __stdcall d3d_load_shader(dword handle, dword address);
void __stdcall d3d_set_direct_streams(dword handle, dword count, const s_stream *streams);
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value);
void __stdcall d3d_copy_rectangles(s_surface *source, const s_rectangle *rectangles, dword count, s_surface *target, const s_point *points);
void __stdcall d3d_draw_scaled_copy(s_surface *target, s_surface *texture, float scale);
void __stdcall d3d_send_changes_and_streams(s_device *device, dword base);
void __stdcall d3d_kick_and_wait(s_device *device);
HRESULT __cdecl d3d_answer_question(dword question, dword *answer);
void d3d_fill_unused_table();

// Two methods of the driver as functions.
static void __stdcall set_alarm(s_miniport *miniport, dword time, dword time_high, dword absolute)
{
	miniport->set_alarm((qword)time_high << 32 | time, absolute);
}
static void __stdcall save_graphics_channel(s_miniport *miniport, dword channel) { miniport->save_graphics_channel(channel); }

static const s_function k_functions[] = {
	// device.cpp, swap_and_clear.cpp and what is about the whole device
	FUNCTION(Direct3D_SetPushBufferSize), FUNCTION(Direct3D_CreateDevice), FUNCTION(D3DDevice_Release), FUNCTION(D3DDevice_Reset),
	FUNCTION(D3DDevice_Swap), FUNCTION(D3DDevice_Clear), FUNCTION(D3DDevice_PersistDisplay), FUNCTION(D3DDevice_SetBackBufferScale),
	FUNCTION(D3DDevice_SetGammaRamp), FUNCTION(D3DDevice_SetFlickerFilter), FUNCTION(D3DDevice_SetSoftDisplayFilter),
	FUNCTION(D3DDevice_SetVerticalBlankCallback), FUNCTION(d3d_answer_question), FUNCTION(d3d_fill_unused_table),
	// the push buffer
	FUNCTION(D3DDevice_KickPushBuffer), FUNCTION(D3DDevice_IsBusy), FUNCTION(D3DDevice_BeginPush), FUNCTION(D3DDevice_EndPush),
	FUNCTION(D3DDevice_MakeSpace), FUNCTION(MakeRequestedSpace), FUNCTION(D3DDevice_InsertCallback), FUNCTION(d3d_set_fence),
	FUNCTION(d3d_wait_for_fence), FUNCTION(d3d_kick_and_wait), FUNCTION(LazySetState), FUNCTION(d3d_send_changes_and_streams),
	// resources
	FUNCTION(D3DDevice_CreateTexture2), FUNCTION(D3DDevice_CreatePalette2), FUNCTION(D3DResource_Register), FUNCTION(D3DResource_Release),
	FUNCTION(d3d_add_reference), FUNCTION(D3DResource_IsBusy), FUNCTION(d3d_wait_for_resource), FUNCTION(D3DResource_BlockUntilNotBusy),
	FUNCTION(D3DTexture_GetSurfaceLevel2),
	FUNCTION(D3DSurface_GetDesc), FUNCTION(D3DSurface_LockRect), FUNCTION(D3DTexture_LockRect), FUNCTION(D3DCubeTexture_LockRect),
	FUNCTION(D3DVolumeTexture_LockBox), FUNCTION(D3DPalette_Lock2), FUNCTION(XGSetPaletteHeader), FUNCTION(d3d_copy_rectangles),
	FUNCTION(d3d_draw_scaled_copy),
	// targets
	FUNCTION(D3DDevice_SetRenderTarget), FUNCTION(D3DDevice_SetRenderTargetFast), FUNCTION(D3DDevice_GetDepthStencilSurface),
	FUNCTION(D3DDevice_GetBackBuffer), FUNCTION(D3DDevice_GetBackBuffer2), FUNCTION(D3DDevice_SetViewport), FUNCTION(D3DDevice_GetViewport),
	FUNCTION(D3DDevice_SetScissors), FUNCTION(D3DDevice_SetDepthClipPlanes),
	// textures and their states
	FUNCTION(D3DDevice_SetTexture), FUNCTION(D3DDevice_SetPalette), FUNCTION(d3d_set_stage_state), FUNCTION(D3DDevice_SetTextureStageState_TexCoordIndex),
	FUNCTION(D3DDevice_SetTextureStageState_BumpEnv), FUNCTION(D3DDevice_SetTextureStageState_BorderColor),
	FUNCTION(D3DDevice_SetTextureStageState_ColorKeyColor),
	// render states
	FUNCTION(D3DDevice_SetRenderState_Simple), FUNCTION(D3DDevice_SetRenderStateNotInline), FUNCTION(D3DDevice_SetRenderState_EdgeAntiAlias),
	FUNCTION(D3DDevice_SetRenderState_ShadowFunc), FUNCTION(D3DDevice_SetRenderState_FogColor), FUNCTION(D3DDevice_SetRenderState_CullMode),
	FUNCTION(D3DDevice_SetRenderState_FrontFace), FUNCTION(D3DDevice_SetRenderState_NormalizeNormals), FUNCTION(D3DDevice_SetRenderState_ZEnable),
	FUNCTION(D3DDevice_SetRenderState_StencilEnable), FUNCTION(D3DDevice_SetRenderState_StencilFail),
	FUNCTION(D3DDevice_SetRenderState_TextureFactor), FUNCTION(D3DDevice_SetRenderState_LineWidth),
	FUNCTION(D3DDevice_SetRenderState_Dxt1NoiseEnable), FUNCTION(D3DDevice_SetRenderState_YuvEnable),
	FUNCTION(D3DDevice_SetRenderState_OcclusionCullEnable), FUNCTION(D3DDevice_SetRenderState_StencilCullEnable),
	FUNCTION(D3DDevice_SetRenderState_RopZCmpAlwaysRead), FUNCTION(D3DDevice_SetRenderState_RopZRead),
	FUNCTION(D3DDevice_SetRenderState_DoNotCullUncompressed), FUNCTION(D3DDevice_SetRenderState_ZBias),
	FUNCTION(D3DDevice_SetRenderState_MultiSampleMode), FUNCTION(D3DDevice_SetRenderState_MultiSampleRenderTargetMode),
	FUNCTION(D3DDevice_SetRenderState_MultiSampleAntiAlias), FUNCTION(D3DDevice_SetRenderState_MultiSampleMask),
	FUNCTION(D3DDevice_SetRenderState_SampleAlpha), FUNCTION(D3DDevice_SetRenderState_LogicOp), FUNCTION(D3DDevice_SetRenderState_FillMode),
	FUNCTION(D3DDevice_SetRenderState_BackFillMode), FUNCTION(D3DDevice_SetRenderState_TwoSidedLighting),
	FUNCTION(D3DDevice_SetRenderState_VertexBlend), FUNCTION(d3d_set_state_texture_programs), FUNCTION(D3DDevice_SetStipple),
	// shaders and their constants, matrices
	FUNCTION(D3DDevice_SetPixelShader), FUNCTION(D3DDevice_SetPixelShaderProgram), FUNCTION(d3d_set_vertex_shader), FUNCTION(d3d_load_shader),
	FUNCTION(d3d_select_shader), FUNCTION(D3DDevice_LoadVertexShaderProgram), FUNCTION(D3DDevice_SelectVertexShaderDirect),
	FUNCTION(D3DDevice_SetShaderConstantMode), FUNCTION(D3DDevice_SetVertexShaderConstant1_3f71d0), FUNCTION(D3DDevice_SetVertexShaderConstant1_3f7230),
	FUNCTION(D3DDevice_SetVertexShaderConstant4_3f7280), FUNCTION(D3DDevice_SetVertexShaderConstants_3f7330), FUNCTION(d3d_set_vertex_constants),
	FUNCTION(d3d_set_matrix),
	// vertices and draws
	FUNCTION(D3DDevice_SetVertexShaderInputDirect), FUNCTION(d3d_set_direct_streams), FUNCTION(D3DDevice_SetIndices), FUNCTION(D3DDevice_FlushVertexCache),
	FUNCTION(D3DDevice_DrawVertices), FUNCTION(D3DDevice_DrawIndexedVertices), FUNCTION(D3DDevice_Begin), FUNCTION(D3DDevice_End),
	FUNCTION(D3DDevice_SetVertexData2f), FUNCTION(D3DDevice_SetVertexData4f), FUNCTION(D3DDevice_SetVertexData2s), FUNCTION(D3DDevice_SetVertexData4ub),
	FUNCTION(D3DDevice_SetVertexDataColor), FUNCTION(D3DDevice_EndVisibilityTest), FUNCTION(D3DDevice_GetVisibilityTestResult),
	// what the kernel calls
	FUNCTION(d3d_handle_interrupt), FUNCTION(d3d_handle_deferred), FUNCTION(d3d_shut_down),
	// what nothing in the library calls
	FUNCTION_CALLED("s_miniport::set_alarm", set_alarm), FUNCTION_CALLED("s_miniport::save_graphics_channel", save_graphics_channel),
};
KNOWN_FUNCTIONS(k_functions)

// The library makes the handle of a shader of this variable, and a handle is a number of 32 bits. It is that of the original, see config/globals.csv.
#if __SIZEOF_POINTER__ == 8
static const c_known_numbers k_direct_shader(&g_direct_shader, sizeof(g_direct_shader), 0x408518);
#endif
