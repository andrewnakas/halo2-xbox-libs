// Memory of the movie player: aligned blocks from the functions the game has set, or from malloc.
// @flags /O2
#include "bink_lib.h"

void *__cdecl malloc(unsigned int);
void __cdecl free(void *);

typedef void *(__stdcall *allocate_block)(u32 size);
typedef void (__stdcall *release_block)(void *block);


static allocate_block data_484af4;
static release_block data_484af8;

void __stdcall function_36d390(allocate_block allocate, release_block release)
{
	data_484af4 = allocate;
	data_484af8 = release;
}

void *__stdcall function_36d3b0(u32 size)
{
	u8 *block;
	u8 kind, offset;

	if (size == 0 || size == 0xffffffff)
		return 0;
	if (data_484af4 != 0)
	{
		block = (u8 *)data_484af4(size + 64);
		if (block != 0)
		{
			if (block == (u8 *)-1)
				return 0;
			kind = 3;
			goto found;
		}
	}
	block = (u8 *)malloc(size + 64);
	if (block == 0)
		return 0;
	kind = 0;
found:
	offset = (u8)(64 - ((u32)block & 31));
	block += offset;
	block[-1] = offset;
	block[-2] = kind;
	if (kind == 3)
		((release_block *)block)[-2] = data_484af8;
	return block;
}

void __stdcall function_36d420(void *block)
{
	u8 *start;

	if (block != 0)
	{
		if (((u8 *)block)[-2] == 3)
		{
			start = (u8 *)block - ((u8 *)block)[-1];
			((release_block *)block)[-2](start);
		}
		else
			free((u8 *)block - ((u8 *)block)[-1]);
	}
}
