// The C versions of the assembly in the graphics library. The functions of math.c have the names and the parameters of the originals. The others are
// named for what they do, since one of them stands for several originals; the comment above each function says for which.
#ifndef IN_C_D3D8_D3D_H
#define IN_C_D3D8_D3D_H

#include <stdint.h>

// math.c
int d3d_float_to_int(float value);
float d3d_exponential(float value);
float d3d_logarithm(float value);
float d3d_inverse_square_root(float value);
void d3d_transform_vector(float *result, const float *vector, float w, const float *matrix);
void d3d_multiply_matrices(float *result, const float *a, const float *b);

// The push buffer: a ring in memory into which the library writes the commands for the graphics chip. Each command here is a dword that says which
// register of the chip is meant and how many values follow, then the values, for that register and the ones after it.
typedef struct s_push_buffer
{
	uint32_t *put;                 // where the next command goes
	uint32_t *limit;               // from here on new room is needed; 128 dwords are left behind it, for a command that has begun before
} s_push_buffer;

extern s_push_buffer g_push_buffer;        // `put` and `limit` of g_device

// Makes room, sets `put` to where it is, and returns that. It is D3DDevice_MakeSpace in src/d3d8/push_buffer.cpp, which is no assembly; who builds
// these files provides it.
uint32_t *push_make_space(void);

// render_states.c, shaders_and_targets.c
#define k_vertex_constants 192
extern uint32_t g_shader_constants[k_vertex_constants][4];        // a copy of the constants of the vertex programs
void set_render_state_simple(uint32_t header, uint32_t value);
void set_vertex_constants(uint32_t index, const void *values, uint32_t constants, int keep_copy);
void set_many_vertex_constants(uint32_t index, const void *values, uint32_t count);

#endif
