// Several blocks as one: a list of wanted blocks (movie_memory_reserve), which are allocated together with the next larger
// one (movie_memory_allocate_reserved) and freed with it. There is one list for all, so two threads must not open
// movies at the same time. A file of its own: it must not see movie_memory_allocate.
// @flags /O2
#include "bink_lib.h"

void *__cdecl memcpy(void *, const void *, unsigned int);

#define k_first_room 32

static u32 g_movie_first_block_sizes[k_first_room];
static void **g_movie_first_block_pointers[k_first_room];
static void ***g_movie_block_pointers = g_movie_first_block_pointers;   // where the addresses of the blocks go
static u32 *g_movie_block_sizes = g_movie_first_block_sizes;            // bytes
static u32 g_movie_block_room = k_first_room;    // of both lists
static u32 g_movie_reserved_size;              // bytes of all blocks
static u32 g_movie_block_count;

// Adds a block of `size` bytes to those that movie_memory_allocate_reserved allocates in one piece; its address goes to where
// `pointer` points then.
// Sizes are rounded up so that the blocks begin on different lines of the cache. As in the original, from the sixth block on
// all begin on the same line, and nothing checks whether the list could grow.
// @retail 0x36d220
void __stdcall movie_memory_reserve(void *pointer, u32 size)
{
	void ***pointers;
	u32 *sizes;
	u32 line, size_line;

	if (g_movie_block_room == g_movie_block_count)
	{
		// both lists twice as long, in one block
		pointers = (void ***)movie_memory_allocate(g_movie_block_room * 16);
		memcpy(pointers, g_movie_block_pointers, g_movie_block_room * 4);
		sizes = (u32 *)(pointers + g_movie_block_room * 2);
		memcpy(sizes, g_movie_block_sizes, g_movie_block_room * 4);
		g_movie_block_room *= 2;
		if (g_movie_block_room != k_first_room * 2)          // the first lists were not allocated
			movie_memory_free(g_movie_block_pointers);
		g_movie_block_pointers = pointers;
		g_movie_block_sizes = sizes;
	}
	size = (size + 31) & ~31;
	// in lines of the cache (32 bytes), modulo 32: this block begins at `line`, the next one at 2 * line + 1
	line = (g_movie_reserved_size >> 5) & 31;
	size_line = (size >> 5) & 31;
	size += ((line - size_line + 1) & 31) * 32;
	g_movie_reserved_size += size;
	g_movie_block_sizes[g_movie_block_count] = size;
	g_movie_block_pointers[g_movie_block_count] = (void **)pointer;
	g_movie_block_count++;
}

// Returns the bytes that all blocks reserved so far need.
// @retail 0x36d300
u32 __stdcall movie_memory_reserved_size(void)
{
	return g_movie_reserved_size;
}

// Allocates a block of `size` bytes with all reserved ones behind it, and sets their pointers. movie_memory_free frees them
// together with it. Returns 0 if there is no memory, and leaves the pointers as they were. The list is empty afterwards in
// both cases.
// @retail 0x36d310
void *__stdcall movie_memory_allocate_reserved(u32 size)
{
	u32 i;
	u8 *block, *next;

	size = (size + 31) & ~31;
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
