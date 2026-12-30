// Writes a render state, a setting of the graphics chip, into the push buffer.
//
// The C version of the assembly in src/d3d8/render_states.cpp.
#include "d3d.h"

// Sets a render state that is one command with one value. The caller keeps the copy of the state.
// Stands for D3DDevice_SetRenderState_Simple (0x3f5cf0).
void set_render_state_simple(uint32_t header, uint32_t value)
{
	uint32_t *push;

	while (g_push_buffer.put + 2 >= g_push_buffer.limit)
	{
		push_make_space();
	}
	push = g_push_buffer.put;
	push[0] = header;
	push[1] = value;
	g_push_buffer.put = push + 2;
}
