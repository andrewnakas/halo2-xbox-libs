// Online library: a piece of the content of a cache file (c_range), which counts in blocks and offsets, so that the signatures between the
// blocks are left out. cache_file.cpp and cache_tasks.cpp include this file: the compiler makes the code of the original only if it has seen
// the assignment.
// @flags /O1 /Oi
#include "xonline_cache.h"

// Copies all members of a range.
static __forceinline void copy_members(c_range *to, const c_range &from)
{
	to->first_block = from.first_block;
	to->first_offset = from.first_offset;
	to->last_block = from.last_block;
	to->last_offset = from.last_offset;
	to->index = from.index;
	to->size = from.size;
}

// Copies a range.
c_range::c_range(const c_range &other)
{
	copy_members(this, other);
}

// Copies all members of the other range into this one, which it returns. A range can be assigned to itself.
c_range &c_range::operator=(const c_range &other)
{
	if (&other != this)
		copy_members(this, other);
	return *this;
}

// Takes bytes away at the front. The last block stays, also when nothing is left.
// @retail 0x3bed09
void c_range::skip_front(dword count)
{
	first_offset += count;
	while (first_offset >= k_content)
	{
		first_offset -= k_content;
		first_block++;
	}
	size -= count;
}

// Takes bytes away at the end, at most the content of one block.
// @retail 0x3bed39
void c_range::drop_back(dword count)
{
	if (count > last_offset)
	{
		last_offset += k_content;
		last_block--;
	}
	last_offset -= count;
	size -= count;
}

// Leaves out the first blocks and counts from there: the place of the rest in a buffer of its own.
// @retail 0x3bed58
void c_range::skip_blocks(dword blocks)
{
	last_block -= first_block;
	first_block = 0;
	last_block -= blocks;
	first_offset = 0;
	size = last_block * k_content + last_offset + 1;
}

// Keeps only the first `blocks` blocks, up to the end of the last one, and counts from the first one: their place in a buffer of its own.
// @retail 0x3bed83
void c_range::keep_blocks(dword blocks)
{
	last_block -= first_block;
	first_block = 0;
	size += (blocks - last_block) * k_content - last_offset - 1;
	last_block = blocks - 1;
	last_offset = k_content - 1;
}
