// Direct3D runtime: the device, its push buffer and the resource headers.
#pragma once
#include "xl.h"

typedef float vector4[4];

struct s_resource            // every resource starts with these three
{
	dword common;            // reference count in the low half, type at 0x70000
	dword data;
	dword lock;
};

struct s_surface : s_resource    // textures and surfaces
{
	dword format;
	dword size;              // 0 for power-of-two formats, else width - 1, height - 1 and pitch
	s_resource *parent;

	dword width() const { return size != 0 ? (size & 0xfff) + 1 : 1 << ((format >> 20) & 0xf); }
	dword height() const { return size != 0 ? ((size >> 12) & 0xfff) + 1 : 1 << ((format >> 24) & 0xf); }
	dword format_code() const { return ((const byte *)&format)[1]; }
};

struct s_fence { dword time; dword *push; };

struct s_shader
{
	dword field_0;
	dword flags;
};

struct s_channel            // the user registers of the push buffer channel
{
	byte unknown_0[0x40];
	volatile dword put;
	volatile dword get;
};

struct s_device
{
	dword *put;             // next free dword of the push buffer
	dword *limit;
	dword flags;
	dword unknown_c[4];
	dword field_1c;
	dword field_20;
	dword *push_start;
	dword *push_end;
	dword time;             // number of the next fence
	volatile dword *gpu_time;
	dword segment;
	dword segment_mask;
	dword field_3c;
	dword wraps;
	dword wrap_size;
	s_fence *segments;
	dword unknown_4c[4];
	dword *cached_get;
	dword cached_wraps;
	s_fence recent[64];
	byte unknown_264[0x764 - 0x264];
	s_resource *recording;
	dword recorded;
	dword field_76c;
	dword *field_770;
	dword unknown_774[4];
	dword field_784;
	dword unknown_788[2];
	dword field_790;
	s_shader *vertex_shader;
	byte unknown_798[0x934 - 0x798];
	byte *registers;
	dword field_938;
	float field_93c;
	dword field_940;
	float field_944;
	float field_948;
	dword field_94c;
	dword field_950;
	dword field_954;
	dword field_958;
	float field_95c;
	float field_960;
	float field_964;
	dword field_968;
	float field_96c;
	float field_970;
	dword unknown_974[3];
	float matrix_980[0x140];
	byte unknown_e80[0xee0 - 0xe80];
	dword viewport_x;
	dword viewport_y;
	dword viewport_width;
	dword viewport_height;
	float viewport_near;
	float viewport_far;
	float field_ef8;
	float field_efc;
	byte unknown_f00[0x19fc - 0xf00];
	void (__cdecl *callback)(dword);
	dword callback_time;
	s_surface *render_target;
	s_surface *depth_buffer;
	dword field_1a0c;
	dword field_1a10;
	s_surface *back_buffer;
	s_surface *front_buffer;
	byte unknown_1a1c[0x1c08 - 0x1a1c];
	float field_1c08;
	float field_1c0c;
	float field_1c10;
	float field_1c14;
	byte field_1c18;
	byte unknown_1c19[7];
	s_channel *channel;
	dword field_1c24;
	byte *field_1c28;
	byte unknown_1c2c[0x1dcc - 0x1c2c];
	dword event_1dcc[4];
	byte unknown_1ddc[8];
	dword field_1de4;
	byte unknown_1de8[0x2428 - 0x1de8];
	dword field_2428;
	dword field_242c;
	byte unknown_2430[0x2478 - 0x2430];
	dword field_2478;
	dword unknown_247c[9];
};

extern s_device data_404fe0;
extern s_device *data_407488;
extern dword data_408648;      // push buffer size
extern dword data_40864c;
extern dword data_407490;      // state that has to be sent before the next draw
extern dword data_404dd0[4][32];     // texture stage states

// render states
extern dword data_4075cc, data_4075d0, data_4075d4, data_4075d8, data_4075dc, data_4075e0, data_40760c;
extern dword data_4076b8, data_4076bc, data_4076c0, data_4076c4, data_4076c8, data_4076cc, data_4076d0, data_4076d4, data_4076d8,
	data_4076dc, data_4076e0, data_4076e4, data_4076e8, data_4076ec, data_4076f0, data_4076f4, data_4076f8, data_4076fc,
	data_407700, data_407704, data_407708, data_40770c, data_407710, data_407714, data_407718, data_40771c, data_407720,
	data_407724, data_407728, data_40772c;

dword *__stdcall function_3faae0(dword wanted, dword size);
dword *__stdcall function_3fac20();
void __stdcall function_3fac30(s_device *device);
dword __stdcall function_3fa680(dword flags);
void __stdcall function_3fa970(dword time, dword flags);
void __stdcall function_3fade0();
int __stdcall function_3fcf00(float value);

dword *__stdcall function_3f6190(s_device *device, dword *push);
dword *__stdcall function_3f6390(dword *push, s_device *device);
void __stdcall function_3f63f0(s_device *device);
void __stdcall function_3f6440();
void __stdcall function_3f6520(s_device *device, void *viewport);
void __stdcall function_3f6840();
void __stdcall function_3f6f40(s_device *device);
void __stdcall function_3f8100(void *viewport);
void __fastcall function_3f5cf0(dword method, dword value);

__forceinline dword *begin_push(s_device *device)
{
	if (device->put < device->limit)
		return device->put;
	return function_3faae0(data_408648 >> 1, data_408648);
}
