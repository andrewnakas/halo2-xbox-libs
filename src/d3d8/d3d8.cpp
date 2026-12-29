// Puts the library's sources together. The game and the library were built in one link with link-time code generation: the compiler saw all
// functions at once, and chose registers and calling conventions by who calls whom and in which order it met them. So the order of the files
// below, and that of the declarations and functions in them, must stay. Four functions that only the game calls need a caller here; these stand-ins
// pass their arguments as the game does. Only docs/files/d3d8.txt says what is in which file.
// @flags /O2 /Ob1 /Gz
// @ltcg
// @nopin
// @with inlined.cpp
// @with render_states.cpp
// @with shaders_and_targets.cpp
// @with textures_and_viewport.cpp
// @with swap_and_clear.cpp
// @with push_buffer.cpp
// @with device.cpp
// @with math_and_formats.cpp
// @with miniport.cpp
// @with interrupts.cpp
// @with video_mode.cpp
// @with state_changes.cpp
// @with texture_matrices.cpp
// @with film.cpp
// @with chip_setup.cpp
// @with patches.cpp
// @with combiners.cpp
// @with palette.cpp
#include "d3d8_lib.h"

extern dword arguments[16];

// Stands for the game's call of D3DDevice_SetRenderTargetFast. `arguments` is there only so that the compiler does not know the values.
void call_set_render_target()
{
	D3DDevice_SetRenderTargetFast((s_surface *)arguments[0], (s_surface *)arguments[1], 0);
}

// Stands for the game's call of D3DDevice_SelectVertexShaderDirect.
void call_select_vertex_shader()
{
	D3DDevice_SelectVertexShaderDirect((const s_shader::s_slot *)arguments[0], arguments[1]);
}

// Stands for the game's call of D3DDevice_Reset.
void call_reset()
{
	D3DDevice_Reset((const s_parameters *)arguments[0]);
}

void d3d_set_vertex_constants(dword index, const float *values, dword count);

// Stands for the game's call of d3d_set_vertex_constants.
void call_set_vertex_constants()
{
	d3d_set_vertex_constants(arguments[0], (const float *)arguments[1], arguments[2]);
}
