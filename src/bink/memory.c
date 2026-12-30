// The memory of the movie player: blocks whose addresses are multiples of 32, from the functions that the game has set, or
// from malloc. Several blocks that are freed at the same time are allocated as one, see memory_reserve.c.
// @flags /O2
#include "bink_lib.h"
#include "layout_checks.h"

void *__cdecl malloc(unsigned int);    // src/libcmt/heap.cpp
void __cdecl free(void *);             // src/libcmt/heap.cpp

// What is directly in front of a block.
typedef struct s_block_head
{
	free_block release;            // 0x0: frees the memory; only set for k_block_of_game
	u8 unused[2];
	u8 kind;                       // 0x6: who allocated it, k_block_of_...
	u8 offset;                     // 0x7: how many bytes the block lies after the start of the allocated memory
} s_block_head;
CHECK_SIZE(s_block_head, 0x8);

#define HEAD(block) (((s_block_head *)(block))[-1])

#define k_block_of_malloc 0
#define k_block_of_game   3
#define k_block_alignment 32
#define k_block_extra     64                 // this many bytes more than wanted are allocated: for the head and the alignment

static allocate_block g_movie_allocate_function;
static free_block g_movie_free_function;

// Sets the functions that allocate and free memory from now on. If `allocate` is null, malloc and free are used; if not,
// `release` must not be null either. Blocks that exist already are freed by the function that was set when they were made.
// @retail 0x36d390
void __stdcall movie_memory_set_functions(allocate_block allocate, free_block release)
{
	g_movie_allocate_function = allocate;
	g_movie_free_function = release;
}

// Allocates `size` bytes at an address that is a multiple of 32. Asks the game's function first, and malloc if that returns
// null; if it returns -1, malloc is not tried. Returns 0 if there is no memory, or for a size of 0 or -1. movie_memory_free
// frees the block.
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
	offset = (u8)(k_block_extra - ADDRESS_BITS(block, k_block_alignment - 1));
	block += offset;
	HEAD(block).offset = offset;
	HEAD(block).kind = kind;
	if (kind == k_block_of_game)
		HEAD(block).release = g_movie_free_function;
	return block;
}

// Frees a block of movie_memory_allocate or movie_memory_allocate_reserved. Null is allowed.
// @retail 0x36d420
void __stdcall movie_memory_free(void *block)
{
	u8 *start;

	if (block != 0)
	{
		if (HEAD(block).kind == k_block_of_game)
		{
			start = (u8 *)block - HEAD(block).offset;
			HEAD(block).release(start);
		}
		else
			free((u8 *)block - HEAD(block).offset);
	}
}
