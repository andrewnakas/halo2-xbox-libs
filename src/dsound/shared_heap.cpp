// The heap in what is left at the end of the memory that the processor shares: c_hardware::allocate_shared_memory hands it that
// memory (add_region), and sound_allocate takes from it. Begin with c_shared_heap::allocate.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern dword g_heap_bytes, g_heap_used;

enum { k_worthless_rest = 0x50 };   // bytes; only a larger rest is worth a block of its own
enum { k_block_alignment = 8 };     // `allocate` rounds a size, with the header, up to a multiple of this many bytes

// Start-up code sets these two references, because an object with a constructor is in front of them: see s_debug_setup.
// @symbol _$E3 0x3808a8
// @symbol _$E5 0x3808b3
static s_debug_setup debug_setup;
dword &g_heap_counter = g_heap_bytes;
dword &g_heap_used_counter = g_heap_used;

// Makes a free block of `size` bytes at `memory`, with its header, and puts it into a list. Returns the block.
// @retail 0x380233
s_heap_block *c_shared_heap::add_block(void *memory, dword size, s_list *list)
{
	s_heap_block *block = (s_heap_block *)memory;
	list_insert_head(list, &block->entry);
	block->size = size;
	block->mark = 0;
	return block;
}

// Registers the heap as the only one, g_shared_heap. It has no memory yet.
// @retail 0x38049d
c_shared_heap::c_shared_heap()
{
	g_shared_heap = this;
	LIST_INIT(regions);
	LIST_INIT(blocks);
}

// Frees the pieces of memory in whose rest the heap worked, each as a whole.
// @retail 0x3804c2
c_shared_heap::~c_shared_heap()
{
	c_irql_lock lock;
	g_shared_heap = 0;
	s_heap_region *region;
	// takes one after the other out of the list; an empty one gives back its own head
	while ((region = (s_heap_region *)list_unlink(regions.next)) != (s_heap_region *)&regions)
	{
		if (region->memory)
			sound_contiguous_free(region->memory);
	}
	g_heap_counter = 0;
	g_heap_used_counter = 0;
}

// Adds what is left after the first `used` bytes of a piece of memory. True if the heap has taken it: then the whole piece
// belongs to the heap, which frees it at the end. False if too little is left to be worth it: then the piece stays with the
// caller.
// @retail 0x380523
long c_shared_heap::add_region(void *memory, dword size, dword used)
{
	c_irql_lock lock;
	dword left = size - used;
	long result = left > sizeof(s_heap_region) + k_worthless_rest;
	if (result)
	{
		s_heap_region *region = (s_heap_region *)((byte *)memory + used);
		region->memory = memory;
		list_insert_tail(&regions, &region->entry);
		s_heap_block *block = add_block(region + 1, left - sizeof(s_heap_region), &blocks);
		if (!largest || block->size > largest->size)
			largest = block;
		g_heap_counter += size;
	}
	return result;
}

// Allocates `size` bytes from the smallest free block that is large enough. Returns null if there is none. What is left of the
// block stays free if it is worth a block of its own.
// @retail 0x3805a7
void *c_shared_heap::allocate(dword size)
{
	s_heap_block *found = 0;
	c_irql_lock lock;
	size = (size + sizeof(s_heap_block) + k_block_alignment - 1) / k_block_alignment * k_block_alignment;
	if (largest && largest->size >= size)
	{
		s_heap_block *block;
		for (block = (s_heap_block *)blocks.next; block != (s_heap_block *)&blocks; block = (s_heap_block *)block->entry.next)
		{
			if (!block->mark && block->size >= size && (!found || block->size < found->size))
				found = block;
		}
		if (found)
		{
			if (size + k_worthless_rest < found->size)
			{
				add_block((byte *)found + size, found->size - size, &found->entry);
				found->size = size;
			}
			found->mark = k_heap_block;
			if (found == largest)   // look for the block that is the largest now
			{
				largest = 0;
				for (block = (s_heap_block *)blocks.next; block != (s_heap_block *)&blocks; block = (s_heap_block *)block->entry.next)
				{
					if (!block->mark && (!largest || block->size > largest->size))
						largest = block;
				}
			}
			g_heap_used_counter += found->size;
			add_reference();
		}
	}
	return found ? found + 1 : 0;
}

// Joins a free block with the free block after it. Returns the first one.
// @retail 0x380688
s_heap_block *c_shared_heap::join(s_heap_block *block, s_heap_block *next)
{
	block->size += next->size;
	list_unlink(&next->entry);
	return block;
}

// Frees memory of `allocate` and joins the block with its free neighbors. The block's reference to the heap goes, too; if it was
// the last one the heap is destroyed.
// @retail 0x3807c4
void c_shared_heap::free(void *memory)
{
	s_heap_block *block = (s_heap_block *)memory - 1;
	s_heap_block *other;
	c_irql_lock lock;
	g_heap_used_counter -= block->size;
	block->mark = 0;
	while ((other = (s_heap_block *)block->entry.next) != (s_heap_block *)&blocks)
	{
		if (other->mark || (s_heap_block *)((byte *)block + block->size) != other)
			break;
		block = join(block, other);
	}
	while ((other = (s_heap_block *)block->entry.prev) != (s_heap_block *)&blocks)
	{
		if (other->mark || (s_heap_block *)((byte *)other + other->size) != block)
			break;
		block = join(other, block);
	}
	if (!largest || block->size > largest->size)
		largest = block;
	release();
}
