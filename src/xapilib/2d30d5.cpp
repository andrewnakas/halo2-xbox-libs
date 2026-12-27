// Base library: loading and closing content signatures, and the heap: segments and their ranges of reserved memory, joining
// and inserting free blocks, growing a block in place, giving pages back, creating and destroying a heap, allocating, freeing and
// resizing blocks. One source: RtlReAllocateHeap needs the body of RtlpGetExtraStuffPointer in front of it.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned long __cdecl _exception_code(void);
	void WINAPI function_0122c0(void *memory, DWORD attributes);

	extern DWORD data_55f130;                // debug switches
	extern SIZE_T data_461d60, data_461d64;  // default sizes of a segment: reserved, committed
	extern SIZE_T data_461d68, data_461d6c;  // default thresholds: total free, block
}

#define PAGE 0x1000
#define UNIT 16
#define FREE_LIST_LIMIT 0x80
#define MAXIMUM_UNITS 0xff00
#define FILL_PATTERN 0xfeeefeee
#define NO_MEMORY 0xc0000017

#define FLAG_NO_LOCK 1
#define FLAG_GROWABLE 2
#define FLAG_RAISE 4
#define FLAG_ZERO 8
#define FLAG_IN_PLACE 0x10

extern "C" s_loaded_content *WINAPI XLoadContentSignaturesEx(DWORD title_id, const char *directory)
{
	char path[260];
	XapiComputeContentMetadataFileName(directory, path);
	return XLoadContentSignaturesWithFileName(title_id, path);
}

extern "C" void WINAPI XCloseContentSignatures(s_loaded_content *content)
{
	content->magic = 0;
	function_0122c0(content, 0x24830000);
}

// ---- ranges of reserved memory

s_heap_range *WINAPI RtlpCreateUnCommittedRange(s_heap_segment *segment)
{
	s_heap_range *range, **link;
	s_heap_range_page *page;
	void *first;
	SIZE_T reserved, committed;

	link = &segment->heap->unused_ranges;
	if (*link == 0)
	{
		page = segment->heap->range_pages;
		if (page != 0 && page->committed != page->reserved)
		{
			committed = PAGE;
			first = (BYTE *)page + page->committed;
			if (!NT_SUCCESS(NtAllocateVirtualMemory(&first, 0, &committed, 0x1000, 4)))
				return 0;
			page->committed += committed;
		}
		else
		{
			reserved = 0x10000;
			page = 0;
			if (!NT_SUCCESS(NtAllocateVirtualMemory((void **)&page, 0, &reserved, 0x2000, 4)))
				return 0;
			committed = PAGE;
			if (!NT_SUCCESS(NtAllocateVirtualMemory((void **)&page, 0, &committed, 0x1000, 4)))
			{
				NtFreeVirtualMemory((void **)&page, &reserved, 0x8000);
				range = 0;
				goto done;
			}
			page->next = segment->heap->range_pages;
			segment->heap->range_pages = page;
			page->reserved = reserved;
			page->committed = committed;
			first = page + 1;
		}
		range = (s_heap_range *)first;
		s_heap_range *end = (s_heap_range *)((BYTE *)page + page->committed);
		link = &segment->heap->unused_ranges;
		while (range < end)
		{
			*link = range;
			link = &range->next;
			range++;
		}
		*link = 0;
		link = &segment->heap->unused_ranges;
	}
	range = *link;
	*link = range->next;
done:
	return range;
}

void WINAPI RtlpDestroyUnCommittedRange(s_heap_segment *segment, s_heap_range *range)
{
	range->next = segment->heap->unused_ranges;
	segment->heap->unused_ranges = range;
	range->address = 0;
	range->size = 0;
}

void WINAPI RtlpInsertUnCommittedPages(s_heap_segment *segment, ULONG_PTR address, SIZE_T size)
{
	s_heap_range *range, **link;

	link = &segment->ranges;
	while ((range = *link) != 0)
	{
		if (range->address > address)
		{
			if (address + size == range->address)
			{
				range->address = address;
				range->size += size;
				if (range->size > segment->largest_range)
					segment->largest_range = range->size;
				return;
			}
			break;
		}
		else if (range->address + range->size == address)
		{
			address = range->address;
			size += range->size;
			*link = range->next;
			RtlpDestroyUnCommittedRange(segment, range);
			segment->range_count--;
			if (size > segment->largest_range)
				segment->largest_range = size;
		}
		else
			link = &range->next;
	}
	range = RtlpCreateUnCommittedRange(segment);
	if (range != 0)
	{
		range->address = address;
		range->size = size;
		range->next = *link;
		*link = range;
		segment->range_count++;
		if (size >= segment->largest_range)
			segment->largest_range = size;
	}
}

s_heap_block *WINAPI RtlpFindAndCommitPages(s_heap *heap, s_heap_segment *segment, SIZE_T *size, void *wanted)
{
	s_heap_range *range, *previous, **link;
	s_heap_block *last, *block, *before, *entry;
	void *address;
	NTSTATUS status;

	previous = 0;
	link = &segment->ranges;
	while ((range = *link) != 0)
	{
		if (range->size >= *size && (wanted == 0 || range->address == (ULONG_PTR)wanted))
		{
			address = (void *)range->address;
			if (heap->commit != 0)
				status = heap->commit(heap, &address, size);
			else
				status = NtAllocateVirtualMemory(&address, 0, size, 0x1000, 4);
			if (!NT_SUCCESS(status))
				return 0;
			segment->uncommitted_pages -= *size / PAGE;
			if (segment->largest_range == range->size)
				segment->largest_range = 0;
			last = segment->last;
			block = (s_heap_block *)address;
			if (!(last->flags & BLOCK_LAST) || (ULONG_PTR)(last + last->size) != range->address)
			{
				if (previous == 0)
					entry = segment->first;
				else
				{
					entry = (s_heap_block *)previous->size;
					entry = (s_heap_block *)((BYTE *)entry + ((s_heap_range *volatile &)previous)->address);
				}
				while (!(entry->flags & BLOCK_LAST))
				{
					before = entry;
					entry += entry->size;
					if (entry >= segment->end || entry->size == 0)
					{
						if (entry != (s_heap_block *)address)
							return 0;
						entry = before;
						break;
					}
				}
				last = entry;
			}
			last->flags &= ~BLOCK_LAST;
			range->address += *size;
			range->size -= *size;
			if (range->size == 0)
			{
				if (range->address == (ULONG_PTR)segment->end)
				{
					block->flags = BLOCK_LAST;
					segment->last = block;
				}
				else
				{
					block->flags = 0;
					segment->last = segment->first;
				}
				*link = range->next;
				RtlpDestroyUnCommittedRange(segment, range);
				segment->range_count--;
			}
			else
			{
				block->flags = BLOCK_LAST;
				segment->last = block;
			}
			block->segment = last->segment;
			block->size = (WORD)(*size / UNIT);
			block->previous_size = last->size;
			if (!(block->flags & BLOCK_LAST))
				(block + block->size)->previous_size = block->size;
			if (segment->largest_range == 0)
			{
				range = segment->ranges;
				while (range != 0)
				{
					if (range->size >= segment->largest_range)
						segment->largest_range = range->size;
					range = range->next;
				}
			}
			return block;
		}
		previous = range;
		link = &range->next;
	}
	return 0;
}

NTSTATUS WINAPI RtlpDestroyHeapSegment(s_heap_segment *segment)
{
	void *base;
	SIZE_T size;
	if (!(segment->flags & 1))
	{
		base = segment->base;
		size = 0;
		return NtFreeVirtualMemory(&base, &size, 0x8000);
	}
	return 0;
}

// ---- free blocks

#define SET_FREE_BIT(heap, block) \
	{ \
		DWORD bit_byte = (block)->size >> 3; \
		DWORD bit_mask = 1 << ((block)->size & 7); \
		(heap)->free_bits[bit_byte] |= bit_mask; \
	}

#define CLEAR_FREE_BIT(heap, block) \
	{ \
		DWORD bit_byte = (block)->size >> 3; \
		DWORD bit_mask = 1 << ((block)->size & 7); \
		(heap)->free_bits[bit_byte] ^= bit_mask; \
	}

#define REMOVE_ANY_BLOCK(heap, block) \
	{ \
		LIST_ENTRY *next_entry = (block)->free.Flink; \
		LIST_ENTRY *previous_entry = (block)->free.Blink; \
		previous_entry->Flink = next_entry; \
		next_entry->Blink = previous_entry; \
		if (next_entry == previous_entry && (block)->size < FREE_LIST_LIMIT) \
			CLEAR_FREE_BIT(heap, block) \
	}

// the comparison's result is not used
#define REMOVE_FREE_BLOCK(heap, block) \
	{ \
		REMOVE_ANY_BLOCK(heap, block) \
		if ((block)->flags & BLOCK_FILLED) \
		{ \
			SIZE_T fill_size = ((block)->size << 4) - 0x18; \
			SIZE_T fill_found; \
			if (((block)->flags & BLOCK_EXTRA) && fill_size > 4) \
				fill_size -= 4; \
			fill_found = RtlCompareMemoryUlong((BYTE *)(block) + 0x18, fill_size, FILL_PATTERN); \
		} \
	}

#define INSERT_FREE_BLOCK(heap, block, units) \
	{ \
		LIST_ENTRY *place, *item; \
		s_heap_block *other; \
		(block)->flags &= ~(BLOCK_BUSY | BLOCK_EXTRA | BLOCK_FILLED); \
		if ((units) < FREE_LIST_LIMIT) \
		{ \
			place = &(heap)->free_lists[units]; \
			if (IsListEmpty(place)) \
				SET_FREE_BIT(heap, block) \
		} \
		else \
		{ \
			place = &(heap)->free_lists[0]; \
			item = place->Flink; \
			while (place != item) \
			{ \
				other = CONTAINING_RECORD(item, s_heap_block, free); \
				if ((units) <= other->size) \
					break; \
				item = item->Flink; \
			} \
			place = item; \
		} \
		InsertTailList(place, &(block)->free) \
	}

s_heap_block *WINAPI RtlpCoalesceFreeBlocks(s_heap *heap, s_heap_block *block, SIZE_T *size, BOOLEAN listed)
{
	s_heap_block *other;

	other = block - block->previous_size;
	if (other != block && !(other->flags & BLOCK_BUSY) && *size + other->size <= MAXIMUM_UNITS)
	{
		if (listed)
		{
			REMOVE_FREE_BLOCK(heap, block)
			heap->total_free -= block->size;
			listed = FALSE;
		}
		REMOVE_FREE_BLOCK(heap, other)
		other->flags = block->flags & BLOCK_LAST;
		if (other->flags & BLOCK_LAST)
			heap->segments[other->segment]->last = other;
		block = other;
		*size += other->size;
		heap->total_free -= other->size;
		other->size = (WORD)*size;
		if (!(other->flags & BLOCK_LAST))
			(other + *size)->previous_size = (WORD)*size;
	}
	if (!(block->flags & BLOCK_LAST))
	{
		other = block + *size;
		if (!(other->flags & BLOCK_BUSY) && *size + other->size <= MAXIMUM_UNITS)
		{
			if (listed)
			{
				REMOVE_FREE_BLOCK(heap, block)
				heap->total_free -= block->size;
				listed = FALSE;
			}
			block->flags = other->flags & BLOCK_LAST;
			if (block->flags & BLOCK_LAST)
				heap->segments[block->segment]->last = block;
			REMOVE_FREE_BLOCK(heap, other)
			*size += other->size;
			heap->total_free -= other->size;
			block->size = (WORD)*size;
			if (!(block->flags & BLOCK_LAST))
				(block + *size)->previous_size = (WORD)*size;
		}
	}
	return block;
}

void WINAPI RtlpInsertFreeBlock(s_heap *heap, s_heap_block *block, SIZE_T size)
{
	WORD previous_size, units;
	BYTE index, flags;
	s_heap_segment *segment;

	previous_size = block->previous_size;
	index = block->segment;
	segment = heap->segments[index];
	flags = block->flags;
	heap->total_free += size;
	while (size != 0)
	{
		if (size > MAXIMUM_UNITS)
		{
			units = MAXIMUM_UNITS;
			if (size == MAXIMUM_UNITS + 1)
				units -= 16;
			block->flags = 0;
		}
		else
		{
			units = (WORD)size;
			block->flags = flags;
		}
		block->previous_size = previous_size;
		block->segment = index;
		block->size = units;
		INSERT_FREE_BLOCK(heap, block, units)
		previous_size = units;
		size -= units;
		block += units;
		if (block >= segment->end)
			return;
	}
	if (!(flags & BLOCK_LAST))
		block->previous_size = previous_size;
}

void *WINAPI RtlpGetExtraStuffPointer(s_heap_block *block)
{
	if (block->flags & BLOCK_DIRECT)
		return (BYTE *)block - 0x18;
	return block + block->size - 1;
}

HANDLE WINAPI RtlDestroyHeap(HANDLE handle)
{
	s_heap *heap = (s_heap *)handle;
	LIST_ENTRY *entry;
	s_heap_range_page *page;
	void *base;
	SIZE_T size;
	DWORD i;

	if (heap == 0)
		return 0;
	entry = heap->direct_blocks.Flink;
	while (&heap->direct_blocks != entry)
	{
		base = entry;
		entry = entry->Flink;
		size = 0;
		NtFreeVirtualMemory(&base, &size, 0x8000);
	}
	if (!(heap->flags & 1))
		heap->lock = 0;
	page = heap->range_pages;
	heap->range_pages = 0;
	while (page != 0)
	{
		base = page;
		page = page->next;
		size = 0;
		NtFreeVirtualMemory(&base, &size, 0x8000);
	}
	i = 64;
	while (i--)
	{
		s_heap_segment *segment = heap->segments[i];
		if (segment != 0)
			RtlpDestroyHeapSegment(segment);
	}
	return 0;
}

BOOLEAN WINAPI RtlpGrowBlockInPlace(s_heap *heap, ULONG flags, s_heap_block *block, SIZE_T bytes, SIZE_T units)
{
	SIZE_T free_units, old_bytes;
	s_heap_block *rest, *next;
	BYTE block_flags, next_flags;

	if (units > heap->direct_threshold)
		return FALSE;
	block_flags = block->flags;
	next = block + block->size;
	if (block_flags & BLOCK_LAST)
	{
		free_units = (units - block->size) << 4;
		free_units = free_units + (PAGE - 1) & ~(PAGE - 1);
		next = RtlpFindAndCommitPages(heap, heap->segments[block->segment], &free_units, next);
		if (next == 0)
			return FALSE;
		free_units = free_units / UNIT;
		next = RtlpCoalesceFreeBlocks(heap, next, &free_units, FALSE);
		next_flags = next->flags;
		if (free_units + block->size < units)
		{
			RtlpInsertFreeBlock(heap, next, free_units);
			heap->total_free += free_units;
			return FALSE;
		}
		free_units += block->size;
	}
	else
	{
		next_flags = next->flags;
		if (next_flags & BLOCK_BUSY)
			return FALSE;
		free_units = block->size + next->size;
		if (free_units < units)
			return FALSE;
		REMOVE_FREE_BLOCK(heap, next)
		heap->total_free -= next->size;
	}
	free_units -= units;
	old_bytes = (block->size << 4) - block->unused_bytes;
	if (free_units <= 2)
	{
		units += free_units;
		free_units = 0;
	}
	if (block_flags & BLOCK_EXTRA)
	{
		s_heap_extra *old_extra = (s_heap_extra *)(block + block->size - 1);
		s_heap_extra *new_extra = (s_heap_extra *)(block + units - 1);
		*new_extra = *old_extra;
	}
	if (free_units == 0)
	{
		block->size = (WORD)units;
		BYTE last = next_flags & BLOCK_LAST;
		block->flags |= last;
		block->unused_bytes = (BYTE)((units << 4) - bytes);
		if (!last)
			(block + block->size)->previous_size = block->size;
		else
			heap->segments[block->segment]->last = block;
	}
	else
	{
		block->size = (WORD)units;
		block->unused_bytes = (BYTE)((units << 4) - bytes);
		rest = block + units;
		rest->previous_size = (WORD)units;
		rest->segment = block->segment;
		if (next_flags & BLOCK_LAST)
		{
			heap->segments[rest->segment]->last = rest;
			rest->flags = next_flags;
			rest->size = (WORD)free_units;
			INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
			heap->total_free += free_units;
		}
		else
		{
			next = rest + free_units;
			if (next->flags & BLOCK_BUSY)
			{
				rest->flags = next_flags & ~BLOCK_LAST;
				rest->size = (WORD)free_units;
				(rest + free_units)->previous_size = (WORD)free_units;
				INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
				heap->total_free += free_units;
			}
			else
			{
				next_flags = next->flags;
				REMOVE_FREE_BLOCK(heap, next)
				heap->total_free -= next->size;
				free_units += next->size;
				rest->flags = next_flags;
				if (free_units <= MAXIMUM_UNITS)
				{
					rest->size = (WORD)free_units;
					if (!(next_flags & BLOCK_LAST))
						(rest + free_units)->previous_size = (WORD)free_units;
					else
						heap->segments[rest->segment]->last = rest;
					INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
					heap->total_free += free_units;
				}
				else
					RtlpInsertFreeBlock(heap, rest, free_units);
			}
		}
	}
	if ((flags & 8) && bytes > old_bytes)
		memset((BYTE *)(block + 1) + old_bytes, 0, bytes - old_bytes);
	block->flags &= ~0xe0;
	block->flags |= flags >> 4 & 0xe0;
	return TRUE;
}

SIZE_T WINAPI RtlSizeHeap(HANDLE, ULONG, void *memory)
{
	s_heap_block *block = (s_heap_block *)memory - 1;
	if (!(block->flags & BLOCK_BUSY))
		return (SIZE_T)-1;
	if (block->flags & BLOCK_DIRECT)
		return ((SIZE_T *)block)[-2] - block->size;
	return (block->size << 4) - block->unused_bytes;
}

BOOLEAN WINAPI RtlpInitializeHeapSegment(s_heap *heap, s_heap_segment *segment, UCHAR index, ULONG flags, void *base, void *uncommitted, void *end)
{
	s_heap_block *first;
	DWORD uncommitted_pages;
	WORD size;
	DWORD page_count;
	SIZE_T committed;
	WORD previous_size;

	first = (s_heap_block *)(((ULONG_PTR)(segment + 1) + (UNIT - 1)) & ~(UNIT - 1));
	page_count = ((BYTE *)end - (BYTE *)base) / PAGE;
	if (heap == base)
		previous_size = heap->entry.size;
	else
		previous_size = 0;
	size = (WORD)(((BYTE *)first - (BYTE *)segment) >> 4);
	if ((void *)(first + 1) >= uncommitted)
	{
		if ((void *)(first + 1) >= end)
			return FALSE;
		committed = (BYTE *)(first + 1) - (BYTE *)uncommitted;
		if (!NT_SUCCESS(NtAllocateVirtualMemory(&uncommitted, 0, &committed, 0x1000, 4)))
			return FALSE;
		uncommitted = (BYTE *)uncommitted + committed;
	}
	uncommitted_pages = ((BYTE *)end - (BYTE *)uncommitted) / PAGE;
	segment->entry.previous_size = previous_size;
	segment->entry.size = size;
	segment->entry.flags = BLOCK_BUSY;
	segment->entry.segment = index;
	segment->flags = flags;
	segment->heap = heap;
	segment->base = base;
	segment->end = (s_heap_block *)((BYTE *)base + page_count * PAGE);
	segment->signature = 0xffeeffee;
	segment->first = first;
	segment->page_count = page_count;
	segment->uncommitted_pages = uncommitted_pages;
	if (uncommitted_pages != 0)
		RtlpInsertUnCommittedPages(segment, (ULONG_PTR)uncommitted, uncommitted_pages * PAGE);
	heap->segments[index] = segment;
	size = segment->entry.size;
	first->flags = BLOCK_LAST;
	segment->last = first;
	first->previous_size = size;
	first->segment = index;
	RtlpInsertFreeBlock(heap, first, (s_heap_block *)uncommitted - first);
	return TRUE;
}

s_heap_block *WINAPI RtlpExtendHeap(s_heap *heap, SIZE_T size)
{
	s_heap_segment *segment;
	s_heap_block *block;
	SIZE_T needed, reserved, committed, bytes;
	DWORD page_count;
	BYTE index, unused_index;
	NTSTATUS status;

	page_count = (size + (PAGE - 1)) / PAGE;
	bytes = page_count * PAGE;
	unused_index = 64;
	for (index = 0; index < 64; index++)
	{
		segment = heap->segments[index];
		if (segment != 0)
		{
			if (page_count <= segment->uncommitted_pages && bytes <= segment->largest_range)
			{
				block = RtlpFindAndCommitPages(heap, segment, &bytes, 0);
				if (block != 0)
				{
					bytes = bytes / UNIT;
					block = RtlpCoalesceFreeBlocks(heap, block, &bytes, FALSE);
					RtlpInsertFreeBlock(heap, block, bytes);
					return block;
				}
			}
		}
		else if (unused_index == 64)
			unused_index = index;
	}
	if (unused_index != 64 && (heap->flags & 2))
	{
		segment = 0;
		needed = size + PAGE;
		if (needed > heap->segment_reserve)
			reserved = needed;
		else
			reserved = heap->segment_reserve;
		status = NtAllocateVirtualMemory((void **)&segment, 0, &reserved, 0x2000, 4);
		while (!NT_SUCCESS(status) && reserved != needed)
		{
			reserved /= 2;
			if (reserved < needed)
				reserved = needed;
			status = NtAllocateVirtualMemory((void **)&segment, 0, &reserved, 0x2000, 4);
		}
		if (NT_SUCCESS(status))
		{
			heap->segment_reserve += reserved;
			if (needed > heap->segment_commit)
				committed = needed;
			else
				committed = heap->segment_commit;
			status = NtAllocateVirtualMemory((void **)&segment, 0, &committed, 0x1000, 4);
			if (NT_SUCCESS(status) && !RtlpInitializeHeapSegment(heap, segment, unused_index, 0, segment, (BYTE *)segment + committed, (BYTE *)segment + reserved))
				status = 0xc0000017;
			if (NT_SUCCESS(status))
				return segment->first;
			NtFreeVirtualMemory((void **)&segment, &reserved, 0x8000);
		}
	}
	return 0;
}

// gives the whole pages inside a free block back to the system
void WINAPI RtlpDeCommitFreeBlock(s_heap *heap, s_heap_block *block, SIZE_T units)
{
	s_heap_segment *segment;
	ULONG_PTR address;
	SIZE_T size;
	s_heap_block *previous, *next, *rest;
	WORD leading, trailing;
	s_heap_range *range;
	NTSTATUS status;

	if (heap->commit != 0)
	{
		RtlpInsertFreeBlock(heap, block, units);
		return;
	}
	previous = 0;
	segment = heap->segments[block->segment];
	address = ((ULONG_PTR)block + (PAGE - 1)) & ~(PAGE - 1);
	leading = (WORD)((s_heap_block *)address - block);
	if (leading == 1)
	{
		address += PAGE;
		leading += PAGE / UNIT;
	}
	else if (block->previous_size != 0 && address == (ULONG_PTR)block)
		previous = block - block->previous_size;
	next = 0;
	rest = block + units;
	size = (ULONG_PTR)rest & ~(PAGE - 1);
	trailing = (WORD)(rest - (s_heap_block *)size);
	if (trailing == 1)
	{
		size -= PAGE;
		trailing += PAGE / UNIT;
	}
	else if (trailing == 0 && !(block->flags & BLOCK_LAST))
		next = rest;
	rest -= trailing;
	if (size > address)
		size -= address;
	else
		size = 0;
	if (size == 0)
	{
		RtlpInsertFreeBlock(heap, block, units);
		return;
	}
	range = RtlpCreateUnCommittedRange(segment);
	if (range == 0)
	{
		RtlpInsertFreeBlock(heap, block, units);
		return;
	}
	status = NtFreeVirtualMemory((void **)&address, &size, 0x4000);
	RtlpDestroyUnCommittedRange(segment, range);
	if (NT_SUCCESS(status))
	{
		RtlpInsertUnCommittedPages(segment, address, size);
		segment->uncommitted_pages += size / PAGE;
		if (leading != 0)
		{
			block->flags = BLOCK_LAST;
			block->size = leading;
			heap->total_free += leading;
			segment->last = block;
			INSERT_FREE_BLOCK(heap, block, leading)
		}
		else if (previous != 0)
		{
			previous->flags |= BLOCK_LAST;
			segment->last = previous;
		}
		else if ((ULONG_PTR)segment->last >= address && (ULONG_PTR)segment->last < address + size)
			segment->last = segment->first;
		if (trailing != 0)
		{
			rest->previous_size = 0;
			rest->segment = segment->entry.segment;
			rest->flags = 0;
			rest->size = trailing;
			(rest + trailing)->previous_size = trailing;
			INSERT_FREE_BLOCK(heap, rest, trailing)
			heap->total_free += trailing;
		}
		else if (next != 0)
			next->previous_size = 0;
	}
	else
		RtlpInsertFreeBlock(heap, block, units);
}

// a setting that is not given gets its default; what follows is written into both arms
#define DEFAULT_THEN(field, value, next) \
	if (settings.field == 0) \
	{ \
		settings.field = value; \
		next \
	} \
	else \
	{ \
		next \
	}
#define LIMIT_DIRECT_THRESHOLD \
	if (settings.direct_threshold == 0 || settings.direct_threshold > 0xff000) \
		settings.direct_threshold = 0xff000;

HANDLE WINAPI RtlCreateHeap(ULONG flags, void *base, SIZE_T reserve, SIZE_T commit, void *lock, s_heap_parameters *parameters)
{
	s_heap_parameters settings;
	MEMORY_BASIC_INFORMATION information;
	s_heap *heap = 0;
	void *committed, *uncommitted;
	SIZE_T size;
	ULONG segment_flags;
	s_heap_range *range, **link;
	LIST_ENTRY *list;
	BYTE *header_end;
	DWORD i;
	NTSTATUS status = 0;

	memset(&settings, 0, sizeof(settings));
	if (parameters != 0)
	{
		__try
		{
			if (parameters->length == sizeof(settings))
				memmove(&settings, parameters, sizeof(settings));
		}
		__except (1)
		{
			status = _exception_code();
		}
		if (!NT_SUCCESS(status))
			return 0;
	}
	if (data_55f130 & 0x200000)
		flags |= 0x80;
	if (settings.segment_reserve == 0)
		settings.segment_reserve = data_461d60;
	if (settings.segment_commit == 0)
		settings.segment_commit = data_461d64;
	DEFAULT_THEN(decommit_block_threshold, data_461d6c,
		DEFAULT_THEN(decommit_total_threshold, data_461d68,
			DEFAULT_THEN(maximum_size, 0x7ffdefff, LIMIT_DIRECT_THRESHOLD)))
	if (commit == 0)
	{
		commit = PAGE;
		if (reserve == 0)
			reserve = 0x40000;
		else
			reserve = reserve + (PAGE - 1) & ~(PAGE - 1);
	}
	else
	{
		commit = commit + (PAGE - 1) & ~(PAGE - 1);
		if (reserve == 0)
			reserve = commit + 0xffff & ~0xffff;
		else
			reserve = reserve + (PAGE - 1) & ~(PAGE - 1);
	}
	size = sizeof(s_heap);
	if (!(flags & 1))
	{
		if (lock != 0)
			flags |= 0x80000000;
		else
		{
			size += sizeof(RTL_CRITICAL_SECTION);
			lock = (void *)-1;
		}
	}
	else if (lock != 0)
		return 0;

	if (base != 0)
	{
		if (settings.commit != 0)
		{
			if (settings.initial_commit == 0)
				return 0;
			if (settings.initial_reserve == 0)
				return 0;
			if (settings.initial_commit > settings.initial_reserve)
			{
				return 0;
			}
			else
			{
				if (flags & 2)
					return 0;
			}
			committed = base;
			uncommitted = (BYTE *)base + settings.initial_commit;
			reserve = settings.initial_reserve;
			memset(base, 0, PAGE);
		}
		else
		{
			if (!NT_SUCCESS(NtQueryVirtualMemory(base, &information)))
				return 0;
			if (information.BaseAddress != base)
				return 0;
			if (information.State == 0x10000)
				return 0;
			committed = information.BaseAddress;
			if (information.State == 0x1000)
			{
				memset(committed, 0, PAGE);
				commit = information.RegionSize;
				uncommitted = (BYTE *)committed + commit;
				status = NtQueryVirtualMemory(uncommitted, &information);
				reserve = commit;
				if (NT_SUCCESS(status) && information.State == 0x2000)
					reserve = information.RegionSize + commit;
			}
			else
			{
				commit = PAGE;
				uncommitted = committed;
			}
		}
		segment_flags = 1;
		heap = (s_heap *)base;
	}
	else
	{
		if (settings.commit != 0)
			return 0;
		if (!NT_SUCCESS(NtAllocateVirtualMemory((void **)&heap, 0, &reserve, 0x2000, 4)))
			return 0;
		segment_flags = 0;
		if (commit == 0)
			commit = PAGE;
		uncommitted = committed = heap;
	}
	if (committed == uncommitted)
	{
		if (!NT_SUCCESS(NtAllocateVirtualMemory(&committed, 0, &commit, 0x1000, 4)))
		{
			if (base == 0)
			{
				NtFreeVirtualMemory((void **)&heap, &reserve, 0x8000);
				return 0;
			}
			return 0;
		}
		uncommitted = (BYTE *)uncommitted + commit;
	}

	range = (s_heap_range *)((ULONG_PTR)(heap + 1) + 7 & ~7);
	size += 8 * sizeof(s_heap_range);
	link = &heap->unused_ranges;
	i = 8;
	while (i--)
	{
		*link = range;
		link = &range->next;
		range++;
	}
	header_end = (BYTE *)range;
	*link = 0;
	if (data_55f130 & 0x800)
	{
		heap->field_17c = (void *)((ULONG_PTR)header_end + 7 & ~7);
		size += 0x60c;
		header_end = (BYTE *)heap->field_17c + 0x60c;
	}
	size = size + (UNIT - 1) & ~(UNIT - 1);
	heap->entry.size = (WORD)(size >> 4);
	heap->entry.flags = BLOCK_BUSY;
	heap->signature = 0xeeffeeff;
	heap->flags = flags;
	heap->forced_flags = flags & 0x6001007d;
	heap->field_170 = 0xffff;
	heap->header_size = (WORD)(header_end - (BYTE *)heap);
	heap->field_3c = 0;
	list = &heap->free_lists[0];
	i = 128;
	while (i--)
	{
		InitializeListHead(list);
		list++;
	}
	InitializeListHead(&heap->direct_blocks);
	if (lock == (void *)-1)
	{
		lock = header_end;
		RtlInitializeCriticalSection((PRTL_CRITICAL_SECTION)lock);
	}
	heap->lock = (PRTL_CRITICAL_SECTION)lock;
	if (!RtlpInitializeHeapSegment(heap, (s_heap_segment *)((BYTE *)heap + size), 0, segment_flags, committed, uncommitted, (BYTE *)committed + reserve))
		return 0;
	heap->field_38 = 0;
	heap->segment_reserve = settings.segment_reserve;
	heap->segment_commit = settings.segment_commit;
	heap->decommit_block_threshold = settings.decommit_block_threshold >> 4;
	heap->decommit_total_threshold = settings.decommit_total_threshold >> 4;
	heap->maximum_size = settings.maximum_size;
	heap->direct_threshold = settings.direct_threshold + (UNIT - 1) >> 4;
	heap->commit = settings.commit;
	heap->alignment_round = 31;
	heap->alignment_mask = ~15;
	return heap;
}

// ---- blocks for the caller: allocate, free, resize

// a small block leaves its list; a list that becomes empty loses its bit
#define REMOVE_SMALL_BLOCK(heap, block) \
	{ \
		LIST_ENTRY *next_entry = (block)->free.Flink; \
		LIST_ENTRY *previous_entry = (block)->free.Blink; \
		previous_entry->Flink = next_entry; \
		next_entry->Blink = previous_entry; \
		if (next_entry == previous_entry) \
			CLEAR_FREE_BIT(heap, block) \
	}

#define INSERT_SMALL_BLOCK(heap, block, units) \
	{ \
		LIST_ENTRY *list; \
		(block)->flags &= BLOCK_LAST; \
		list = &(heap)->free_lists[units]; \
		if (IsListEmpty(list)) \
			SET_FREE_BIT(heap, block) \
		InsertTailList(list, &(block)->free) \
	}

#define INSERT_LARGE_BLOCK(heap, block, units) \
	{ \
		LIST_ENTRY *list, *place; \
		s_heap_block *other; \
		(block)->flags &= BLOCK_LAST; \
		list = &(heap)->free_lists[0]; \
		place = list->Flink; \
		while (list != place) \
		{ \
			other = CONTAINING_RECORD(place, s_heap_block, free); \
			if ((units) <= other->size) \
				break; \
			place = place->Flink; \
		} \
		InsertTailList(place, &(block)->free) \
	}

#define INSERT_ANY_BLOCK(heap, block, units) \
	{ \
		if ((units) < FREE_LIST_LIMIT) \
			INSERT_SMALL_BLOCK(heap, block, units) \
		else \
			INSERT_LARGE_BLOCK(heap, block, units) \
	}

__forceinline void notify_monitor(DWORD code, void *memory, SIZE_T size)
{
	s_heap_notify notify;
	notify.memory = memory;
	notify.size = size;
	notify.unknown_8 = 0;
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(code, &notify);
}

void *WINAPI RtlAllocateHeap(HANDLE handle, ULONG flags, SIZE_T size)
{
	s_heap *heap = (s_heap *)handle;
	BOOLEAN locked = FALSE;
	void *result;
	SIZE_T bytes, units, free_units;
	LIST_ENTRY *list, *entry;
	s_heap_block *block, *busy, *rest, *next;
	BYTE block_flags;
	DWORD word_index, word;
	DWORD *words;
	s_heap_segment *segment;
	s_heap_direct *direct;
	EXCEPTION_RECORD record;
	NTSTATUS status;

	flags |= heap->forced_flags;
	bytes = ((size != 0 ? size : 1) + 31) & ~15;
	units = bytes >> 4;
	__try
	{
		if (!(flags & FLAG_NO_LOCK))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
		}
		if (units < FREE_LIST_LIMIT)
		{
			list = &heap->free_lists[units];
			if (!IsListEmpty(list))
			{
				block = CONTAINING_RECORD(list->Blink, s_heap_block, free);
				block_flags = block->flags;
				REMOVE_SMALL_BLOCK(heap, block)
				heap->total_free -= units;
				busy = block;
				busy->flags = BLOCK_BUSY | (block_flags & BLOCK_LAST);
				busy->unused_bytes = (BYTE)(bytes - size);
				busy->tag = 0;
			}
			else
			{
				word_index = units >> 5;
				words = (DWORD *)heap->free_bits + word_index;
				word = *words++ & ~((1 << (units & 31)) - 1);
				switch (word_index)
				{
				case 0:
					if (word != 0)
					{
						list = &heap->free_lists[0];
						break;
					}
					word = *words++;
				case 1:
					if (word != 0)
					{
						list = &heap->free_lists[32];
						break;
					}
					word = *words++;
				case 2:
					if (word != 0)
					{
						list = &heap->free_lists[64];
						break;
					}
					word = *words++;
				case 3:
					if (word != 0)
					{
						list = &heap->free_lists[96];
						break;
					}
				default:
					goto large;
				}
				list += function_2d6c00(word);
				block = CONTAINING_RECORD(list->Blink, s_heap_block, free);
				REMOVE_SMALL_BLOCK(heap, block)
found:
				block_flags = block->flags;
				heap->total_free -= block->size;
				busy = block;
				busy->flags = BLOCK_BUSY;
				free_units = busy->size - units;
				busy->size = (WORD)units;
				busy->unused_bytes = (BYTE)(bytes - size);
				busy->tag = 0;
				if (free_units != 0)
				{
					if (free_units == 1)
					{
						busy->size += 1;
						busy->unused_bytes += UNIT;
					}
					else
					{
						rest = busy + units;
						rest->flags = block_flags;
						rest->previous_size = (WORD)units;
						rest->segment = busy->segment;
						rest->size = (WORD)free_units;
						if (block_flags & BLOCK_LAST)
						{
							INSERT_ANY_BLOCK(heap, rest, (WORD)free_units)
							heap->total_free += free_units;
						}
						else
						{
							next = rest + free_units;
							if (next->flags & BLOCK_BUSY)
							{
								next->previous_size = (WORD)free_units;
								INSERT_ANY_BLOCK(heap, rest, (WORD)free_units)
								heap->total_free += free_units;
							}
							else
							{
								rest->flags = next->flags;
								REMOVE_ANY_BLOCK(heap, next)
								heap->total_free -= next->size;
								free_units += next->size;
								if (free_units <= MAXIMUM_UNITS)
								{
									rest->size = (WORD)free_units;
									if (!(rest->flags & BLOCK_LAST))
										(rest + free_units)->previous_size = (WORD)free_units;
									INSERT_ANY_BLOCK(heap, rest, (WORD)free_units)
									heap->total_free += free_units;
								}
								else
									RtlpInsertFreeBlock(heap, rest, free_units);
							}
						}
						block_flags = 0;
						if (rest->flags & BLOCK_LAST)
						{
							segment = heap->segments[rest->segment];
							segment->last = rest;
						}
					}
				}
				if (block_flags & BLOCK_LAST)
					busy->flags |= BLOCK_LAST;
			}
			result = busy + 1;
			if (locked)
			{
				RtlLeaveCriticalSection(heap->lock);
				locked = FALSE;
			}
			if (flags & FLAG_ZERO)
				memset(result, 0, size);
			goto done;
		}
		else if (units <= heap->direct_threshold)
		{
large:
			list = &heap->free_lists[0];
			entry = list->Blink;
			if (list != entry)
			{
				block = CONTAINING_RECORD(entry, s_heap_block, free);
				if (block->size >= units)
				{
					entry = list->Flink;
					while (list != entry)
					{
						block = CONTAINING_RECORD(entry, s_heap_block, free);
						if (block->size >= units)
						{
							RemoveEntryList(&block->free)
							goto found;
						}
						entry = entry->Flink;
					}
				}
			}
			block = RtlpExtendHeap(heap, bytes);
			if (block != 0)
			{
				RemoveEntryList(&block->free)
				goto found;
			}
			status = NO_MEMORY;
		}
		else if (heap->flags & FLAG_GROWABLE)
		{
			s_heap_direct *direct;
			direct = 0;
			bytes += sizeof(s_heap_direct) - UNIT;
			status = NtAllocateVirtualMemory((void **)&direct, 0, &bytes, 0x1000 | (flags & FLAG_ZERO ? 0 : 0x800000), 4);
			if (NT_SUCCESS(status))
			{
				memset(direct, 0, sizeof(*direct));
				direct->block.size = (WORD)(bytes - size);
				direct->block.flags = BLOCK_BUSY | BLOCK_EXTRA | BLOCK_DIRECT;
				direct->committed = bytes;
				direct->reserved = bytes;
				InsertTailList(&heap->direct_blocks, &direct->entry)
				result = direct + 1;
				goto done;
			}
		}
		else
			status = 0xc0000023;
		if (flags & FLAG_RAISE)
		{
			record.ExceptionCode = NO_MEMORY;
			record.ExceptionRecord = 0;
			record.NumberParameters = 1;
			record.ExceptionFlags = 0;
			record.ExceptionInformation[0] = bytes;
			RtlRaiseException(&record);
		}
		result = 0;
done:
		;
	}
	__finally
	{
		if (locked)
			RtlLeaveCriticalSection(heap->lock);
	}
	if (result != 0)
		notify_monitor(10, result, size);
	return result;
}

BOOLEAN WINAPI RtlFreeHeap(HANDLE handle, ULONG flags, void *memory)
{
	s_heap *heap = (s_heap *)handle;
	BOOLEAN locked = FALSE;
	BOOLEAN result = TRUE;
	s_heap_block *block, *joined;
	s_heap_direct *direct;
	SIZE_T units;
	NTSTATUS status;

	if (memory == 0)
		return TRUE;
	notify_monitor(11, memory, 0);
	flags |= heap->forced_flags;
	block = (s_heap_block *)memory - 1;
	__try
	{
		if (!(flags & FLAG_NO_LOCK))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
		}
		if (!(block->flags & BLOCK_DIRECT))
		{
			units = block->size;
			joined = RtlpCoalesceFreeBlocks(heap, block, &units, FALSE);
			if (units < FREE_LIST_LIMIT)
			{
				INSERT_SMALL_BLOCK(heap, joined, (WORD)units)
				heap->total_free += units;
			}
			else if (units >= heap->decommit_block_threshold && heap->total_free + units >= heap->decommit_total_threshold)
				RtlpDeCommitFreeBlock(heap, joined, units);
			else if (units <= MAXIMUM_UNITS)
			{
				INSERT_LARGE_BLOCK(heap, joined, (WORD)units)
				heap->total_free += units;
			}
			else
				RtlpInsertFreeBlock(heap, joined, units);
		}
		else
		{
			s_heap_direct *direct;
			direct = CONTAINING_RECORD(block, s_heap_direct, block);
			RemoveEntryList(&direct->entry)
			if (locked)
			{
				RtlLeaveCriticalSection(heap->lock);
				locked = FALSE;
			}
			units = 0;
			status = NtFreeVirtualMemory((void **)&direct, &units, 0x8000);
			if (!NT_SUCCESS(status))
				result = FALSE;
		}
	}
	__finally
	{
		if (locked)
			RtlLeaveCriticalSection(heap->lock);
	}
	return result;
}

void *WINAPI RtlReAllocateHeap(HANDLE handle, ULONG flags, void *memory, SIZE_T size)
{
	s_heap *heap = (s_heap *)handle;
	BOOLEAN locked = FALSE;
	void *old_memory, *new_memory;
	SIZE_T bytes, units, old_bytes, old_units, free_units, free_size;
	s_heap_block *block, *rest, *next, *new_block;
	s_heap_extra *old_extra, *new_extra;
	void *free_address;
	BYTE free_flags;
	EXCEPTION_RECORD record;
	NTSTATUS status;

	if (memory == 0)
		return 0;
	old_memory = memory;
	flags |= heap->forced_flags;
	if (size > 0x7fffffff)
		return 0;
	bytes = ((size != 0 ? size : 1) + heap->alignment_round) & heap->alignment_mask;
	if ((flags & 0x3c000100) || heap->field_17c != 0 || (((s_heap_block *)memory - 1)->flags & BLOCK_EXTRA))
		bytes += UNIT;
	__try
	{
		if (!(flags & FLAG_NO_LOCK))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
			flags ^= FLAG_NO_LOCK;
		}
		__try
		{
			block = (s_heap_block *)memory - 1;
			if (block->flags & BLOCK_BUSY)
			{
				if (block->flags & BLOCK_DIRECT)
				{
					s_heap_direct *direct = CONTAINING_RECORD(block, s_heap_direct, block);
					old_bytes = direct->committed - block->size;
					old_units = (block->size + old_bytes) >> 4;
					bytes += sizeof(s_heap_direct) - UNIT;
					bytes = (bytes + (PAGE - 1)) & ~(PAGE - 1);
				}
				else
				{
					old_units = block->size;
					old_bytes = (old_units << 4) - block->unused_bytes;
				}
				units = bytes >> 4;
				if (units <= old_units)
				{
					if (units + 1 == old_units)
					{
						units++;
						bytes += UNIT;
					}
					if (block->flags & BLOCK_DIRECT)
						block->size = (WORD)(bytes - size);
					else if (block->flags & BLOCK_EXTRA)
					{
						old_extra = (s_heap_extra *)(block + block->size - 1);
						new_extra = (s_heap_extra *)(block + units - 1);
						*new_extra = *old_extra;
						block->unused_bytes = (BYTE)(bytes - size);
					}
					else
						block->unused_bytes = (BYTE)(bytes - size);
					if (size > old_bytes && (flags & FLAG_ZERO))
						memset((BYTE *)memory + old_bytes, 0, size - old_bytes);
					if (units != old_units)
					{
						free_flags = block->flags & ~BLOCK_BUSY;
						if (free_flags & BLOCK_DIRECT)
						{
							s_heap_direct *direct = CONTAINING_RECORD(block, s_heap_direct, block);
							free_address = (BYTE *)direct + bytes;
							free_size = (old_units << 4) - bytes;
							status = NtFreeVirtualMemory(&free_address, &free_size, 0x8000);
							if (NT_SUCCESS(status))
								direct->committed -= free_size;
						}
						else
						{
							rest = block + units;
							rest->flags = free_flags;
							rest->previous_size = (WORD)units;
							rest->segment = block->segment;
							free_units = block->size - units;
							block->size = (WORD)units;
							block->flags &= ~BLOCK_LAST;
							if (free_flags & BLOCK_LAST)
							{
								s_heap_segment *segment = heap->segments[rest->segment];
								segment->last = rest;
								rest->size = (WORD)free_units;
								INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
								heap->total_free += free_units;
							}
							else
							{
								next = rest + free_units;
								if (next->flags & BLOCK_BUSY)
								{
									rest->size = (WORD)free_units;
									(rest + free_units)->previous_size = (WORD)free_units;
									INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
									heap->total_free += free_units;
								}
								else
								{
									rest->flags = next->flags;
									REMOVE_FREE_BLOCK(heap, next)
									heap->total_free -= next->size;
									free_units += next->size;
									if (free_units <= MAXIMUM_UNITS)
									{
										rest->size = (WORD)free_units;
										if (!(rest->flags & BLOCK_LAST))
											(rest + free_units)->previous_size = (WORD)free_units;
										else
										{
											s_heap_segment *segment = heap->segments[rest->segment];
											segment->last = rest;
										}
										INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
										heap->total_free += free_units;
									}
									else
										RtlpInsertFreeBlock(heap, rest, free_units);
								}
							}
						}
					}
				}
				else if ((block->flags & BLOCK_DIRECT) || !RtlpGrowBlockInPlace(heap, flags, block, size, units))
				{
					if (flags & FLAG_IN_PLACE)
						memory = 0;
					else
					{
						flags &= ~0x3ffc0000;
						if (block->flags & BLOCK_EXTRA)
						{
							flags &= ~0xe00;
							flags |= ((block->flags & 0xe0) | 0x10) << 4;
							old_extra = (s_heap_extra *)RtlpGetExtraStuffPointer(block);
							__try
							{
								if (old_extra->tag != 0 && !(old_extra->tag & 0x8000))
									flags |= old_extra->tag << 18;
							}
							__except (1)
							{
								block->flags &= ~BLOCK_EXTRA;
							}
						}
						else if (block->tag != 0)
							flags |= block->tag << 18;
						new_memory = RtlAllocateHeap(heap, flags & ~FLAG_ZERO, size);
						if (new_memory != 0)
						{
							new_block = (s_heap_block *)new_memory - 1;
							if (new_block->flags & BLOCK_EXTRA)
							{
								new_extra = (s_heap_extra *)RtlpGetExtraStuffPointer(new_block);
								if (block->flags & BLOCK_EXTRA)
								{
									old_extra = (s_heap_extra *)RtlpGetExtraStuffPointer(block);
									new_extra->carried_value = old_extra->carried_value;
								}
								else
									memset(new_extra, 0, sizeof(*new_extra));
							}
							memmove(new_memory, memory, size < old_bytes ? size : old_bytes);
							if (size > old_bytes && (flags & FLAG_ZERO))
								memset((BYTE *)new_memory + old_bytes, 0, size - old_bytes);
							RtlFreeHeap(heap, flags, memory);
						}
						memory = new_memory;
					}
				}
				if (memory == 0 && (flags & FLAG_RAISE))
				{
					record.ExceptionCode = NO_MEMORY;
					record.ExceptionRecord = 0;
					record.NumberParameters = 1;
					record.ExceptionFlags = 0;
					record.ExceptionInformation[0] = bytes;
					RtlRaiseException(&record);
				}
			}
		}
		__except (_exception_code() == NO_MEMORY ? 0 : 1)
		{
			memory = 0;
		}
	}
	__finally
	{
		if (locked)
			RtlLeaveCriticalSection(heap->lock);
	}
	if (old_memory == memory)
	{
		notify_monitor(11, memory, 0);
		notify_monitor(10, memory, size);
	}
	return memory;
}
