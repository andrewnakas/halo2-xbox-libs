// Vertex shaders and the constants of their programs, streams that the title gives directly, and the render targets. Begin with
// d3d_set_vertex_shader: it chooses between the fixed pipeline, a program of the title, and a small program of the library for vertices that are in
// screen coordinates already. Four of the functions that write constants are hand-written assembly.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

struct __declspec(align(16)) s_matrix { float m[4][4]; };

// Joins projection and viewport into one matrix; with a depth test by w it is scaled so that w fits the depth buffer.
// @retail 0x3f6840
void __stdcall d3d_update_projection()
{
	s_device *device = g_current_device;
	float scale_x = (float)device->viewport_width * device->scale_x * 0.5f;
	float offset_x = scale_x;
	float scale_y = (float)device->viewport_height * device->scale_y * -0.5f;
	float offset_y = -scale_y;
	float scale_z = (device->viewport_far - device->viewport_near) * device->depth_scale;
	float offset_z = device->depth_scale * device->viewport_near;
	float w;
	if (g_render_states[_rs_depth_test] == k_depth_test_by_w)
	{
		w = device->inverse_far_w * device->depth_scale;
		scale_x *= w;
		scale_y *= w;
		scale_z *= w;
		offset_x *= w;
		offset_y *= w;
		offset_z *= w;
	}
	else
		w = 1.0f;
	s_matrix matrix;
	memset(&matrix, 0, sizeof(matrix));
	matrix.m[0][0] = scale_x;
	matrix.m[1][1] = scale_y;
	matrix.m[2][2] = scale_z;
	matrix.m[3][0] = offset_x;
	matrix.m[3][1] = offset_y;
	matrix.m[3][2] = offset_z;
	matrix.m[3][3] = w;
	d3d_multiply_matrices(device->projection_viewport, device->matrices[k_matrix_projection], matrix.m[0]);
	g_changes |= k_changed_matrices;
}

// How many coordinates a set has, by the two bits for it in a vertex format code (the public D3DFVF_TEXCOORDSIZE_ numbers).
extern const dword g_coordinate_counts[4];

// Makes a shader record out of a vertex format code: offset and type of each element. The numbers of the streams and the offset of the position are
// not written: they stay 0, as they are in g_format_shader, the only record that is made in this way. There may be four sets of texture coordinates
// at most, which is not checked.
// @retail 0x3f6980
void __stdcall d3d_shader_from_format(s_shader *shader, dword format)
{
	shader->flags = 0;
	shader->coordinate_counts = 0;
	for (dword i = 0; i < k_vertex_input_count; i++)
		shader->slots[i].format = k_slot_nothing;
	// the elements are in a vertex in this order: position with weights, normal, colors, texture coordinates
	dword position = format & k_vertex_position;
	dword offset = 0;
	if (position == k_vertex_transformed)
	{
		shader->flags |= k_shader_transformed;
		shader->slots[_element_position].format = SLOT_FLOATS(4);
		offset = 16;
	}
	else if (position != 0)
	{
		shader->slots[_element_position].format = SLOT_FLOATS(3);
		offset = 12;
		if (position >= k_vertex_one_weight)
		{
			dword weights = ((position - k_vertex_one_weight) >> 1) + 1;
			shader->slots[_element_weights].offset = 12;
			shader->slots[_element_weights].format = SLOT_FLOATS(weights);
			offset = weights * 4 + 12;
		}
	}
	if (format & k_vertex_normal)
	{
		shader->slots[_element_normal].offset = offset;
		shader->slots[_element_normal].format = SLOT_FLOATS(3);
		offset += 12;
	}
	if (format & k_vertex_diffuse)
	{
		shader->slots[_element_diffuse].offset = offset;
		shader->slots[_element_diffuse].format = k_slot_color;
		shader->flags |= k_shader_diffuse;
		offset += 4;
	}
	if (format & k_vertex_specular)
	{
		shader->slots[_element_specular].offset = offset;
		shader->slots[_element_specular].format = k_slot_color;
		shader->flags |= k_shader_specular;
		offset += 4;
	}
	dword count = (format >> 8) & 0xf;       // sets of texture coordinates, then the size of each in two bits
	dword sizes = format >> 16;
	for (dword i = 0; i < count; i++)
	{
		dword size = g_coordinate_counts[sizes & 3];
		shader->slots[_element_coordinates + i].offset = offset;
		shader->slots[_element_coordinates + i].format = SLOT_FLOATS(size);
		shader->coordinate_counts |= size << (i * 8);
		offset += size * 4;
		sizes >>= 2;
	}
}

// Keeps copies of the constants and the program that a shader's push buffer code loads; the program goes to instruction `address`. The code is a row
// of commands, and a dword 0 ends it. A command with one value says where the next constants go, whatever its method is; one with the method
// NV097_SET_TRANSFORM_PROGRAM has instructions, and every other one constants. The first constants must come after a command that says where they go,
// because `constants` has no value until then.
// @retail 0x3f6ac0
void __stdcall d3d_remember_shader(s_shader *shader, dword address)
{
	const dword *source = shader->program;
	byte *constants;
	byte *program = (byte *)g_current_device->program[address];
	do
	{
		dword command = *source++;
		dword count = command >> 18;
		if (count == 1)      // NV097_SET_TRANSFORM_CONSTANT_LOAD: where the next constants go
			constants = (byte *)g_shader_constants[*source];
		else
		{
			dword bytes = count * 4;
			if ((command & 0xffff) == NV097_SET_TRANSFORM_PROGRAM)      // the method, without the count
			{
				memcpy(program, source, bytes);
				program += bytes;
			}
			else
			{
				memcpy(constants, source, bytes);
				constants += bytes;
			}
		}
		source += count;
	}
	while (*source != 0);
}

#define k_program_commands 17       // as many commands as d3d_push_program needs at most: the chip has room for 136 instructions of four dwords

// Writes a vertex program of `count` dwords, at most 32 (eight instructions) in each command. Returns the next free place.
// @retail 0x3f6b70
push_dword *__stdcall d3d_push_program(push_dword *push, const dword *program, dword count)
{
	do
	{
		dword part = count < 32 ? count : 32;
		push[0] = (part << 18) + NV097_SET_TRANSFORM_PROGRAM;
		dword bytes = part * 4;
		memcpy((dword *)push + 1, program, bytes);
		program += part;
		push += part + 1;
		count -= part;
	}
	while (count != 0);
	return push;
}

// Loads the program of a shader into the chip, from instruction `address` on.
// @retail 0x3f6bd0
void __stdcall d3d_load_shader(dword handle, dword address)
{
	s_device *device = g_current_device;
	s_shader *shader = FROM_SHORT_ADDRESS(s_shader, handle - 1);
	if (!(device->flags & k_device_no_copies))
		d3d_remember_shader(shader, address);
	dword count = shader->program_size;
	push_dword *push = reserve_push(count + 2);
	push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_LOAD), address);
	memcpy((dword *)push + 2, shader->program, count * 4);
	device->put = push + 2 + count;
}

// Loads a vertex program into the chip; `code` begins with a header whose high half is the number of instructions, of four
// dwords each.
// @retail 0x3f6c60
void __stdcall D3DDevice_LoadVertexShaderProgram(const dword *code, dword address)
{
	s_device *device = g_current_device;
	dword count = ((const word *)code)[1] * 4;      // dwords
	if (!(device->flags & k_device_no_copies))
		memcpy(device->program[address], code + 1, count * 4);
	push_dword *push = reserve_push(count + 2 + k_program_commands);
	push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_LOAD), address);
	device->put = d3d_push_program(push + 2, code + 1, count);
}

// Chooses the program at `address` and the vertex elements that it reads: `slots` has 16 of them, or is null, and then the elements stay.
// @retail 0x3f6cf0
void __stdcall D3DDevice_SelectVertexShaderDirect(const s_shader::s_slot *slots, dword address)
{
	if (slots != 0)
	{
		memcpy(g_direct_shader.slots, slots, sizeof(g_direct_shader.slots));
		d3d_select_shader(SHORT_ADDRESS(&g_direct_shader) | 1, address);
	}
	else
	{
		s_device *device = g_current_device;
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_START), address);
		device->program_start = address;
		device->put = push + 2;
	}
}

// Makes a shader the current one, whose program is loaded at `address` already. With handle 0 only the program changes.
// @retail 0x3f6d50
void __stdcall d3d_select_shader(dword handle, dword address)
{
	s_device *device = g_current_device;
	if (handle != 0)
	{
		s_shader *shader = FROM_SHORT_ADDRESS(s_shader, handle - 1);
		dword flags = device->vertex_shader->flags;
		g_changes |= k_changed_shader;
		device->vertex_shader = shader;
		device->vertex_shader_handle = handle;
		if ((shader->flags ^ flags) & (k_shader_program | k_shader_transformed | k_shader_writes_constants))
		{
			g_changes |= k_changed_lighting;
			push_dword *push = begin_push(device);
			push = d3d_push_viewport(device, push);
			push_2(push, METHOD(2, NV097_SET_TRANSFORM_EXECUTION_MODE), k_execute_program, shader->flags & k_shader_writes_constants);
			device->put = push + 3;
		}
	}
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_START), address);
	device->put = push + 2;
	device->program_start = address;
}

#define k_first_fixed_constant 60       // three constants from here on belong to the fixed pipeline
extern const dword g_fixed_pipeline_constants[12];

// Sets how many constants vertex programs have (k_constants_). With k_constants_no_viewport the library stops writing the offset and the scale of
// the viewport there. k_constants_fixed restores what the fixed pipeline needs: its three constants, the planes of the texture coordinates and
// of the fog, and the eye position.
// @retail 0x3f6e10
void __stdcall D3DDevice_SetShaderConstantMode(dword mode)
{
	s_device *device = g_current_device;
	if (mode & k_constants_no_viewport)
		device->flags |= k_device_no_viewport_constants;
	else
		device->flags &= ~k_device_no_viewport_constants;
	mode &= ~k_constants_no_viewport;
	device->constant_mode = mode;
	if (mode == k_constants_fixed)
	{
		g_changes |= k_changed_matrices | k_changed_texture_matrices | k_changed_lighting;
		push_dword *push = begin_push(device);
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD), k_first_fixed_constant);
		push[2] = METHOD(12, NV097_SET_TRANSFORM_CONSTANT);
		memcpy((dword *)push + 3, g_fixed_pipeline_constants, sizeof(g_fixed_pipeline_constants));
		push_dword *matrices = push + 15;
		d3d_push_matrix(matrices, METHOD(16, NV097_SET_TEXGEN_PLANE_S), (const dword (*)[4])g_identity_matrix);
		d3d_push_matrix(matrices + 1 * k_matrix_command, METHOD(16, NV097_SET_TEXGEN_PLANE_S + 1 * k_matrix_methods),
			(const dword (*)[4])g_identity_matrix);
		d3d_push_matrix(matrices + 2 * k_matrix_command, METHOD(16, NV097_SET_TEXGEN_PLANE_S + 2 * k_matrix_methods),
			(const dword (*)[4])g_identity_matrix);
		d3d_push_matrix(matrices + 3 * k_matrix_command, METHOD(16, NV097_SET_TEXGEN_PLANE_S + 3 * k_matrix_methods),
			(const dword (*)[4])g_identity_matrix);
		push_dword *planes = matrices + 4 * k_matrix_command;
		push_4_floats(planes, METHOD(4, NV097_SET_FOG_PLANE), 0.0f, 0.0f, 1.0f, 0.0f);
		push_4_floats(planes + 5, METHOD(4, NV097_SET_EYE_POSITION), 0.0f, 0.0f, 0.0f, 1.0f);
		device->put = planes + 10;
	}
}

// The vertex programs for d3d_load_pass_through_program. An instruction of the chip is four dwords, of which the first is not used; the last
// instruction of a program has bit 0 set. The three differ in what the fog goes by.
extern const dword g_pass_through_program[48];                 // by w
extern const dword g_pass_through_program_affine[44];          // by the depth
extern const dword g_pass_through_program_vertex_fog[48];      // it is the alpha of the specular color

// Loads the small vertex program for vertices that are in screen coordinates already, with scale and offset as its constants. There are three, which
// take the fog from different places: from the alpha of the vertex's specular color (k_fog_from_vertex), from the depth if the projection leaves w
// alone, or else from w. Does nothing for other vertices.
// @retail 0x3f6f40
void __stdcall d3d_load_pass_through_program(s_device *device)
{
	if (!(device->vertex_shader->flags & k_shader_transformed))
		return;
	const dword *program;
	dword count;
	if (g_render_states[_rs_fog_mode] == k_fog_from_vertex)
	{
		program = g_pass_through_program_vertex_fog;
		count = sizeof(g_pass_through_program_vertex_fog) / 4;
	}
	else if (device->flags & k_device_affine)
	{
		count = sizeof(g_pass_through_program_affine) / 4;
		program = g_pass_through_program_affine;
	}
	else
	{
		program = g_pass_through_program;
		count = sizeof(g_pass_through_program) / 4;
	}
	push_dword *push = reserve_push(count + 13 + k_program_commands);
	push_1(push, METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD), 0);
	push[2] = METHOD(8, NV097_SET_TRANSFORM_CONSTANT);
	float w = g_render_states[_rs_depth_test] == k_depth_test_by_w ? device->depth_scale * device->inverse_far_w : 1.0f;
	((float *)push)[3] = device->scale_x;
	((float *)push)[4] = device->scale_y;
	((float *)push)[5] = device->depth_scale;
	((float *)push)[6] = w;
	float half = 0.0f;
	if (is_antialiased(device))
		half = 0.5f;
	((float *)push)[7] = device->offset_x - half;
	((float *)push)[8] = device->offset_y - half;
	((float *)push)[9] = 0.0f;
	((float *)push)[10] = 0.0f;
	push_1(push + 11, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_LOAD), 0);
	device->put = d3d_push_program(push + 13, program, count);
}

// Sets the vertex shader: an odd handle is a shader record + 1, an even one a vertex format code. A shader with a program has it loaded to place 0.
// For the others, colors that the vertices do not have become white (diffuse) or 0 (specular).
// @retail 0x3f7060
void __stdcall d3d_set_vertex_shader(dword handle)
{
	s_device *device = g_current_device;
	dword flags = device->vertex_shader->flags;
	dword sizes = device->vertex_shader->coordinate_counts;
	s_shader *shader;
	if (handle & 1)
	{
		shader = FROM_SHORT_ADDRESS(s_shader, handle - 1);
		if (shader->flags & k_shader_program)
		{
			d3d_load_shader(handle, 0);
			d3d_select_shader(handle, 0);
			return;
		}
	}
	else
	{
		shader = &g_format_shader;
		d3d_shader_from_format(shader, handle);
	}
	// what has to be sent again before the next draw
	g_changes |= k_changed_shader;
	if (sizes != shader->coordinate_counts)
		g_changes |= k_changed_texture_matrices;
	if (flags != shader->flags)
		g_changes |= k_changed_matrices | k_changed_texture_matrices | k_changed_lighting;
	device->vertex_shader_handle = handle;
	device->vertex_shader = shader;
	device->program_start = 0;
	// the colors that the vertices do not have
	push_dword *push = begin_push(device);
	if (!(shader->flags & k_shader_diffuse))
	{
		push_1(push, METHOD(1, NV097_SET_VERTEX_DATA4UB + _element_diffuse * 4), 0xffffffff);
		push += 2;
	}
	if (!(shader->flags & k_shader_specular))
	{
		push_1(push, METHOD(1, NV097_SET_VERTEX_DATA4UB + _element_specular * 4), 0);
		push += 2;
	}
	if (!(shader->flags & k_shader_back_diffuse))
	{
		push_1(push, METHOD(1, NV097_SET_VERTEX_DATA4UB + _element_back_diffuse * 4), 0xffffffff);
		push += 2;
	}
	if (!(shader->flags & k_shader_back_specular))
	{
		push_1(push, METHOD(1, NV097_SET_VERTEX_DATA4UB + _element_back_specular * 4), 0);
		push += 2;
	}
	// how the chip works on them: with the small program for screen coordinates, or, if it was another way before, by the fixed pipeline
	if (shader->flags & k_shader_transformed)
	{
		push = d3d_push_viewport(device, push);
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_PROGRAM_START), 0);
		push_2(push + 2, METHOD(2, NV097_SET_TRANSFORM_EXECUTION_MODE), k_execute_program, 0);
		device->put = push + 5;
		d3d_load_pass_through_program(device);
		return;
	}
	if ((shader->flags ^ flags) & (k_shader_program | k_shader_transformed))
	{
		push_1(push, METHOD(1, NV097_SET_TRANSFORM_EXECUTION_MODE), k_execute_fixed);
		push += 2;
		push = d3d_push_viewport(device, push);
	}
	device->put = push;
}

// In the next four, [g_device] is the device's `put` and [g_device + 4] its `limit`. The method headers are in them as numbers:
//   41ea4h                  METHOD(1, NV097_SET_TRANSFORM_CONSTANT_LOAD): the index of the first constant
//   100b80h, 400b80h, 0b80h METHOD(4, NV097_SET_TRANSFORM_CONSTANT): the constants; the same with 16 dwords, and without the count

// Sets one constant of the vertex programs, four floats, and keeps a copy.
// @asm 0x3f71d0
// @retail 0x3f71d0
ASSEMBLY void __fastcall D3DDevice_SetVertexShaderConstant1_3f71d0(dword index, const float *value)
{
	__asm
	{
		push ebx
again:
		mov eax, [g_device]
		add eax, 1ch
		cmp eax, [g_device + 4]
		jae full
		mov [g_device], eax
		mov dword ptr [eax - 1ch], 41ea4h
		mov [eax - 18h], ecx
		mov dword ptr [eax - 14h], 100b80h
		shl ecx, 4
		lea ecx, g_shader_constants[ecx]
		mov ebx, [edx]
		mov [eax - 10h], ebx
		mov [ecx], ebx
		mov ebx, [edx + 4]
		mov [eax - 0ch], ebx
		mov [ecx + 4], ebx
		mov ebx, [edx + 8]
		mov [eax - 8], ebx
		mov [ecx + 8], ebx
		mov ebx, [edx + 0ch]
		mov [eax - 4], ebx
		mov [ecx + 0ch], ebx
		pop ebx
		ret
full:                            // no room: makes some, which moves `put`, and starts over
		push edx
		push ecx
		call D3DDevice_MakeSpace
		pop ecx
		pop edx
		jmp again
	}
}

// Sets one constant without keeping a copy.
// @asm 0x3f7230
// @retail 0x3f7230
ASSEMBLY void __fastcall D3DDevice_SetVertexShaderConstant1_3f7230(dword index, const float *value)
{
	__asm
	{
again:
		mov eax, [g_device]
		add eax, 1ch
		cmp eax, [g_device + 4]
		jae full
		mov [g_device], eax
		mov dword ptr [eax - 1ch], 41ea4h
		mov [eax - 18h], ecx
		mov dword ptr [eax - 14h], 100b80h
		mov ecx, [edx]
		mov [eax - 10h], ecx
		mov ecx, [edx + 4]
		mov [eax - 0ch], ecx
		mov ecx, [edx + 8]
		mov [eax - 8], ecx
		mov ecx, [edx + 0ch]
		mov [eax - 4], ecx
		ret
full:                            // no room: makes some, which moves `put`, and starts over
		push edx
		push ecx
		call D3DDevice_MakeSpace
		pop ecx
		pop edx
		jmp again
	}
}

// Sets four constants, a matrix, and keeps a copy.
// @asm 0x3f7280
// @retail 0x3f7280
ASSEMBLY void __fastcall D3DDevice_SetVertexShaderConstant4_3f7280(dword index, const float *matrix)
{
	__asm
	{
		mov eax, [g_device]
		add eax, 4ch
		cmp eax, [g_device + 4]
		jae full
		mov [g_device], eax
		movq mm0, [edx]
		movq mm1, [edx + 8]
		movq mm2, [edx + 10h]
		movq mm3, [edx + 18h]
		movq mm4, [edx + 20h]
		movq mm5, [edx + 28h]
		movq mm6, [edx + 30h]
		movq mm7, [edx + 38h]
		mov dword ptr [eax - 4ch], 41ea4h
		mov [eax - 48h], ecx
		shl ecx, 4
		lea ecx, g_shader_constants[ecx]
		mov dword ptr [eax - 44h], 400b80h
		movq [eax - 40h], mm0
		movq [ecx], mm0
		movq [eax - 38h], mm1
		movq [ecx + 8], mm1
		movq [eax - 30h], mm2
		movq [ecx + 10h], mm2
		movq [eax - 28h], mm3
		movq [ecx + 18h], mm3
		movq [eax - 20h], mm4
		movq [ecx + 20h], mm4
		movq [eax - 18h], mm5
		movq [ecx + 28h], mm5
		movq [eax - 10h], mm6
		movq [ecx + 30h], mm6
		movq [eax - 8], mm7
		movq [ecx + 38h], mm7
		emms
		ret
full:
		push edx
		push ecx
		call D3DDevice_MakeSpace
		pop ecx
		pop edx
		jmp D3DDevice_SetVertexShaderConstant4_3f7280
	}
}

// Sets any number of constants without keeping a copy, 16 dwords at a time as long as that many are left. `count` counts dwords, not
// constants.
// @asm 0x3f7330
// @retail 0x3f7330
ASSEMBLY void __fastcall D3DDevice_SetVertexShaderConstants_3f7330(dword index, const void *values, dword count)
{
	__asm
	{
		push esi
		push edi
		mov edi, [g_device]
		mov esi, edx
		mov eax, [esp + 0ch]
		cmp edi, [g_device + 4]
		jae full
start:                           // esi: the constants, edi: the push buffer, eax: dwords that are left
		mov dword ptr [edi], 41ea4h
		mov [edi + 4], ecx
		add edi, 8
		cmp eax, 10h
		jae blocks
rest:                            // fewer than 16: the method with their count, and they are copied
		add edi, 4
		mov ecx, eax
		shl eax, 12h
		or eax, 0b80h
		mov [edi - 4], eax
		rep movsd
done:
		mov [g_device], edi
		emms
		pop edi
		pop esi
		ret 4
blocks:                          // 16 dwords; if there are 16 more, it checks whether the push buffer has room for them
		prefetchnta [esi + 40h]
		prefetchnta [esi + 60h]
		movq mm0, [esi]
		movq mm1, [esi + 8]
		movq mm2, [esi + 10h]
		movq mm3, [esi + 18h]
		movq mm4, [esi + 20h]
		movq mm5, [esi + 28h]
		movq mm6, [esi + 30h]
		movq mm7, [esi + 38h]
		mov dword ptr [edi], 400b80h
		movq [edi + 4], mm0
		movq [edi + 0ch], mm1
		movq [edi + 14h], mm2
		movq [edi + 1ch], mm3
		movq [edi + 24h], mm4
		movq [edi + 2ch], mm5
		movq [edi + 34h], mm6
		movq [edi + 3ch], mm7
		add edi, 44h
		sub eax, 10h
		je done
		add esi, 40h
		cmp eax, 10h
		jb rest
		cmp edi, [g_device + 4]
		jb blocks
		push eax
		mov [g_device], edi
		call D3DDevice_MakeSpace
		mov edi, eax
		pop eax
		jmp blocks
full:
		push eax
		push ecx
		call D3DDevice_MakeSpace
		mov edi, eax
		pop ecx
		pop eax
		jmp start
	}
}

// Leaves MMX mode and stops in the debugger. Nothing calls it.
// @asm 0x3f7400
// @retail 0x3f7400
ASSEMBLY void __stdcall d3d_end_mmx_and_stop()
{
	__asm emms
	__asm int 3
}

// Copies `count` dwords into the push buffer.
__forceinline void copy_dwords(push_dword *to, const dword *from, dword count)
{
	memcpy((void *)to, from, count * 4);
}

// Finds where a vertex element comes from: the address of the first one in its stream, and the word for the chip with stride and format.
__forceinline void put_slot(push_dword *place, dword *format, const s_shader::s_slot &slot, const s_stream *streams)
{
	const s_stream &stream = streams[slot.stream];
	*place = slot.offset + stream.buffer->data + stream.offset;
	*format = (stream.stride << 8) + slot.format;
}

// Gives back the references to the buffers of the streams that are set, each marked as in use until the next fence.
__forceinline void release_direct_streams(s_device *device)
{
	for (dword i = 0; i < device->stream_count; i++)
	{
		s_resource *buffer = device->streams[i].buffer;
		buffer->lock = device->time;
		release_internal_reference(buffer);
	}
}

// Lets the vertices come from streams that the title gives directly, past the usual stream sources. There may be 16, and each needs a buffer. All 16
// slots of the shader must name one of these streams, even those that the vertices do not have, because each is looked up. The device holds a
// reference to each buffer. Handle 0 goes back to the usual sources.
// @retail 0x3f7440
void __stdcall d3d_set_direct_streams(dword handle, dword count, const s_stream *streams)
{
	s_device *device = g_current_device;
	if (handle == 0)
	{
		g_changes = g_changes & ~k_changed_direct_streams | k_changed_shader;
		release_direct_streams(device);
		device->stream_count = 0;
		return;
	}
	for (dword i = 0; i < count; i++)
		streams[i].buffer->common += k_resource_use;
	release_direct_streams(device);
	g_changes = g_changes & ~k_changed_shader | k_changed_direct_streams;
	device->direct_shader = handle;
	device->stream_count = count;
	memcpy(device->streams, streams, count * sizeof(s_stream));
	push_dword *push = begin_push(device);
	const s_shader *shader = FROM_SHORT_ADDRESS(const s_shader, handle - 1);
	dword formats[k_vertex_input_count];
	push[0] = METHOD(k_vertex_input_count, NV097_SET_VERTEX_DATA_ARRAY_OFFSET);
	for (dword i = 0; i < k_vertex_input_count; i++)
	{
		put_slot(push + 1 + i, &formats[i], shader->slots[i], streams);
	}
	push[1 + k_vertex_input_count] = METHOD(k_vertex_input_count, NV097_SET_VERTEX_DATA_ARRAY_FORMAT);
	copy_dwords(push + 2 + k_vertex_input_count, formats, k_vertex_input_count);
	device->put = push + 2 * (1 + k_vertex_input_count);
}

// Returns the bits of a pixel in this format.
__forceinline dword bits_of(dword format) { return g_format_properties[format] & k_property_bits; }

// Returns the bytes of a line; for the compressed formats, which store blocks of 4 x 4 pixels in 8 or 16 bytes, those of a line of blocks.
// d3d_surface_pitch says what is odd about that.
__forceinline dword bytes_for(int format, dword width)
{
	switch (format)
	{
	case k_format_dxt1:
		return width * 2;
	case k_format_dxt3:
	case k_format_dxt5:
		return width * 4;
	default:
		return bits_of(format) * width >> 3;
	}
}

// Returns the bytes from one line of a surface to the next, see d3d_surface_pitch. This one is for use in line.
__forceinline dword pitch_of(const s_surface *surface)
{
	if (surface->size == 0)
		return bytes_for(FORMAT_CODE(surface), 1 << LOG_WIDTH(surface->format));
	return (((const byte *)&surface->size)[3] + 1) * k_pitch_unit;
}

// Returns the bytes from one line of a surface to the next; for compressed formats from one line of blocks to the next. As in the original a
// compressed texture that is only 1 or 2 pixels wide gets less than the 8 or 16 bytes of the block that its line takes. The same as
// pitch_of, but written out only for the compiler: docs/STEERED.md.
// @retail 0x3f7600
dword __stdcall d3d_surface_pitch(s_surface *surface)
{
	if (surface->size == 0)
	{
		dword width = 1 << LOG_WIDTH(surface->format);
		switch ((int)FORMAT_CODE(surface))
		{
		case k_format_dxt1:
			return width * 2;
		case k_format_dxt3:
		case k_format_dxt5:
			return width * 4;
		default:
			return (g_format_properties[FORMAT_CODE(surface)] & k_property_bits) * width >> 3;
		}
	}
	return (((const byte *)&surface->size)[3] + 1) * k_pitch_unit;
}

// Returns the bytes of the first level of a surface; of a cube one face, of a volume one slice.
// @retail 0x3f7660
dword __stdcall d3d_first_level_size(const s_surface *surface)
{
	dword format = surface->format_code();
	dword bits = bits_of(format);
	dword size = surface->size;
	dword least_log = is_compressed(format) ? 2 : 0;      // a level takes the memory of a block at least
	if (size == 0)
	{
		dword log_width = LOG_WIDTH(surface->format);
		if (least_log > log_width)
			log_width = least_log;
		dword log_height = LOG_HEIGHT(surface->format);
		return (1 << (log_width + (least_log > log_height ? least_log : log_height))) * bits >> 3;
	}
	return LINEAR_HEIGHT(size) * LINEAR_PITCH(size);
}

extern float g_unused_table[24];

// Fills a table of 24 values when the game starts. Nothing in the executable reads the table, so its meaning is not known.
// @retail 0x3f76e0
void d3d_fill_unused_table()
{
	dword *values = (dword *)g_unused_table;
	g_unused_table[0] = -100000000.0f;
	g_unused_table[1] = -100000000.0f;
	g_unused_table[2] = 100000000.0f;
	g_unused_table[3] = 100000000.0f;
	g_unused_table[4] = 0.0f;
	values[5] = 0xff;
	values[6] = 0x80004;
	values[7] = 0xffffff;
	values[8] = 4;
	values[9] = 4;
	values[10] = 0xbb;
	values[11] = 8;
	values[12] = 0;
	values[13] = 4;
	values[14] = 0;
	g_unused_table[15] = 64.0f;
	values[16] = 0xffff;
	values[17] = 0xffff;
	values[18] = 0x10;
	values[19] = 0xff;
	values[20] = 0xffff0101;
	values[21] = 0x60;
	values[22] = 0xffff0101;
	g_unused_table[23] = 1.0f;
}

// Gives the device other buffers and another video mode. Waits for the chip and for a picture that is still to be shown. On
// failure of the buffers they are all freed again; if there is no such video mode, the new buffers stay, but nothing makes them the render target.
// The error is returned.
// @retail 0x3f77c0
HRESULT __stdcall D3DDevice_Reset(const s_parameters *parameters)
{
	s_device *device = g_current_device;
	d3d_wait_for_fence(device->time, k_wait_for_all);
	s_miniport *miniport = &device->miniport;
	wait_for_flip(miniport);
	d3d_free_buffers(device);
	HRESULT hr = d3d_create_buffers(parameters, device);
	if (FAILED(hr))
	{
		d3d_free_buffers(device);
		return hr;
	}
	hr = miniport->choose_video_mode(parameters->width, parameters->height, parameters->refresh, parameters->flags, parameters->format,
		d3d_surface_pitch(device->front_buffer));
	if (FAILED(hr))
		return hr;
	D3DDevice_SetRenderTarget(device->back_buffer, device->own_depth_buffer);
	D3DDevice_Clear(0, 0, k_clear_depth | k_clear_stencil, 0, 1.0f, 0);
	return 0;
}

// Tells the chip to wait until the old picture has left the display, if it has not been told yet and the back buffer becomes the target: the picture
// was in that buffer. Moves `push` on.
__forceinline void push_late_stall(push_dword *&push, s_device *device, const s_surface *target)
{
	if ((device->flags & k_device_stall_later) && target == device->back_buffer)
	{
		device->flags &= ~k_device_stall_later;
		push_1(push, METHOD(1, NV097_FLIP_STALL), 0);
		push += 2;
	}
}

// Sets target and depth buffer; null for the target keeps the old one, null for the depth buffer means none. The device holds a reference to each.
// The viewport becomes the whole target; of the back buffer, the part that D3DDevice_SetBackBufferScale has chosen. The scissors go.
// @retail 0x3f7870
void __stdcall D3DDevice_SetRenderTarget(s_surface *target, s_surface *depth)
{
	s_device *device = g_current_device;
	if (target == 0)
		target = device->render_target;
	add_internal_reference(target);
	if (device->render_target != 0)
	{
		touch(device, device->render_target);
		d3d_release_internal(device->render_target);
	}
	device->render_target = target;
	if (device->depth_buffer != 0)
	{
		touch(device, device->depth_buffer);
		d3d_release_internal(device->depth_buffer);
	}
	device->depth_buffer = depth;
	if (depth != 0)
	{
		add_internal_reference(depth);
		d3d_depth_scale(&device->depth_scale, depth);
		device->depth_pitch = d3d_surface_pitch(depth);
	}
	// pitch and addresses, then the tests, which need a depth buffer
	push_dword *start = begin_push(device);
	push_dword *push = start;
	dword color_data = target->data;
	dword depth_data = depth != 0 ? depth->data : 0;
	for (dword i = 0; i < 2; i++)      // pitch and addresses are sent twice, as in the original; the reason is not known
	{
		push_1(push, METHOD(1, NV097_NO_OPERATION), 0);
		push_1(push + 2, METHOD(1, NV097_SET_SURFACE_PITCH), device->depth_pitch << 16 | pitch_of(target) & 0xffff);
		push_1(push + 4, METHOD(1, NV097_NO_OPERATION), 0);
		push_1(push + 6, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
		push += 8;
		push_1(push, METHOD(1, NV097_NO_OPERATION), 0);
		push_1(push + 2, METHOD(1, NV097_SET_SURFACE_COLOR_OFFSET), color_data);
		push_1(push + 4, METHOD(1, NV097_NO_OPERATION), 0);
		push_1(push + 6, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
		push += 8;
		push_1(push, METHOD(1, NV097_NO_OPERATION), 0);
		push_1(push + 2, METHOD(1, NV097_SET_SURFACE_ZETA_OFFSET), depth_data);
		push_1(push + 4, METHOD(1, NV097_NO_OPERATION), 0);
		push_1(push + 6, METHOD(1, NV097_WAIT_FOR_IDLE), 0);
		push += 8;
	}
	push = d3d_push_control(push, device);
	push_1(push, METHOD(1, NV097_SET_DEPTH_TEST_ENABLE), g_render_states[_rs_depth_test] != 0 && device->depth_buffer != 0 ? 1 : 0);
	push_1(push + 2, METHOD(1, NV097_SET_STENCIL_TEST_ENABLE), g_render_states[_rs_stencil] != 0 && device->depth_buffer != 0 ? 1 : 0);
	push += 4;
	push_late_stall(push, device, target);
	device->put = push;
	device->target_format = d3d_target_format(target, depth);
	d3d_update_scale(device, &g_whole_viewport);
	D3DDevice_SetRenderState_Dxt1NoiseEnable(g_render_states[_rs_noise]);
}

// Sets a target and a depth buffer of the same size, format and pitch as those before. So only their addresses are sent, and the switches of the
// depth test and the stencil test, which are off without a depth buffer. If the target is the back buffer and the chip has not been told yet to wait
// until that has left the display, that is sent too. Neither the new target nor the old one may be null here. `flags` is not looked at.
// @retail 0x3f7b30
void __stdcall D3DDevice_SetRenderTargetFast(s_surface *target, s_surface *depth, dword flags)
{
	s_device *device = g_current_device;
	add_internal_reference(target);
	touch(device, device->render_target);
	d3d_release_internal(device->render_target);
	device->render_target = target;
	if (device->depth_buffer != 0)
	{
		touch(device, device->depth_buffer);
		d3d_release_internal(device->depth_buffer);
	}
	device->depth_buffer = depth;
	push_dword *push = begin_push(device);
	dword data = target->data;      // both addresses are sent twice here too
	push_1(push, METHOD(1, NV097_SET_SURFACE_COLOR_OFFSET), data);
	push_1(push + 2, METHOD(1, NV097_SET_SURFACE_COLOR_OFFSET), data);
	if (depth == 0)
	{
		push_1(push + 4, METHOD(1, NV097_SET_DEPTH_TEST_ENABLE), 0);
		push_1(push + 6, METHOD(1, NV097_SET_STENCIL_TEST_ENABLE), 0);
		push += 8;
	}
	else
	{
		add_internal_reference(depth);
		data = depth->data;
		push_1(push + 4, METHOD(1, NV097_SET_SURFACE_ZETA_OFFSET), data);
		push_1(push + 6, METHOD(1, NV097_SET_SURFACE_ZETA_OFFSET), data);
		push_1(push + 8, METHOD(1, NV097_SET_DEPTH_TEST_ENABLE), g_render_states[_rs_depth_test] != 0);
		push_1(push + 10, METHOD(1, NV097_SET_STENCIL_TEST_ENABLE), g_render_states[_rs_stencil]);
		push += 12;
	}
	push_late_stall(push, device, target);
	device->put = push;
}
