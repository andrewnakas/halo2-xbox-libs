// Direct3D: texture coordinate matrices.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"

// one row of the matrix; the graphics chip wants columns
__forceinline void push_row(push_dword *push, float a, float b, float c, float d)
{
	((float *)push)[0] = a;
	((float *)push)[1] = b;
	((float *)push)[2] = c;
	((float *)push)[3] = d;
}

void __stdcall function_4001f0(s_device *device)
{
	if ((device->vertex_shader->flags & 0x12) || (device->field_1928 & ~0x10) == 1)
		return;
	for (dword i = 0; i < 4; i++)
	{
		dword transform = data_404dd0[i][21];
		push_dword *start = begin_push(device);
		if (transform == 0)
		{
			push_1(start, 0x40420 + i * 4, 0);
			device->put = start + 2;
			continue;
		}
		dword index = data_404dd0[i][28];
		dword inputs;
		dword generated = index & 0xffff0000;
		if (generated != 0)
			inputs = 3;
		else
		{
			index &= 0xffff;
			inputs = device->vertex_shader->field_10 >> (index * 8) & 0xff;
			if (inputs == 0)
				inputs = 2;
		}
		push_1(start, 0x40420 + i * 4, 1);
		const float (*m)[4] = (const float (*)[4])device->matrices[2 + i];
		dword count = transform & 0xff;
		dword projected = transform >> 8 & 1;
		dword kind = (inputs << 4 | count) << 4 | (transform >> 8 & 1);
		start[2] = 0x4006c0 + i * 64;
		push_dword *push = start + 19;
		switch (kind)
		{
		case 0x220:
			push_row(start + 3, m[0][0], m[1][0], 0.0f, m[2][0]);
			push_row(start + 7, m[0][1], m[1][1], 0.0f, m[2][1]);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x230:
			push_row(start + 3, m[0][0], m[1][0], 0.0f, m[2][0]);
			push_row(start + 7, m[0][1], m[1][1], 0.0f, m[2][1]);
			push_row(start + 11, m[0][2], m[1][2], 0.0f, m[2][2]);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x231:
			push_row(start + 3, m[0][0], m[1][0], 0.0f, m[2][0]);
			push_row(start + 7, m[0][1], m[1][1], 0.0f, m[2][1]);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, m[0][2], m[1][2], 0.0f, m[2][2]);
			break;
		case 0x241:
			push_row(start + 3, m[0][0], m[1][0], 0.0f, m[2][0]);
			push_row(start + 7, m[0][1], m[1][1], 0.0f, m[2][1]);
			push_row(start + 11, m[0][2], m[1][2], 0.0f, m[2][2]);
			push_row(start + 15, m[0][3], m[1][3], 0.0f, m[2][3]);
			break;
		case 0x320:
			push_row(start + 3, m[0][0], m[1][0], m[2][0], m[3][0]);
			push_row(start + 7, m[0][1], m[1][1], m[2][1], m[3][1]);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x330:
			push_row(start + 3, m[0][0], m[1][0], m[2][0], m[3][0]);
			push_row(start + 7, m[0][1], m[1][1], m[2][1], m[3][1]);
			push_row(start + 11, m[0][2], m[1][2], m[2][2], m[3][2]);
			push_row(start + 15, 0.0f, 0.0f, 0.0f, 1.0f);
			break;
		case 0x331:
			push_row(start + 3, m[0][0], m[1][0], m[2][0], m[3][0]);
			push_row(start + 7, m[0][1], m[1][1], m[2][1], m[3][1]);
			push_row(start + 11, 0.0f, 0.0f, 0.0f, 0.0f);
			push_row(start + 15, m[0][2], m[1][2], m[2][2], m[3][2]);
			break;
		case 0x341:
			push_row(start + 3, m[0][0], m[1][0], m[2][0], m[3][0]);
			push_row(start + 7, m[0][1], m[1][1], m[2][1], m[3][1]);
			push_row(start + 11, m[0][2], m[1][2], m[2][2], m[3][2]);
			push_row(start + 15, m[0][3], m[1][3], m[2][3], m[3][3]);
			break;
		default:
			__assume(0);
		}
		device->put = push;
	}
}
