// The movie player's inverse cosine transform (after Arai, Agui and Nakajima) of one block of 8x8 coefficients:
// as it is, doubled in both directions, or added to a picture.
// @flags /O2
#include "bink_lib.h"

extern const s32 data_43c080[][64];    // what the coefficients are multiplied with, for each quality: whole blocks
extern const s32 data_43d0a0[][64];    // differences

#define TIMES(value, factor) (((value) * (factor)) >> 11)

// one transform of 8 values: the even ones, the odd ones, and the results
#define EVEN(v0, v2, v4, v6) \
	t0 = v0; \
	t1 = v2; \
	t2 = v4; \
	t3 = v6; \
	t10 = t0 + t2; \
	t11 = t0 - t2; \
	t13 = t1 + t3; \
	t12 = TIMES(t1 - t3, 2896) - t13; \
	t0 = t10 + t13; \
	t3 = t10 - t13; \
	t1 = t11 + t12; \
	t2 = t11 - t12;

#define ODD(v1, v3, v5, v7) \
	t4 = v1; \
	t5 = v3; \
	t6 = v5; \
	t7 = v7; \
	z13 = t6 + t5; \
	z10 = t6 - t5; \
	z11 = t4 + t7; \
	z12 = t4 - t7; \
	t7 = z11 + z13; \
	t11 = TIMES(z11 - z13, 2896); \
	z5 = TIMES(z10 + z12, 3784); \
	t10 = TIMES(z12, 2217) - z5; \
	t12 = TIMES(z10, -5352) + z5; \
	t6 = t12 - t7; \
	t5 = t11 - t6; \
	t4 = t10 + t5;

#define COLUMNS \
	to = block; \
	for (i = 8; i != 0; i--) \
	{ \
		if ((in[8] | in[16] | in[24] | in[32] | in[40] | in[48] | in[56]) == 0) \
		{ \
			t0 = TIMES(in[0], table[0]); \
			to[0] = t0; \
			to[8] = t0; \
			to[16] = t0; \
			to[24] = t0; \
			to[32] = t0; \
			to[40] = t0; \
			to[48] = t0; \
			to[56] = t0; \
		} \
		else \
		{ \
			EVEN(TIMES(in[0], table[0]), TIMES(in[16], table[16]), TIMES(in[32], table[32]), TIMES(in[48], table[48])) \
			ODD(TIMES(in[8], table[8]), TIMES(in[24], table[24]), TIMES(in[40], table[40]), TIMES(in[56], table[56])) \
			to[0] = t0 + t7; \
			to[56] = t0 - t7; \
			to[8] = t1 + t6; \
			to[48] = t1 - t6; \
			to[16] = t2 + t5; \
			to[40] = t2 - t5; \
			to[32] = t3 + t4; \
			to[24] = t3 - t4; \
		} \
		in++; \
		table++; \
		to++; \
	}

#define ROW \
	EVEN(from[0], from[2], from[4], from[6]) \
	ODD(from[1], from[3], from[5], from[7])

#define PIXEL(value) (((value) + 127) >> 8)

#define LOCALS \
	s32 block[64]; \
	s32 *to; \
	const s32 *from; \
	s32 i; \
	s32 t0, t1, t2, t3, t4, t5, t6, t7, t10, t11, t12, t13; \
	s32 z5, z10, z11, z12, z13;

static void transform_3eb3a0(u8 *out, u32 pitch, const s16 *in, const s32 *table)
{
	LOCALS

	COLUMNS
	from = block;
	for (i = 8; i != 0; i--)
	{
		ROW
		out[0] = (u8)PIXEL(t0 + t7);
		out[7] = (u8)PIXEL(t0 - t7);
		out[1] = (u8)PIXEL(t1 + t6);
		out[6] = (u8)PIXEL(t1 - t6);
		out[2] = (u8)PIXEL(t2 + t5);
		out[5] = (u8)PIXEL(t2 - t5);
		out[4] = (u8)PIXEL(t3 + t4);
		out[3] = (u8)PIXEL(t3 - t4);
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
		p0 = FOUR(t0 + t7, t1 + t6);
		p3 = FOUR(t1 - t6, t0 - t7);
		p2 = FOUR(t3 + t4, t2 - t5);
		p1 = FOUR(t2 + t5, t3 - t4);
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
		out[0] = (u8)(old[0] + PIXEL(t0 + t7));
		out[7] = (u8)(old[7] + PIXEL(t0 - t7));
		out[1] = (u8)(old[1] + PIXEL(t1 + t6));
		out[6] = (u8)(old[6] + PIXEL(t1 - t6));
		out[2] = (u8)(old[2] + PIXEL(t2 + t5));
		out[5] = (u8)(old[5] + PIXEL(t2 - t5));
		out[4] = (u8)(old[4] + PIXEL(t3 + t4));
		out[3] = (u8)(old[3] + PIXEL(t3 - t4));
		from += 8;
		out += pitch;
		old += 8;
	}
}
