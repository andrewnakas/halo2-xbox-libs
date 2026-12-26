// Memory of the movie player: a list of wanted blocks that is allocated as one piece, and the allocation functions
// the game can replace.
// @flags /O2
#include "bink_lib.h"

void *__cdecl memcpy(void *, const void *, unsigned int);

static u32 data_4849d0[32];
static void **data_484a50[32];
static void ***data_466d60 = data_484a50;   // where the addresses of the wanted blocks go
static u32 *data_466d64 = data_4849d0;      // their sizes
static u32 data_466d68 = 32;                // room in both lists
static u32 data_484ad0;                     // bytes wanted
static u32 data_484ad4;                     // blocks wanted

// adds a block to the list; the blocks are spread over the lines of the cache
void __stdcall function_36d220(void **pointer, u32 size)
{
	void ***pointers;
	u32 *sizes;
	u32 line, size_line;

	if (data_466d68 == data_484ad4)
	{
		pointers = (void ***)function_36d3b0(data_466d68 * 16);
		memcpy(pointers, data_466d60, data_466d68 * 4);
		sizes = (u32 *)(pointers + data_466d68 * 2);
		memcpy(sizes, data_466d64, data_466d68 * 4);
		data_466d68 *= 2;
		if (data_466d68 != 64)
			function_36d420(data_466d60);
		data_466d60 = pointers;
		data_466d64 = sizes;
	}
	size = (size + 31) & ~31;
	line = (data_484ad0 >> 5) & 31;
	size_line = (size >> 5) & 31;
	size += ((line - size_line + 1) & 31) * 32;
	data_484ad0 += size;
	data_466d64[data_484ad4] = size;
	data_466d60[data_484ad4] = pointer;
	data_484ad4++;
}

u32 __stdcall function_36d300(void)
{
	return data_484ad0;
}

// allocates a block and all the wanted ones behind it
void *__stdcall function_36d310(u32 size)
{
	u32 i;
	u8 *block, *next;

	size = (size + 31) & ~31;
	block = (u8 *)function_36d3b0(data_484ad0 + size);
	data_484ad0 = 0;
	if (block != 0)
	{
		next = block + size;
		for (i = 0; i < data_484ad4; i++)
		{
			*data_466d60[i] = next;
			next += data_466d64[i];
		}
	}
	data_484ad4 = 0;
	return block;
}
