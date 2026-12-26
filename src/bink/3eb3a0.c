// The movie player's inverse cosine transform (after Arai, Agui and Nakajima) of one block of 8x8 coefficients:
// as it is, doubled in both directions, or added to a picture.
// @flags /O2
#include "bink_lib.h"

extern const s32 data_43c080[][64];    // what the coefficients are multiplied with, for each quality: whole blocks
extern const s32 data_43d0a0[][64];    // differences

#define TIMES(value, factor) (((value) * (factor)) >> 11)

// one transform of 8 values
#define BUTTERFLY \
	s04 = a0 + a4; \
	d04 = a0 - a4; \
	s26 = a2 + a6; \
	d26 = TIMES(a2 - a6, 2896) - s26; \
	e0 = s04 + s26; \
	e3 = s04 - s26; \
	e1 = d04 + d26; \
	e2 = d04 - d26; \
	z13 = a5 + a3; \
	z10 = a5 - a3; \
	z11 = a1 + a7; \
	z12 = a1 - a7; \
	o7 = z11 + z13; \
	z11 = TIMES(z11 - z13, 2896); \
	z5 = TIMES(z10 + z12, 3784); \
	o6 = TIMES(z10, -5352) + z5 - o7; \
	o5 = z11 - o6; \
	o4 = TIMES(z12, 2217) - z5 + o5;

#define COLUMNS \
	to = block; \
	for (i = 8; i != 0; i--) \
	{ \
		if ((u16)(in[8] | in[16] | in[24] | in[32] | in[40] | in[48] | in[56]) == 0) \
		{ \
			a0 = TIMES(in[0], table[0]); \
			to[0] = a0; \
			to[8] = a0; \
			to[16] = a0; \
			to[24] = a0; \
			to[32] = a0; \
			to[40] = a0; \
			to[48] = a0; \
			to[56] = a0; \
		} \
		else \
		{ \
			a0 = TIMES(in[0], table[0]); \
			a2 = TIMES(in[16], table[16]); \
			a4 = TIMES(in[32], table[32]); \
			a6 = TIMES(in[48], table[48]); \
			a1 = TIMES(in[8], table[8]); \
			a3 = TIMES(in[24], table[24]); \
			a5 = TIMES(in[40], table[40]); \
			a7 = TIMES(in[56], table[56]); \
			BUTTERFLY \
			to[0] = e0 + o7; \
			to[56] = e0 - o7; \
			to[8] = e1 + o6; \
			to[48] = e1 - o6; \
			to[16] = e2 + o5; \
			to[40] = e2 - o5; \
			to[32] = e3 + o4; \
			to[24] = e3 - o4; \
		} \
		in++; \
		table++; \
		to++; \
	}

#define ROW \
	a0 = from[0]; \
	a1 = from[1]; \
	a2 = from[2]; \
	a3 = from[3]; \
	a4 = from[4]; \
	a5 = from[5]; \
	a6 = from[6]; \
	a7 = from[7]; \
	BUTTERFLY

#define PIXEL(value) (((value) + 127) >> 8)

#define LOCALS \
	s32 block[64]; \
	s32 *to; \
	const s32 *from; \
	s32 i; \
	s32 a0, a1, a2, a3, a4, a5, a6, a7; \
	s32 s04, d04, s26, d26, e0, e1, e2, e3; \
	s32 z5, z10, z11, z12, z13, o4, o5, o6, o7;

static void transform_3eb3a0(u8 *out, u32 pitch, const s16 *in, const s32 *table)
{
	LOCALS

	COLUMNS
	from = block;
	for (i = 8; i != 0; i--)
	{
		ROW
		out[0] = (u8)PIXEL(e0 + o7);
		out[7] = (u8)PIXEL(e0 - o7);
		out[1] = (u8)PIXEL(e1 + o6);
		out[6] = (u8)PIXEL(e1 - o6);
		out[2] = (u8)PIXEL(e2 + o5);
		out[5] = (u8)PIXEL(e2 - o5);
		out[4] = (u8)PIXEL(e3 + o4);
		out[3] = (u8)PIXEL(e3 - o4);
		from += 8;
		out += pitch;
	}
}

#define TWICE(value) ((value) | ((value) << 8))
#define FOUR(a, b) ((u8)PIXEL(a) | ((u8)PIXEL(b) << 16))

static void transform_twice_3eb6d0(u8 *out, u32 pitch, const s16 *in, const s32 *table)
{
	LOCALS
	u8 *next;
	u32 p0, p1, p2, p3;

	next = out + pitch;
	pitch *= 2;
	COLUMNS
	from = block;
	for (i = 8; i != 0; i--)
	{
		ROW
		p0 = FOUR(e0 + o7, e1 + o6);
		p3 = FOUR(e1 - o6, e0 - o7);
		p2 = FOUR(e3 + o4, e2 - o5);
		p1 = FOUR(e2 + o5, e3 - o4);
		p0 = TWICE(p0);
		p3 = TWICE(p3);
		p2 = TWICE(p2);
		p1 = TWICE(p1);
		((u32 *)next)[0] = ((u32 *)out)[0] = p0;
		((u32 *)next)[1] = ((u32 *)out)[1] = p1;
		((u32 *)next)[2] = ((u32 *)out)[2] = p2;
		((u32 *)next)[3] = ((u32 *)out)[3] = p3;
		from += 8;
		out += pitch;
		next += pitch;
	}
}

void __stdcall function_3eba70(u8 *out, u32 pitch, const s16 *in, u32 quality)
{
	transform_3eb3a0(out, pitch, in, data_43c080[quality]);
}

void __stdcall function_3ebaa0(u8 *out, u32 pitch, const s16 *in, u32 quality)
{
	transform_twice_3eb6d0(out, pitch, in, data_43c080[quality]);
}

void __stdcall function_3ebad0(u8 *out, u32 pitch, const s16 *in, u32 quality, const u8 *old)
{
	const s32 *table = data_43d0a0[quality];
	LOCALS

	COLUMNS
	from = block;
	for (i = 8; i != 0; i--)
	{
		ROW
		out[0] = (u8)(old[0] + PIXEL(e0 + o7));
		out[7] = (u8)(old[7] + PIXEL(e0 - o7));
		out[1] = (u8)(old[1] + PIXEL(e1 + o6));
		out[6] = (u8)(old[6] + PIXEL(e1 - o6));
		out[2] = (u8)(old[2] + PIXEL(e2 + o5));
		out[5] = (u8)(old[5] + PIXEL(e2 - o5));
		out[4] = (u8)(old[4] + PIXEL(e3 + o4));
		out[3] = (u8)(old[3] + PIXEL(e3 - o4));
		from += 8;
		out += pitch;
		old += 8;
	}
}
