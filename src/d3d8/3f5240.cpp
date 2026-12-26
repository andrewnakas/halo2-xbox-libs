// Direct3D render states: each writes its method and value to the push buffer and keeps a copy.
// @flags /O2
// @ltcg
#include "xl.h"

struct s_device
{
	dword *put;        // next free dword of the push buffer
	dword *limit;
	dword flags;
	byte unknown_c[0x784 - 0xc];
	dword field_784;
	byte unknown_788[0x1a08 - 0x788];
	dword depth_buffer;
};

extern s_device *data_407488;
extern dword data_408648;      // push buffer size
extern dword data_4076f4, data_407708, data_4076c0, data_4076e0, data_4076e4, data_4076d0, data_407490, data_4076e8;

dword *__fastcall function_3faae0(dword wanted, dword size);

__forceinline dword *begin_push(s_device *device)
{
	if (device->put < device->limit)
		return device->put;
	return function_3faae0(data_408648 >> 1, data_408648);
}

void __stdcall function_3f52f0(dword value)
{
	s_device *device = data_407488;
	dword *push = begin_push(device);
	push[0] = 0x80320;
	push[1] = value;
	push[2] = value;
	device->put = push + 3;
	data_4076f4 = value;
}

void __stdcall function_3f5330(dword value)
{
	s_device *device = data_407488;
	dword *push = begin_push(device);
	push[0] = 0x41e6c;
	push[1] = value - 0x200;
	device->put = push + 2;
	data_407708 = value;
}

void __stdcall function_3f56c0(dword value)
{
	s_device *device = data_407488;
	if (device->field_784 == 0)
	{
		dword *push = begin_push(device);
		*push++ = 0x400a60;
		for (dword i = 0; i < 16; i++)
			*push++ = value;
		device->put = push;
	}
	data_4076e8 = value;
}
