// Several blocks as one: movie_memory_reserve puts each wanted block into a list, and movie_memory_allocate_reserved then
// allocates one more block, with room for all of them after it. Freeing that one block frees them all. There is one list for
// all movies, so two threads must not open movies at the same time. These functions have a file of their own
// because the compiler must not see the body of movie_memory_allocate (memory.c), or it would put that into them.
// @flags /O2
#include "bink_lib.h"

void *__cdecl memcpy(void *, const void *, unsigned int);

#define k_first_room 32
#define k_cache_line 32              // bytes
#define k_cache_places 32            // the place of a block in the cache: its line, modulo this number

// The reserved blocks: for each one where its address goes, and its size. The two lists begin with these arrays and move to
// allocated memory when they are full.
static u32 g_movie_first_block_sizes[k_first_room];
static void **g_movie_first_block_pointers[k_first_room];
static void ***g_movie_block_pointers = g_movie_first_block_pointers;
static u32 *g_movie_block_sizes = g_movie_first_block_sizes;            // bytes
static u32 g_movie_block_room = k_first_room;                           // entries of each list
static u32 g_movie_reserved_size;                                       // bytes of all reserved blocks
static u32 g_movie_block_count;

// Reserves a block of `size` bytes: the next movie_memory_allocate_reserved allocates it and stores its address where `pointer`
// points. The size is rounded up further than needed, so that the blocks do not all begin at the same place in the cache, where
// they would push each other out: counted from the first block they begin at the places 0, 1, 3, 7, 15, 31. As in the original
// all from the sixth on begin at place 31, so that these do push each other out. Whether there was memory for longer lists is not
// checked; the player never reserves so many blocks that it needs them.
// @retail 0x36d220
void __stdcall movie_memory_reserve(void *pointer, u32 size)
{
	void ***pointers;
	u32 *sizes;
	u32 place, size_places;

	if (g_movie_block_room == g_movie_block_count)
	{
		// both lists twice as long, in one block
		pointers = (void ***)movie_memory_allocate(g_movie_block_room * (2 * sizeof(*pointers) + 2 * sizeof(*sizes)));
		memcpy(pointers, g_movie_block_pointers, g_movie_block_room * sizeof(*pointers));
		sizes = (u32 *)(pointers + g_movie_block_room * 2);
		memcpy(sizes, g_movie_block_sizes, g_movie_block_room * sizeof(*sizes));
		g_movie_block_room *= 2;
		if (g_movie_block_room != k_first_room * 2)          // the first lists were not allocated
			movie_memory_free(g_movie_block_pointers);
		g_movie_block_pointers = pointers;
		g_movie_block_sizes = sizes;
	}
	size = ROUND_UP(size, k_cache_line);
	// this block begins at `place`; it is made longer until the next one begins at 2 * place + 1
	place = (g_movie_reserved_size / k_cache_line) % k_cache_places;
	size_places = (size / k_cache_line) % k_cache_places;
	size += ((place - size_places + 1) % k_cache_places) * k_cache_line;
	g_movie_reserved_size += size;
	g_movie_block_sizes[g_movie_block_count] = size;
	g_movie_block_pointers[g_movie_block_count] = (void **)pointer;
	g_movie_block_count++;
}

// Returns how many bytes all blocks need that are reserved at the moment.
// @retail 0x36d300
u32 __stdcall movie_memory_reserved_size(void)
{
	return g_movie_reserved_size;
}

// Allocates a block of `size` bytes with all reserved ones after it, and stores their addresses where their `pointer`s point.
// movie_memory_free frees them together with it. Returns 0 if there is no memory, and then stores nothing. In both cases no
// block is reserved afterward.
// @retail 0x36d310
void *__stdcall movie_memory_allocate_reserved(u32 size)
{
	u32 i;
	u8 *block, *next;

	size = ROUND_UP(size, k_cache_line);
	block = (u8 *)movie_memory_allocate(g_movie_reserved_size + size);
	g_movie_reserved_size = 0;
	if (block != 0)
	{
		next = block + size;
		for (i = 0; i < g_movie_block_count; i++)
		{
			*g_movie_block_pointers[i] = next;
			next += g_movie_block_sizes[i];
		}
	}
	g_movie_block_count = 0;
	return block;
}
