// Adds the differences of a block to the 8x8 pixels it was predicted from.
// @flags /O2
#include "bink_lib.h"

void __cdecl function_3ec770(void *block, void *bits, void *counts);

// the differences stand in the order in which they were packed: always two neighbours together
#define ADD_PAIR(x, y, n) \
	line[x] = from[(y) * 8 + (x)] + ((u8 *)block)[n]; \
	line[(x) + 1] = from[(y) * 8 + (x) + 1] + ((u8 *)block)[(n) + 1];

#define ADD_ROW(y, a, b, c, d) \
	ADD_PAIR(0, y, a) \
	ADD_PAIR(2, y, b) \
	ADD_PAIR(4, y, c) \
	ADD_PAIR(6, y, d)

void __stdcall function_3ecc50(u8 *to, s32 pitch, void *bits, void *counts, const u8 *from)
{
	__int64 block[8] = { 0 };
	u8 *line = to;

	function_3ec770(block, bits, counts);
	ADD_ROW(0, 0, 4, 8, 12)
	line += pitch;
	ADD_ROW(1, 2, 6, 10, 14)
	line += pitch;
	ADD_ROW(2, 24, 44, 16, 20)
	line += pitch;
	ADD_ROW(3, 26, 46, 18, 22)
	line += pitch;
	ADD_ROW(4, 28, 32, 48, 52)
	line += pitch;
	ADD_ROW(5, 30, 34, 50, 54)
	line += pitch;
	ADD_ROW(6, 36, 40, 56, 60)
	line += pitch;
	ADD_ROW(7, 38, 42, 58, 62)
}
