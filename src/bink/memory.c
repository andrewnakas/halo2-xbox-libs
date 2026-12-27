// The memory of the movie player: blocks at multiples of 32, from the functions that the game has set, or from malloc.
// Several blocks that shall live equally long are allocated as one, see memory_reserve.c.
// @flags /O2
#include "bink_lib.h"

void *__cdecl malloc(unsigned int);
void __cdecl free(void *);

// The two bytes in front of a block: how far it lies behind the memory that was allocated for it, and before that who
// allocated it. Before these stands the function that frees it, for k_block_of_game.
#define k_block_of_malloc 0
#define k_block_of_game   3
#define k_block_extra     64                 // more bytes than wanted

static allocate_block g_movie_allocate_function;
static free_block g_movie_free_function;

// Sets the functions that allocate and free memory from now on; null means malloc and free.
// @retail 0x36d390
void __stdcall movie_memory_set_functions(allocate_block allocate, free_block release)
{
	g_movie_allocate_function = allocate;
	g_movie_free_function = release;
}

// Allocates `size` bytes at a multiple of 32. Asks the game's function first, and malloc if that returns null; -1 from it
// means that malloc is not tried. Returns 0 if there is no memory, or for a size of 0 or -1. The bytes in front of the block
// say where it really begins, and which function frees it.
// @retail 0x36d3b0
void *__stdcall movie_memory_allocate(u32 size)
{
	u8 *block;
	u8 kind, offset;

	if (size == 0 || size == 0xffffffff)
		return 0;
	if (g_movie_allocate_function != 0)
	{
		block = (u8 *)g_movie_allocate_function(size + k_block_extra);
		if (block != 0)
		{
			if (block == (u8 *)-1)
				return 0;
			kind = k_block_of_game;
			goto found;
		}
	}
	block = (u8 *)malloc(size + k_block_extra);
	if (block == 0)
		return 0;
	kind = k_block_of_malloc;
found:
	offset = (u8)(k_block_extra - ((u32)block & 31));
	block += offset;
	block[-1] = offset;
	block[-2] = kind;
	if (kind == k_block_of_game)
		((free_block *)block)[-2] = g_movie_free_function;
	return block;
}

// Frees a block with the function that belongs to it. Null is allowed.
// @retail 0x36d420
void __stdcall movie_memory_free(void *block)
{
	u8 *start;

	if (block != 0)
	{
		if (((u8 *)block)[-2] == k_block_of_game)
		{
			start = (u8 *)block - ((u8 *)block)[-1];
			((free_block *)block)[-2](start);
		}
		else
			free((u8 *)block - ((u8 *)block)[-1]);
	}
}
