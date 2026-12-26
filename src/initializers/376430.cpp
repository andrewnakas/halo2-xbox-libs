// Start-up and exit code of file-scope objects, the ones that are more than a copy or a constructor call.
// @flags /O2 /arch:SSE
#include "xl.h"
#include <math.h>
#include <stdlib.h>
#pragma intrinsic(cos)

extern long data_467128, data_476f5c, data_476f68, data_476f74, data_476f80;
void function_376430()
{
	data_476f5c = data_467128++;
	data_476f68 = data_467128++;
	data_476f74 = data_467128++;
	data_476f80 = data_467128++;
}

extern float data_525968, data_52595c, data_52596c, data_525960, data_525970, data_525964;
extern float data_52598c, data_525990, data_525994, data_525998, data_52599c, data_5259a0;
void function_376850()
{
	data_52598c = 1.0f / (data_525968 - data_52595c);
	data_525990 = 1.0f / (data_52596c - data_525960);
	data_525994 = 1.0f / (data_525970 - data_525964);
}

void function_3768c0()
{
	data_525998 = data_525968 / (data_525968 - data_52595c);
	data_52599c = data_52596c / (data_52596c - data_525960);
	data_5259a0 = data_525970 / (data_525970 - data_525964);
}

struct s_slot { bool used; byte unknown_1[0x16f]; };
extern bool data_525a00;
extern s_slot data_525a04[16];
void function_3769c0()
{
	s_slot *slot = data_525a04;
	long count = 16;
	do
	{
		slot->used = false;
		slot++;
	} while (--count);
	data_525a00 = false;
}

word __stdcall function_3ce184(word port);
extern word data_546a80, data_546a84;
void function_376bc0() { data_546a80 = function_3ce184(1000); }
void function_376be0() { data_546a84 = function_3ce184(80); }

extern "C" dword __stdcall GetCurrentThreadId();
extern dword data_557c88;
void function_377ef0() { data_557c88 = GetCurrentThreadId(); }

extern float data_55c2d0, data_4805b0, data_4805b4;
void function_378170() { data_55c2d0 = (float)cos(45.0); }
void function_379080() { data_4805b0 = (float)cos(0.034906586856492394); }
void function_379090() { data_4805b4 = (float)cos(0.034906586856492394); }

struct s_block;
struct c_allocator { virtual void slot_0() = 0; virtual void release(s_block *block) = 0; };
struct s_block { byte unknown_0[0x34]; c_allocator *allocator; };
extern s_block *data_51f400, *data_54d570, *data_557c6c;
void function_3796d0() { if (data_51f400) data_51f400->allocator->release(data_51f400); }
void function_379880() { if (data_54d570) data_54d570->allocator->release(data_54d570); }
void function_3798c0() { if (data_557c6c) data_557c6c->allocator->release(data_557c6c); }

struct s_table_54e8e0;
extern s_table_54e8e0 data_54e8e0;
void __stdcall function_18f548(s_table_54e8e0 *table);
void function_3778a1() { function_18f548(&data_54e8e0); }

typedef void (__cdecl *t_constructor)();
void __stdcall function_020670(void *objects, long size, long count, void (*constructor)());
void function_232d54();
void function_232d67();
struct s_array_55caf0;
extern byte data_55caf0[16][0x114], data_55dc30[16][0x84];
void function_3781d1() { function_020670(data_55caf0, sizeof(data_55caf0[0]), 16, function_232d54); }
void function_3781e8() { function_020670(data_55dc30, sizeof(data_55dc30[0]), 16, function_232d67); }

struct s_range { float minimum, maximum; bool enabled; long field_c, field_10, field_14; float field_18, field_1c; };
extern struct s_ranges { s_range ranges[3]; float minimum, maximum; bool enabled; } data_47fca4;
#define RANGE(i, on, a, b) \
	data_47fca4.ranges[i].minimum = -3.40282347e+38f; data_47fca4.ranges[i].maximum = 3.40282347e+38f; data_47fca4.ranges[i].enabled = on; \
	data_47fca4.ranges[i].field_c = a; data_47fca4.ranges[i].field_10 = b; data_47fca4.ranges[i].field_14 = -1; \
	data_47fca4.ranges[i].field_18 = 0.075f; data_47fca4.ranges[i].field_1c = 0.0f;
void function_377420()
{
	RANGE(0, true, 6, 7)
	RANGE(1, false, 1, 0)
	RANGE(2, true, 3, 2)
	data_47fca4.minimum = -3.40282347e+38f;
	data_47fca4.maximum = 3.40282347e+38f;
	data_47fca4.enabled = true;
}

// the twelve corners of an icosahedron, then the twenty of a dodecahedron would follow the same way: (0, +-g, +-1) and its rotations
struct s_point { float x, y, z; };
extern float data_55e61c;
extern s_point data_55e628[12];
void function_378930()
{
	float const g = data_55e61c;
	float const n = 0.0f - g;
#define POINT(i, a, b, c) data_55e628[i].x = a; data_55e628[i].y = b; data_55e628[i].z = c;
	POINT(0, 0.0f, g, 1.0f)
	POINT(1, 0.0f, g, -1.0f)
	POINT(2, 0.0f, n, 1.0f)
	POINT(3, 0.0f, n, -1.0f)
	POINT(4, 1.0f, 0.0f, g)
	POINT(5, 1.0f, 0.0f, n)
	POINT(6, -1.0f, 0.0f, g)
	POINT(7, -1.0f, 0.0f, n)
	POINT(8, g, 1.0f, 0.0f)
	POINT(9, g, -1.0f, 0.0f)
	POINT(10, n, 1.0f, 0.0f)
	POINT(11, n, -1.0f, 0.0f)
}

extern word data_54e898;
struct s_state_547660
{
	word field_0, field_2; dword tag_4; long field_8, field_c;
	word field_10, field_12, field_14, field_16;
	float field_18, field_1c, field_20, field_24, field_28;
	dword tag_2c; long field_30; word field_34, field_36; float field_38, field_3c;
	dword tag_40; long field_44; float field_48, field_4c, field_50, field_54;
};
extern s_state_547660 data_547660;
void function_376dd0()
{

	data_547660.field_0 = 0;

	data_547660.field_2 = 0;
	data_547660.tag_4 = 'effe';
	data_547660.field_8 = -1;
	data_547660.field_c = 0;
	data_547660.field_10 = data_54e898;
	data_547660.field_12 = 0;
	data_547660.field_14 = 0;
	data_547660.field_16 = 0;
	data_547660.field_18 = 0.0f;
	data_547660.field_1c = 0.0f;
	data_547660.field_20 = 0.0f;
	data_547660.field_24 = 0.0f;
	data_547660.field_28 = 0.0f;
	data_547660.tag_2c = 'effe';
	data_547660.field_30 = -1;
	data_547660.field_34 = 0;
	data_547660.field_36 = 0;
	data_547660.field_38 = 0.0f;
	data_547660.field_3c = 0.0f;
	data_547660.tag_40 = 'effe';
	data_547660.field_44 = -1;
	data_547660.field_48 = 0.0f;
	data_547660.field_4c = 0.0f;
	data_547660.field_50 = 0.0f;
	data_547660.field_54 = 0.0f;
}

struct s_bounds { long a, b, c, d; };
extern s_bounds data_475af0;
extern long data_470a5c, data_46dd58, data_475afc;
extern long data_55e4d4, data_55e4d8, data_55e4dc, data_55e4e0, data_55e4ec, data_55e4f0, data_55e4f4, data_55e4f8;
void function_378500()
{
	data_55e4d4 = data_470a5c;
	data_55e4d8 = data_475af0.a;
	data_55e4dc = data_475af0.b;
	data_55e4e0 = data_475af0.c;
	data_55e4ec = data_46dd58;
	data_55e4f0 = data_475af0.d;
	data_55e4f4 = data_470a5c;
	data_55e4f8 = 0;
}
