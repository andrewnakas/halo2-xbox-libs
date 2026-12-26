// Colour converters of the movie player for surfaces that keep brightness and colour differences apart (YUY2): two pixels
// share four bytes. The surface's rows are copied, only the order of the bytes changes.
// @flags /O2
#define PIXEL u32
#include "convert_body.h"

#pragma code_seg("BINKYUY2")

#define GRAY_1(from) (from[0] << 16 | from[0] | 0x80008000)
#define GRAY_2(from) (from[1] << 16 | from[1] | 0x80008000)
#define GRAY_PAIR(from) (from[1] << 16 | from[0] | 0x80008000)

static void function_3f3220(u32 x, u32 count)
{
	u32 a, b;
	s32 left = count;

	while ((left -= 2) >= 0)
	{
		a = FROM[0] << 16 | FROM[0] | 0x80008000;
		b = FROM[1] << 16 | FROM[1] | 0x80008000;
		PUT_BOTH(TO, a, b)
		FROM += 2;
		TO += 8;
	}
}
