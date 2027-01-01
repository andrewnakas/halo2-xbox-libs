// Sends the matrices of the texture coordinates before a draw: the one function d3d_send_texture_matrices.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

// Writes one row of a matrix for the chip. Rows and columns are the other way round there, so most rows are made from a column of the title's matrix.
__forceinline void push_row(push_dword *push, float a, float b, float c, float d)
{
	((float *)push)[0] = a;
	((float *)push)[1] = b;
	((float *)push)[2] = c;
	((float *)push)[3] = d;
}

// Writes the first two rows, which make the first two results, for two coordinates that go in.
__forceinline void push_first_rows_of_2(push_dword *push, const float (*m)[4])
{
	push_row(push, m[0][0], m[1][0], 0.0f, m[2][0]);
	push_row(push + 4, m[0][1], m[1][1], 0.0f, m[2][1]);
}

// The same for three coordinates that go in: a column of the title's matrix as it is.
__forceinline void push_first_rows_of_3(push_dword *push, const float (*m)[4])
{
	push_row(push, m[0][0], m[1][0], m[2][0], m[3][0]);
	push_row(push + 4, m[0][1], m[1][1], m[2][1], m[3][1]);
}

// Sends the matrix of the texture coordinates for each stage that has one, and switches it off for the others. The title's matrix is rearranged for
// the number of coordinates that go in (2 or 3) and come out (2 or 3; 3 or 4 if the last one divides). Sends nothing if the fixed pipeline is not
// used.
// @retail 0x4001f0
void __stdcall d3d_send_texture_matrices(s_device *device)
{
	if (!uses_fixed_pipeline(device))
		return;
	// Visit every stage. A disabled transform needs only the command that turns its matrix off.
	for (dword i = 0; i < k_stage_count; i++)
	{
		dword transform = g_stage_states[i][_ts_transform];
		push_dword *start = begin_push(device);
		if (transform == 0)
		{
			push_1(start, METHOD(1, NV097_SET_TEXTURE_MATRIX_ENABLE) + i * 4, 0);
			device->put = start + 2;
			continue;
		}
		// Count the input coordinates from their source before choosing which rows the chip needs.
		dword index = g_stage_states[i][_ts_coordinates];
		dword inputs;
		dword generated = index & k_coordinates_generated;
		if (generated != 0)
			inputs = 3;      // they are made from a normal, a position or a reflection
		else
		{
			index &= k_coordinates_set;
			inputs = device->vertex_shader->coordinate_counts >> (index * 8) & 0xff;
			if (inputs == 0)
				inputs = 2;
		}
		push_1(start, METHOD(1, NV097_SET_TEXTURE_MATRIX_ENABLE) + i * 4, 1);
		const float (*m)[4] = (const float (*)[4])device->matrices[k_matrix_texture + i];
		dword count = transform & 0xff;
		dword kind = (inputs << 4 | count) << 4 | (transform >> 8 & 1);      // three hex digits: how many go in, how many come out, projected
		start[2] = METHOD(16, NV097_SET_TEXTURE_MATRIX) + i * 64;
		push_dword *push = start + 19;
		// Two coordinates that go in are (x, y, 1), and the title's third row moves them; the chip has (x, y, 0, 1), so that row goes to the
		// fourth place. The chip divides by its fourth result: with a projected texture that is the last one that comes out.
		switch (kind)
		{
		case 0x220:
			push_first_rows_of_2(start + 3, m);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x230:
			push_first_rows_of_2(start + 3, m);
			push_row(start + 11, m[0][2], m[1][2], 0.0f, m[2][2]);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x231:
			push_first_rows_of_2(start + 3, m);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, m[0][2], m[1][2], 0.0f, m[2][2]);
			break;
		case 0x241:
			push_first_rows_of_2(start + 3, m);
			push_row(start + 11, m[0][2], m[1][2], 0.0f, m[2][2]);
			push_row(start + 15, m[0][3], m[1][3], 0.0f, m[2][3]);
			break;
		case 0x320:
			push_first_rows_of_3(start + 3, m);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x330:
			push_first_rows_of_3(start + 3, m);
			push_row(start + 11, m[0][2], m[1][2], m[2][2], m[3][2]);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x331:
			push_first_rows_of_3(start + 3, m);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, m[0][2], m[1][2], m[2][2], m[3][2]);
			break;
		case 0x341:
			push_first_rows_of_3(start + 3, m);
			push_row(start + 11, m[0][2], m[1][2], m[2][2], m[3][2]);
			push_row(start + 15, m[0][3], m[1][3], m[2][3], m[3][3]);
			break;
		default:
			NOT_REACHED;
		}
		device->put = push;
	}
}
