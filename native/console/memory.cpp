// The memory of a made-up console: whole pages, which a chip can read, and a pool that gives out blocks of any size. Everything new is full of the byte cd,
// and what was given back of the byte dd, so that nobody can count on zeros or go on using it unnoticed. The pool is cut into blocks in a row; each has a
// head in front of it and a guard behind it. Begin with memory_start.
#include "kernel.h"

enum { k_guard_size = 16, k_guard_byte = 0xfd, k_new_byte = 0xcd, k_free_byte = 0xdd, k_most_pages = 0x4000 };

static s_console_memory g_memory;
dword g_allocations_left, g_locked_pages;

// Counts down the allocations that a test allows. Returns false when there is no memory anymore.
static bool memory_is_left()
{
	if (g_allocations_left == 0)
		return false;
	g_allocations_left--;
	return true;
}

// ---- whole pages

const word k_page_end = 0xffff;                   // in g_page_runs: the page belongs to the block that began before it
static word g_page_runs[k_most_pages];            // of the first page of a block how many it has, 0 = free

static dword page_of(const void *address) { return (dword)((const byte *)address - g_memory.pages) / PAGE_SIZE; }

// Gives out pages side by side, whose physical addresses lie from `lowest` to `highest` and begin at a multiple of `alignment`, or 0 if there is no room. Never
// the one with the physical address 0: that is no address of memory for the libraries.
extern "C" PVOID NTAPI MmAllocateContiguousMemoryEx(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, ULONG)
{
	dword count = (size + PAGE_SIZE - 1) / PAGE_SIZE, pages = g_memory.pages_size / PAGE_SIZE, i;

	if (size > g_memory.pages_size || !memory_is_left() || g_memory.has_room != 0 && !g_memory.has_room(count))
		return 0;
	for (dword first = 0; first + count <= pages; first++)
	{
		byte *place = g_memory.pages + first * PAGE_SIZE;
		dword physical = physical_address(place);
		for (i = 0; i < count && !g_page_runs[first + i]; i++) {}
		if (i < count || physical == 0 || physical < lowest || physical + count * PAGE_SIZE - 1 > highest || (alignment > PAGE_SIZE && physical % alignment != 0))
			continue;
		for (i = 1; i < count; i++)
			g_page_runs[first + i] = k_page_end;
		g_page_runs[first] = (word)count;
		memset(place, k_new_byte, count * PAGE_SIZE);
		return place;
	}
	return 0;
}

extern "C" SIZE_T NTAPI MmQueryAllocationSize(PVOID block) { return g_page_runs[page_of(block)] * PAGE_SIZE; }

extern "C" VOID NTAPI MmFreeContiguousMemory(PVOID block)
{
	dword first = page_of(block), count = first < g_memory.pages_size / PAGE_SIZE ? g_page_runs[first] : 0;

	if (count == 0 || count == k_page_end)
		stop_with("these are no pages that could be given back", first);
	memset(block, k_free_byte, count * PAGE_SIZE);
	memset(&g_page_runs[first], 0, count * sizeof(g_page_runs[0]));
}

dword kernel_count_pages()
{
	dword count = 0;
	for (dword page = 0; page < g_memory.pages_size / PAGE_SIZE; page++)
		count += g_page_runs[page] != 0;
	return count;
}

// Stops the console if this is no address of its memory, such as one of which a library has kept only the lower half.
static void test_address(const void *address)
{
	const s_stretch memory = memory_with_numbers();

	if ((size_t)((const byte *)address - memory.start) >= memory.size)
		stop_with("the kernel was asked for a page that is not in the memory of the console", 0);
}

extern "C" ULONG_PTR NTAPI MmGetPhysicalAddress(PVOID address)
{
	test_address(address);
	return physical_address(address);
}

// Keeps pages where they are, because a chip reads them, or no longer. Memory never moves here, so this only counts them.
extern "C" VOID NTAPI MmLockUnlockBufferPages(PVOID address, SIZE_T size, BOOLEAN unlock)
{
	dword pages = ((physical_address(address) & (PAGE_SIZE - 1)) + size + PAGE_SIZE - 1) / PAGE_SIZE;

	test_address(address);
	g_locked_pages += unlock ? 0u - pages : pages;
}

// ---- the pool

struct s_pool_block
{
	dword size;                   // of all of it, with this head and the guard; 0 = the end of the row
	dword asked;                  // of what the caller has asked for
	dword tag;
	dword used;
};

static s_pool_block *first_block() { return (s_pool_block *)g_memory.pool; }
static s_pool_block *next_block(s_pool_block *block) { return (s_pool_block *)((byte *)block + block->size); }

// Stops the console if the guard behind a block was changed.
static void test_guard(const s_pool_block *block)
{
	const byte *guard = (const byte *)(block + 1) + block->asked;
	for (long i = 0; i < k_guard_size; i++)
		if (guard[i] != k_guard_byte)
			stop_with("somebody has written behind the end of the block with the tag", block->tag);
}

// Gives a block of memory, or 0 if there is no room: the first one that is large enough. `tag`: a name for the memory, four letters. The program around
// a library says k_program_tag and gets the last one, from its end: so what it hands to a chip has the same address whatever the library has taken.
extern "C" PVOID NTAPI ExAllocatePoolWithTag(SIZE_T asked, ULONG tag)
{
	dword size = (dword)(asked + sizeof(s_pool_block) + k_guard_size + 15) & ~15u;
	s_pool_block *found = 0;

	if (!memory_is_left())
		return 0;
	for (s_pool_block *block = first_block(); block->size != 0; block = next_block(block))
	{
		// joins what is free from here on
		while (!block->used && next_block(block)->size != 0 && !next_block(block)->used)
			block->size += next_block(block)->size;
		if (!block->used && block->size >= size && (found == 0 || tag == k_program_tag))
			found = block;
	}
	if (found == 0)
		return 0;
	if (found->size > size)
	{
		dword left = found->size - size;
		s_pool_block *rest = tag == k_program_tag ? found : (s_pool_block *)((byte *)found + size);

		if (tag == k_program_tag)
			found = (s_pool_block *)((byte *)found + left);
		rest->size = left;
		rest->used = 0;
		found->size = size;
	}
	found->asked = (dword)asked;
	found->tag = tag;
	found->used = 1;
	memset(found + 1, k_new_byte, asked);
	memset((byte *)(found + 1) + asked, k_guard_byte, k_guard_size);
	return found + 1;
}

extern "C" ULONG NTAPI ExQueryPoolBlockSize(PVOID memory) { return ((s_pool_block *)memory)[-1].asked; }

extern "C" VOID NTAPI ExFreePool(PVOID memory)
{
	for (s_pool_block *block = first_block(); block->size != 0; block = next_block(block))
		if (block + 1 == memory && block->used)
		{
			test_guard(block);
			memset(memory, k_free_byte, block->asked);
			block->used = 0;
			return;
		}
	stop_with("this is no block of memory that could be freed", physical_address(memory));
}

void kernel_count_memory(dword *blocks, dword *bytes)
{
	*blocks = *bytes = 0;
	for (s_pool_block *block = first_block(); block->size != 0; block = next_block(block))
		if (block->used)
		{
			test_guard(block);
			++*blocks;
			*bytes += block->asked;
		}
}

void kernel_each_block(void (*look)(const void *memory, dword size, dword tag))
{
	for (s_pool_block *block = first_block(); block->size != 0; block = next_block(block))
		if (block->used)
			look(block + 1, block->asked, block->tag);
}

void kernel_name_blocks(void (*tell)(const char *name, dword size))
{
	for (s_pool_block *block = first_block(); block->size != 0; block = next_block(block))
		if (block->used)
		{
			char name[5] = { (char)block->tag, (char)(block->tag >> 8), (char)(block->tag >> 16), (char)(block->tag >> 24), 0 };
			tell(name, block->asked);
		}
}

void memory_start(const s_console_memory *memory)
{
	g_memory = *memory;
	g_allocations_left = k_no_limit;
	g_locked_pages = 0;
	if (memory->pages_size / PAGE_SIZE > k_most_pages)
		stop_with("more pages than this kernel can count", memory->pages_size / PAGE_SIZE);
	memset(g_page_runs, 0, sizeof(g_page_runs));
	s_pool_block *first = first_block();
	first->size = g_memory.pool_size - sizeof(s_pool_block);
	first->used = 0;
	next_block(first)->size = 0;
}
