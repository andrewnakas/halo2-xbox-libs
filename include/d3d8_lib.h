// Direct3D runtime: the device, its push buffer and the resource headers.
#pragma once
#include "xl.h"
#include <string.h>

typedef volatile dword push_dword;   // writes to the push buffer keep their order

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

	__forceinline dword width() const { return size == 0 ? 1 << ((format >> 20) & 0xf) : (size & 0xfff) + 1; }
	__forceinline dword height() const { return size == 0 ? 1 << ((format >> 24) & 0xf) : ((size >> 12) & 0xfff) + 1; }
	__forceinline dword format_code() const { return (format & 0xff00) >> 8; }
};

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))
#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))

// the number of a surface's format; the compiler reads it from memory each time, if no variable stands between
#define FORMAT_CODE(surface) (((surface)->format & 0xff00) >> 8)

struct s_fence { dword time; push_dword *push; };

struct s_shader              // a vertex shader; its handle is the address + 1
{
	struct s_slot { dword stream, offset, format, field_c; };

	dword field_0;
	dword flags;
	dword field_8;
	dword program_size;      // dwords
	dword field_10;
	s_slot slots[16];
	dword program[1];
};

struct s_stream { s_resource *buffer; dword stride, offset; };

struct s_stream_source { dword stride, offset; s_resource *buffer; };

struct s_parameters          // how the device is to be set up
{
	dword width, height, format, buffer_count, multisample, swap_effect;
	dword field_18, field_1c;
	dword has_depth, depth_format, flags, refresh, interval;
	const s_surface *buffers[3];
	const s_surface *depth;
};

struct s_viewport { dword x, y, width, height; float near_z, far_z; };

struct s_channel            // the user registers of the push buffer channel
{
	byte unknown_0[0x40];
	volatile dword put;
	volatile dword get;
};

struct s_registers          // the graphics chip
{
	dword dwords[0x3240 / 4];
	volatile dword field_3240;
	volatile dword field_3244;
	byte unknown_3248[0x100410 - 0x3248];
	volatile dword field_100410;
	byte unknown_100414[0x400700 - 0x100414];
	volatile dword field_400700;
	byte unknown_400704[0x400b10 - 0x400704];
	volatile dword field_400b10;
};

struct s_flip { volatile dword pending; volatile dword field_4; dword field_8; };

struct s_channel;
struct s_graphics_object { dword handle; word field_4, field_6; dword kind; dword instance; };

struct s_list { s_list *next, *previous; };

struct s_event              // a kernel event
{
	byte type, absolute, size, inserted;
	dword signaled;
	s_list waiting;
};

struct s_miniport           // the display side of the driver
{
	s_registers *registers;
	dword display_pitch;
	dword display_mode;
	dword display_format;
	dword field_10;
	byte interrupt[0x70];
	byte deferred_call[0x1c];
	dword interrupts_enabled;
	dword deferred_call_pending;
	dword field_a8;
	dword field_ac;
	dword field_b0;
	dword field_b4;
	dword field_b8;
	dword field_bc;
	dword field_c0;
	byte unknown_c4[0x100 - 0xc4];
	dword channel_number;
	dword field_104;
	dword field_108[2];
	dword field_110;
	dword field_114;
	dword field_118;
	dword field_11c;
	dword unknown_120[2];
	dword field_128;
	dword field_12c;
	dword field_130;
	dword field_134;
	dword unknown_138[3];
	dword contexts[2];
	dword field_14c;
	dword field_150;
	dword field_154;
	dword field_158;
	dword field_15c;
	dword next_instance;
	void *shutdown_routine;
	dword shutdown_order;
	dword unknown_16c[2];
	s_flip flips[2];
	void (__cdecl *swap_callback)(void *);
	void (__cdecl *retrace_callback)(void *);
	s_event event_194;
	s_event event_1a4;
	dword field_1b4;
	dword field_1b8;
	dword flip_count;
	dword retrace_count;
	dword field_1c4;
	dword field_1c8;
	dword field_1cc;
	dword field_1d0;
	dword field_1d4;
	dword field_1d8;
	byte gamma[2][0x300];
	dword gamma_pending[2];
	dword gamma_index;
	byte unknown_7e8[0x818 - 0x7e8];
	dword timer_running;
	dword field_81c;
	qword field_820;
	qword field_828;
	qword alarms[2];
	int next_alarm;
	int user_alarm;
	void (__cdecl *alarm_callback)(void *);
	void *alarm_context;

	int function_3fe165();
	int function_3fe005();
	int function_3fe43d(s_graphics_object *object, s_channel **channel);
	int function_3fe49b(const s_graphics_object *object);
	void function_402418(dword channel);
	void function_3fea5b();
	int function_3fe190();
	int function_3fe1d3();
	int function_3fe254();
	void function_3fe2f3(dword index);
	int function_3fe374(dword handle, dword kind, dword address, dword limit, s_graphics_object *object);
	void function_3fe927(dword *saved);
	void function_3fe98d(qword time, dword absolute);
	dword function_3feab0();
	dword function_3fecc0();
	dword function_3fed90();
	dword function_3feea0();
	dword function_3feff0();
	void function_3ff240(dword data);
	void function_3ff548(dword address);
	void function_3ff5c6(const byte *gamma);
	void function_3fe4cb();
	void function_401c33();
	void function_401d96();
	void function_401e96();
	void function_401f65();
	void function_401f9b();
	void function_401fcb();
	void function_40203c();
	void function_4022b8();
	void function_4022f7(dword channel);
	void function_402451();
	void function_4024d6(dword a);
	void function_4026ce(dword requests, dword trigger, dword size, s_graphics_object *object);
	void function_402898();
	void function_402868(dword channel, dword instance, dword hash, dword handle, dword type);
	HRESULT function_3ff6b1(dword width, dword height, dword a, dword b, dword format, dword pitch);
	int function_3fe67f(dword index, dword memory, dword size, dword pitch, dword flags, dword start, dword offset);
	int function_3fe86a(dword index, dword offset);
};

struct s_pixel_shader { dword field_0, field_4; const dword *definition; };

struct s_tile { dword flags; dword memory; dword size, pitch, depth_start, depth_offset; };

struct s_rectangle { long left, top, right, bottom; };
struct s_point { long x, y; };

struct s_device
{
	push_dword *put;             // next free dword of the push buffer
	push_dword *limit;
	dword flags;
	dword field_c[4];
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
	push_dword *cached_get;
	dword cached_wraps;
	s_fence recent[64];
	byte unknown_264[0x764 - 0x264];
	s_resource *recording;
	dword recorded;
	dword field_76c;
	dword *field_770;
	dword field_774[4];
	struct s_pixel_shader *pixel_shader;
	dword field_788;
	dword field_78c;
	dword field_790;
	s_shader *vertex_shader;
	dword vertex_shader_handle;
	dword field_79c;
	s_resource *field_7a0;
	void *field_7a4;
	dword field_7a8;
	const struct s_light *lights[8];
	dword first_light;           // the first of the lights that are on
	dword color_sources;
	struct s_report *reports[64];
	volatile dword field_8d4;    // command of the program on the other computer, and answer
	dword field_8d8;
	byte unknown_8dc[0x924 - 0x8dc];
	s_pixel_shader own_shader;   // the one that SetPixelShaderProgram fills in
	dword field_930;
	s_registers *registers;
	dword field_938;
	float field_93c;
	dword field_940;
	float field_944;
	float field_948;
	dword depth_pitch;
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
	float matrix_980[16];
	byte unknown_9c0[0xb00 - 0x9c0];
	dword input_shader;
	dword stream_count;
	s_stream streams[16];
	byte unknown_bc8[0xc60 - 0xbc8];
	float matrices[10][16];
	dword viewport_x;
	dword viewport_y;
	dword viewport_width;
	dword viewport_height;
	float viewport_near;
	float viewport_far;
	float field_ef8;
	float field_efc;
	byte unknown_f00[0xf88 - 0xf00];
	s_resource *textures[4];
	s_resource *palettes[4];
	byte unknown_fa8[0x10a8 - 0xfa8];
	dword program[136][4];       // a copy of the vertex programs
	dword field_1928;
	dword field_192c[8];
	dword field_194c[8];
	dword field_196c;
	dword field_1970;
	dword swap_times[2];
	dword stipple[32];
	void (__cdecl *callback)(dword);
	dword callback_time;
	s_surface *render_target;
	s_surface *depth_buffer;
	dword field_1a0c;
	dword buffer_count;
	s_surface *back_buffer;      // the first of the `buffer_count` buffers
	s_surface *front_buffer;
	s_surface *third_buffer;
	s_surface *field_1a20;
	s_surface buffer_headers[3];
	s_surface depth_header;
	void *buffer_memory;
	void *extra_memory;
	void *depth_memory;
	s_surface *saved_target;
	s_surface *saved_depth;
	s_surface *saved_textures[4];
	s_viewport saved_viewport;
	s_tile tiles[8];
	s_rectangle scissors[8];
	dword scissor_count;
	dword scissors_exclusive;
	float field_1c08;
	float field_1c0c;
	float field_1c10;
	float field_1c14;
	byte field_1c18;
	byte unknown_1c19[3];
	dword field_1c1c;
	s_channel *channel;
	dword field_1c24;
	s_miniport miniport;
	dword field_2478;
	dword field_247c;
	dword field_2480;
	dword field_2484;
	void *notifiers;
	dword *field_248c;
	dword *field_2490;
	dword unknown_2494[3];

	void function_3fc530();
};

extern "C" s_device data_404fe0;
extern "C" s_device *data_407488;
extern "C" dword data_408648;      // push buffer size
extern dword data_40864c;
extern "C" dword data_407490;      // state that has to be sent before the next draw
extern "C" dword data_404dd0[4][32];     // texture stage states
extern dword data_404e40[4][32];
extern dword data_405918;
extern const byte data_403a50[];     // properties of each surface format
extern const dword data_403ad8[];
extern const dword data_43e5e8[];
extern byte data_475cbd[];
extern s_resource *data_405f68[4];

// render states, by number. Their address escapes (the game writes them), so no load moves over a store to them.
extern "C" dword data_407498[167];
#define data_4075cc data_407498[77]
#define data_4075d0 data_407498[78]
#define data_4075d4 data_407498[79]
#define data_4075d8 data_407498[80]
#define data_4075dc data_407498[81]
#define data_4075e0 data_407498[82]
#define data_40760c data_407498[93]
#define data_4076b8 data_407498[136]
#define data_4076bc data_407498[137]
#define data_4076c0 data_407498[138]
#define data_4076c4 data_407498[139]
#define data_4076c8 data_407498[140]
#define data_4076cc data_407498[141]
#define data_4076d0 data_407498[142]
#define data_4076d4 data_407498[143]
#define data_4076d8 data_407498[144]
#define data_4076dc data_407498[145]
#define data_4076e0 data_407498[146]
#define data_4076e4 data_407498[147]
#define data_4076e8 data_407498[148]
#define data_4076ec data_407498[149]
#define data_4076f0 data_407498[150]
#define data_4076f4 data_407498[151]
#define data_4076f8 data_407498[152]
#define data_4076fc data_407498[153]
#define data_407700 data_407498[154]
#define data_407704 data_407498[155]
#define data_407708 data_407498[156]
#define data_40770c data_407498[157]
#define data_407710 data_407498[158]
#define data_407714 data_407498[159]
#define data_407718 data_407498[160]
#define data_40771c data_407498[161]
#define data_407720 data_407498[162]
#define data_407724 data_407498[163]
#define data_407728 data_407498[164]
#define data_40772c data_407498[165]

// the library's public functions (C names; the game calls them)
extern "C"
{
	HRESULT __stdcall function_3f5240(dword adapter, dword type, void *window, dword flags, const s_parameters *parameters, s_device **result);
	void __stdcall function_3f52f0(dword value);
	void __stdcall function_3f5330(dword value);
	void __stdcall function_3f5370(dword value);
	void __stdcall function_3f53d0(dword value);
	void __stdcall function_3f5450(dword value);
	void __stdcall function_3f54a0(dword value);
	void __stdcall function_3f54f0(dword value);
	void __stdcall function_3f5590(dword value);
	void __stdcall function_3f5640(dword value);
	void __stdcall function_3f56c0(dword value);
	void __stdcall function_3f5730(dword value);
	void __stdcall function_3f57a0(dword value);
	void __stdcall function_3f5830(dword value);
	void __stdcall function_3f5870(dword value);
	void __stdcall function_3f58e0(dword value);
	void __stdcall function_3f5950(dword value);
	void __stdcall function_3f5970(dword value);
	void __stdcall function_3f5990(dword value);
	void __stdcall function_3f59b0(dword value);
	void __stdcall function_3f5a60(dword value);
	void __stdcall function_3f5a90(dword value);
	void __stdcall function_3f5ac0(dword value);
	void __stdcall function_3f5b00(dword value);
	void __stdcall function_3f5b20(dword value);
	void __stdcall function_3f5b40(dword value);
	void __stdcall function_3f5ba0(dword value);
	void __stdcall function_3f5bf0(dword value);
	void __stdcall function_3f5c10(dword value);
	void __stdcall function_3f5c70(dword value);
	void __fastcall function_3f5cf0(dword method, dword value);
	void __stdcall function_3f5d20(dword stage, dword value);
	void __stdcall function_3f5e30(dword stage, dword type, dword value);
	void __stdcall function_3f5ea0(dword stage, dword value);
	void __stdcall function_3f5ef0(dword stage, dword value);
	void __stdcall function_3f6c60(const dword *code, dword address);
	void __stdcall function_3f6cf0(const s_shader::s_slot *slots, dword address);
	void __stdcall function_3f6e10(dword mode);
	void __fastcall function_3f71d0(dword index, const float *value);
	void __fastcall function_3f7230(dword index, const float *value);
	void __fastcall function_3f7280(dword index, const float *matrix);
	void __fastcall function_3f7330(dword index, const void *values, dword count);
	HRESULT __stdcall function_3f77c0(const s_parameters *parameters);
	void __stdcall function_3f7870(s_surface *target, s_surface *depth);
	void __stdcall function_3f7b30(s_surface *target, s_surface *depth, dword flags);
	void __stdcall function_3f8100(void *data);
	void __stdcall function_3f8320(dword stage, s_surface *texture);
	void __stdcall function_3f84d0(dword stage, s_resource *palette);
	HRESULT __stdcall function_3f85d0(dword index);
	HRESULT __stdcall function_3f8630(dword index, dword *pixels, dword *time);
	void __stdcall function_3f8760(dword count, dword exclusive, const s_rectangle *rectangles);
	HRESULT __stdcall function_3f8ad0();
	void __stdcall function_3f8c70(dword enable);
	void __stdcall function_3f8cc0(const dword *pattern);
	dword __stdcall function_3f9d00(dword flags);
	void __stdcall function_3f9df0(float scale_x, float scale_y);
	void __stdcall function_3f9fc0(dword count, const s_rectangle *rectangles, dword flags, dword color, float z, dword stencil);
	void __stdcall function_3fa3d0(s_pixel_shader *shader);
	push_dword *__stdcall function_3fac20();
	push_dword *__stdcall function_3fae10(dword count);
	void __stdcall function_3faed0(dword type, dword start, dword count);
	void __stdcall function_3fafa0(dword type, dword count, const word *indices);
	void __stdcall function_3fb280(dword index, dword a, dword b);
	void __stdcall function_3fb2d0(int index, dword a, dword b, dword c, dword d);
	void __stdcall function_3fb330(dword index, short a, short b);
	void __stdcall function_3fb380(dword index, byte a, byte b, byte c, byte d);
	void __stdcall function_3fb3e0(dword index, dword color);
	void __stdcall function_3fb440(dword type);
	void __stdcall function_3fb480();
	dword __stdcall function_3fb640(s_resource *resource);
	dword __fastcall function_3fb710(s_resource *resource);
}

int __stdcall function_3fcf00(float value);
push_dword *__stdcall function_3faae0(dword wanted, dword size);
void __stdcall function_3fac30(s_device *device);
dword __stdcall function_3fa680(dword flags);
void __stdcall function_3fa970(dword time, dword flags);
void __stdcall function_3fade0();
int __stdcall function_3fcf00(float value);

push_dword *__stdcall function_3f6190(s_device *device, push_dword *push);
push_dword *__stdcall function_3f6390(push_dword *push, s_device *device);
void __stdcall function_3f63f0(s_device *device);
void __stdcall function_3f6440();
void __stdcall function_3f6520(s_device *device, void *viewport);
void __stdcall function_3f6840();
void __stdcall function_3f6f40(s_device *device);

// a method and its values
__forceinline void push_1(push_dword *push, dword method, dword a)
{
	push[0] = method;
	push[1] = a;
}

__forceinline void push_2(push_dword *push, dword method, dword a, dword b)
{
	push[0] = method;
	push[1] = a;
	push[2] = b;
}

__forceinline void push_3(push_dword *push, dword method, dword a, dword b, dword c)
{
	push[0] = method;
	push[1] = a;
	push[2] = b;
	push[3] = c;
}

__forceinline void push_4(push_dword *push, dword method, dword a, dword b, dword c, dword d)
{
	push[0] = method;
	push[1] = a;
	push[2] = b;
	push[3] = c;
	push[4] = d;
}

__forceinline push_dword *push_and_wait(push_dword *push, dword method, dword a)
{
	push[0] = 0x40100;
	push[1] = 0;
	push[2] = method;
	push[3] = a;
	push[4] = 0x40100;
	push[5] = 0;
	push[6] = 0x40110;
	push[7] = 0;
	return push + 8;
}

__forceinline void push_vector(push_dword *push, dword method, const float *v)
{
	((dword *)push)[0] = method;
	((float *)push)[1] = v[0];
	((float *)push)[2] = v[1];
	((float *)push)[3] = v[2];
	((float *)push)[4] = v[3];
}

__forceinline void push_color(push_dword *push, dword method, float x, float y, float z, float w)
{
	((dword *)push)[0] = method;
	((float *)push)[1] = x;
	((float *)push)[2] = y;
	((float *)push)[3] = z;
	((float *)push)[4] = w;
}

__forceinline dword as_dword(float value) { return *(dword *)&value; }
__forceinline float as_float(dword value) { return *(float *)&value; }

dword __stdcall function_3f7600(s_surface *surface);
void __stdcall function_3f6d50(dword handle, dword address);
void __stdcall function_3f7ff0(dword index, const float *matrix);
void __stdcall function_3fad50(s_resource *resource);
void __stdcall function_3fae60(push_dword *push, dword method, const dword (*matrix)[4]);
void __stdcall function_3fb520(s_resource *resource);
void __stdcall function_3fb5a0(s_resource *resource);
dword __stdcall function_3fb600(s_resource *resource);
void __stdcall function_3fc720(s_device *device);
HRESULT __stdcall function_3fc930(const s_parameters *parameters, s_device *device);
dword __stdcall function_3fd860(s_surface *target, s_surface *depth);
void __stdcall function_3fd970(float *scale, s_surface *depth);
void __stdcall function_3fd080(float *result, const float *a, const float *b);

extern s_stream_source data_408458[16];
extern s_shader data_408340;         // the shader of the current vertex format
extern s_shader data_408518;
extern "C" dword data_407738[192][4];    // vertex shader constants
extern const float data_403a98[16];  // the identity matrix
extern const s_viewport data_403b88;

__forceinline s_resource *parent_of(const s_resource *resource)
{
	return (resource->common & 0x70000) == 0x50000 ? ((const s_surface *)resource)->parent : 0;
}

__forceinline dword add_reference(s_resource *resource)
{
	if (!(resource->common & 0xffff))
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			function_3fb600(parent);
	}
	return ++resource->common & 0xffff;
}

__forceinline dword release_reference(s_resource *resource)
{
	if ((resource->common & 0xffff) == 1)
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			function_3fb640(parent);
		if (!(resource->common & 0x780000))
		{
			function_3fb520(resource);
			return 0;
		}
	}
	return --resource->common & 0xffff;
}

extern "C" void *__stdcall XMemAllocDefault(dword size, dword attributes);
extern "C" void __stdcall XMemFreeDefault(void *block, dword attributes);
void __stdcall function_0122c0(void *block, dword attributes);
dword __stdcall function_3fd780(dword format);
dword __stdcall function_3fb690(const s_surface *resource);
dword __stdcall function_3fd820(dword format, dword width);
dword __stdcall function_3fde00(dword width, dword height, dword depth, dword levels, dword format, dword pitch, dword cube, dword volume, dword *out_format, dword *out_size);
void __stdcall function_3f8690(dword index, const s_tile *tile);

__forceinline void clear_tile(dword index)
{
	s_device *device = data_407488;
	device->miniport.function_3fe86a(index, device->tiles[index].depth_offset);
	memset(&device->tiles[index], 0, sizeof(s_tile));
}

// the device keeps its own count of references at bit 19
__forceinline void add_internal_reference(s_resource *resource)
{
	if (!(resource->common & 0x780000))
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			parent->common += 0x80000;
	}
	resource->common += 0x80000;
}

__forceinline void release_internal_reference(s_resource *resource)
{
	resource->common -= 0x80000;
	if (!(resource->common & 0x78ffff))
		function_3fb520(resource);
}

__forceinline void touch(s_device *device, s_surface *surface)
{
	s_resource *resource = surface;
	if (surface->parent != 0)
		resource = surface->parent;
	resource->lock = device->time;
}

__forceinline push_dword *begin_push(s_device *device)
{
	push_dword *put = device->put;
	if (put >= device->limit)
		put = function_3faae0(data_408648 >> 1, data_408648);
	return put;
}

// room for `count` dwords in one piece
__forceinline push_dword *reserve_push(dword count)
{
	s_device *device = data_407488;
	push_dword *push = device->put;
	if (push + count < device->limit + 0x80)
		return push;
	dword size = data_408648;
	dword wanted = data_408648 >> 1;
	dword bytes = count * 4 + 0x204;
	if (bytes > wanted)
		wanted = bytes;
	if (bytes > size)
		size = bytes;
	return function_3faae0(wanted, size);
}

extern void (__stdcall *const data_403af8[])(dword);      // the render states that have a function of their own, from number 136 on
extern const dword data_43e640[];     // what each of the states 92 to 135 changes in data_407490
extern const dword data_43e6f0[];     // the method of each state below 92

__forceinline void set_render_state(int state, dword value)
{
	if (state < 92)
	{
		function_3f5cf0(data_43e6f0[state], value);
		data_407498[state] = value;
	}
	else if (state < 136)
	{
		data_407490 |= data_43e640[state - 92];
		data_407498[state] = value;
	}
	else
		data_403af8[state - 136](value);
}

__forceinline push_dword *push_two(push_dword *push, dword method, float a, float b)
{
	((dword *)push)[0] = method;
	((float *)push)[1] = a;
	((float *)push)[2] = b;
	return push + 3;
}
