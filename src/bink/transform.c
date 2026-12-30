// The movie player's inverse cosine transform (after Arai, Agui and Nakajima) of one block of 8x8 coefficients. Begin with the
// three functions at the end: they write the pixels as they are, doubled in both directions, or added to other pixels. The steps
// and their order are those of the Independent JPEG Group's public fast integer transform (jidctfst.c), with 11 bits after the
// point; written here from the machine code.
// @flags /O2
#include "bink_lib.h"

// What the coefficients are multiplied by, for each of the 16 step sizes: those of whole blocks, and of differences to a moved
// block.
extern const s32 g_transform_factors[16][64];
extern const s32 g_transform_factors_moved[16][64];

#define TIMES(value, factor) (((value) * (factor)) >> 11)

// the factors of the transform, times 2048
#define k_1_4142 2896
#define k_1_8478 3784
#define k_1_0824 2217
#define k_minus_2_6131 (-5352)

// One transform of 8 values: EVEN takes the values 0, 2, 4, 6 from t0 to t3, ODD the values 1, 3, 5, 7 from t4 to t7. They leave
// eight intermediate values there; the results for the places 0 to 7 are t0 + t7, t1 + t6, t2 + t5, t3 - t4, t3 + t4, t2 - t5,
// t1 - t6 and t0 - t7.
#define EVEN \
	t10 = t0 + t2; \
	t11 = t0 - t2; \
	t13 = t1 + t3; \
	t12 = TIMES(t1 - t3, k_1_4142) - t13; \
	EVEN_TAIL

#define EVEN_TAIL \
	t0 = t10 + t13; \
	t3 = t10 - t13; \
	t1 = t11 + t12; \
	t2 = t11 - t12;

#define ODD \
	z13 = t6 + t5; \
	z10 = t6 - t5; \
	z11 = t4 + t7; \
	z12 = t4 - t7; \
	ODD_TAIL

#define ODD_TAIL \
	t7 = z11 + z13; \
	t11 = TIMES(z11 - z13, k_1_4142); \
	z5 = TIMES(z10 + z12, k_1_8478); \
	t10 = TIMES(z12, k_1_0824) - z5; \
	t12 = TIMES(z10, k_minus_2_6131) + z5; \
	t6 = t12 - t7; \
	t5 = t11 - t6; \
	t4 = t10 + t5;

// The first half: transforms the eight columns of the coefficients into `block`. A column with nothing below its first coefficient
// needs no transform: all its values are the same.
#define COLUMNS \
	to = block; \
	for (i = 8; i != 0; i--) \
	{ \
		v7 = coefficient[56]; \
		v6 = coefficient[48]; \
		v5 = coefficient[40]; \
		v4 = coefficient[32]; \
		v3 = coefficient[24]; \
		v2 = coefficient[16]; \
		v1 = coefficient[8]; \
		if ((v1 | v2 | v3 | v4 | v5 | v6 | v7) == 0) \
		{ \
			to[0] = TIMES(coefficient[0], table[0]); \
			to[8] = TIMES(coefficient[0], table[0]); \
			to[16] = TIMES(coefficient[0], table[0]); \
			to[24] = TIMES(coefficient[0], table[0]); \
			to[32] = TIMES(coefficient[0], table[0]); \
			to[40] = TIMES(coefficient[0], table[0]); \
			to[48] = TIMES(coefficient[0], table[0]); \
			to[56] = TIMES(coefficient[0], table[0]); \
			coefficient++; \
			table++; \
			to++; \
			continue; \
		} \
		t0 = TIMES(coefficient[0], table[0]); \
		t1 = TIMES(v2, table[16]); \
		t2 = TIMES(v4, table[32]); \
		t3 = TIMES(v6, table[48]); \
		EVEN \
		t4 = TIMES(v1, table[8]); \
		t5 = TIMES(v3, table[24]); \
		t6 = TIMES(v5, table[40]); \
		t7 = TIMES(v7, table[56]); \
		ODD \
		to[0] = t0 + t7; \
		to[56] = t0 - t7; \
		to[8] = t1 + t6; \
		to[48] = t1 - t6; \
		to[16] = t2 + t5; \
		to[40] = t2 - t5; \
		to[32] = t3 + t4; \
		to[24] = t3 - t4; \
		coefficient++; \
		table++; \
		to++; \
	}

// the second half, for one row of `block`: leaves the same intermediate values t0 to t7
#define ROW \
	t10 = from[4] + from[0]; \
	t11 = from[0] - from[4]; \
	t13 = from[2] + from[6]; \
	t12 = TIMES(from[2] - from[6], k_1_4142) - t13; \
	EVEN_TAIL \
	z13 = from[5] + from[3]; \
	z10 = from[5] - from[3]; \
	z11 = from[1] + from[7]; \
	z12 = from[1] - from[7]; \
	ODD_TAIL

// Makes a pixel from a result, which has 8 bits after the point: rounded to the nearest number, a half down.
#define PIXEL(value) (((value) + 127) >> 8)

// the local variables of the macros above
#define LOCALS \
	s32 block[64]; \
	const s16 *coefficient = in; \
	s32 *to; \
	u8 *line; \
	const s32 *from; \
	s32 i; \
	s16 v1, v2, v3, v4, v5, v6, v7; \
	s32 t0, t1, t2, t3, t4, t5, t6, t7, t10, t11, t12, t13; \
	s32 z5, z10, z11, z12, z13;

// Transforms the block of coefficients `in` back and writes 8x8 pixels to `out`; `pitch` is the number of bytes from row to row.
// `table` has a factor for each coefficient. As in the original a result outside of 0..255 is not limited: its lowest 8 bits are
// written, so that a little more than white becomes black. The same goes for the sums of block_transform_add and
// block_add_differences.
// @retail 0x3eb3a0
static void transform_block(u8 *out, u32 pitch, const s16 *in, const s32 *table)
{
	LOCALS

	COLUMNS
	from = block;
	line = out;
	for (i = 8; i != 0; i--)
	{
		ROW
		line[0] = (u8)PIXEL(t0 + t7);
		line[7] = (u8)PIXEL(t0 - t7);
		line[1] = (u8)PIXEL(t1 + t6);
		line[6] = (u8)PIXEL(t1 - t6);
		line[2] = (u8)PIXEL(t2 + t5);
		line[5] = (u8)PIXEL(t2 - t5);
		line[4] = (u8)PIXEL(t3 + t4);
		line[3] = (u8)PIXEL(t3 - t4);
		from += 8;
		line += pitch;
	}
}

// TWO_PIXELS: two pixels with room after each; PIXELS_TWICE: each of these two pixels twice
#define PIXELS_TWICE(value) ((value) | ((value) << 8))
#define TWO_PIXELS(a, b) ((u8)PIXEL(a) | ((u8)PIXEL(b) << 16))

// Transforms the block of coefficients `in` back and writes each of the 8x8 pixels as a square of four: 16x16 pixels. The parameters
// are those of transform_block.
// @retail 0x3eb6d0
static void transform_block_doubled(u8 *out, u32 pitch, const s16 *in, const s32 *table)
{
	LOCALS
	u8 *next;
	u32 two_rows;
	u32 p0, p1, p2, p3;

	line = out;
	next = out + pitch;
	two_rows = pitch * 2;
	COLUMNS
	from = block;
	for (i = 8; i != 0; i--)
	{
		ROW
		p0 = TWO_PIXELS(t0 + t7, t1 + t6);
		p3 = TWO_PIXELS(t1 - t6, t0 - t7);
		p2 = TWO_PIXELS(t3 + t4, t2 - t5);
		p1 = TWO_PIXELS(t2 + t5, t3 - t4);
		p0 = PIXELS_TWICE(p0);
		p3 = PIXELS_TWICE(p3);
		p2 = PIXELS_TWICE(p2);
		p1 = PIXELS_TWICE(p1);
		((u32 *)line)[0] = p0;
		((u32 *)line)[1] = p1;
		((u32 *)line)[2] = p2;
		((u32 *)line)[3] = p3;
		((u32 *)next)[0] = p0;
		((u32 *)next)[1] = p1;
		((u32 *)next)[2] = p2;
		((u32 *)next)[3] = p3;
		from += 8;
		line += two_rows;
		next += two_rows;
	}
}

// Transforms a block of coefficients back and writes it as 8x8 pixels. `step` is the number of the step size, 0 to 15: the
// larger, the coarser the block was packed.
// @retail 0x3eba70
void __stdcall block_transform(u8 *out, u32 pitch, const s16 *in, u32 step)
{
	transform_block(out, pitch, in, g_transform_factors[step]);
}

// Transforms a block of coefficients back and writes it enlarged to 16x16 pixels.
// @retail 0x3ebaa0
void __stdcall block_transform_doubled(u8 *out, u32 pitch, const s16 *in, u32 step)
{
	transform_block_doubled(out, pitch, in, g_transform_factors[step]);
}

// Transforms a block of coefficients back, and writes its sums with the 8x8 pixels `old`, which are one after the other. The sums
// are not limited, see transform_block.
// @retail 0x3ebad0
void __stdcall block_transform_add(u8 *out, u32 pitch, const s16 *in, u32 step, const u8 *old)
{
	const s32 *table = g_transform_factors_moved[step];
	const u8 *add;
	LOCALS

	COLUMNS
	from = block;
	line = out;
	add = old;
	for (i = 8; i != 0; i--)
	{
		ROW
		line[0] = (u8)(add[0] + PIXEL(t0 + t7));
		line[7] = (u8)(add[7] + PIXEL(t0 - t7));
		line[1] = (u8)(add[1] + PIXEL(t1 + t6));
		line[6] = (u8)(add[6] + PIXEL(t1 - t6));
		line[2] = (u8)(add[2] + PIXEL(t2 + t5));
		line[5] = (u8)(add[5] + PIXEL(t2 - t5));
		line[4] = (u8)(add[4] + PIXEL(t3 + t4));
		line[3] = (u8)(add[3] + PIXEL(t3 - t4));
		from += 8;
		line += pitch;
		add += 8;
	}
}
