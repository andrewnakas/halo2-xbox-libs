// The blocks of a heap. Begin with RtlAllocateHeap and RtlFreeHeap, then RtlReAllocateHeap. In front are the parts that they
// share. RtlpGetExtraStuffPointer has to stand in front of RtlReAllocateHeap: the compiler gives other code if it has not seen it.
// @flags /O1 /Oi
#include "xapi_heap.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned long __cdecl _exception_code(void);
}

#define k_long_tag 0x3c000000                  // a tag above 255 has one of these bits set; the header of a block has no room for it
#define k_fill_at 0x18                         // bytes from the beginning of a free block to what is filled with k_fill_pattern
#define k_extra_not_filled 4                   // bytes at the end of a free block with k_block_extra that are left out of the filling

// Raises STATUS_NO_MEMORY with the number of bytes that could not be had. As an inline function it gives RtlAllocateHeap other code.
#define RAISE_NO_MEMORY(record, bytes) \
	{ \
		(record).ExceptionCode = STATUS_NO_MEMORY; \
		(record).ExceptionRecord = 0; \
		(record).NumberParameters = 1; \
		(record).ExceptionFlags = 0; \
		(record).ExceptionInformation[0] = bytes; \
		RtlRaiseException(&(record)); \
	}

// Takes a free block out of its list. A list that becomes empty loses its bit, if it has one: `list_has_bit` says so.
#define REMOVE_BLOCK(heap, block, list_has_bit) \
	{ \
		LIST_ENTRY *next_entry = (block)->free.Flink; \
		LIST_ENTRY *previous_entry = (block)->free.Blink; \
		previous_entry->Flink = next_entry; \
		next_entry->Blink = previous_entry; \
		if (next_entry == previous_entry && (list_has_bit)) \
			CLEAR_FREE_BIT(heap, block) \
	}

// The same for a block of any length, and for one of fewer than k_free_lists units.
#define REMOVE_ANY_BLOCK(heap, block) REMOVE_BLOCK(heap, block, (block)->size < k_free_lists)
#define REMOVE_SMALL_BLOCK(heap, block) REMOVE_BLOCK(heap, block, TRUE)

// Takes a free block of any length out of its list in the same way. A block with k_block_filled is also compared with k_fill_pattern, but
// nothing looks at what comes out.
#define REMOVE_FREE_BLOCK(heap, block) \
	{ \
		REMOVE_ANY_BLOCK(heap, block) \
		if ((block)->flags & k_block_filled) \
		{ \
			SIZE_T fill_size = ((block)->size * k_unit) - k_fill_at; \
			SIZE_T fill_found; \
			if (((block)->flags & k_block_extra) && fill_size > k_extra_not_filled) \
				fill_size -= k_extra_not_filled; \
			fill_found = RtlCompareMemoryUlong((BYTE *)(block) + k_fill_at, fill_size, k_fill_pattern); \
		} \
	}

// The next three put a free block into its list, by its length in units. Unlike INSERT_FREE_BLOCK they clear all flags except k_block_last.
// This one is for a block of fewer than k_free_lists units.
#define INSERT_SMALL_BLOCK(heap, block, units) \
	{ \
		LIST_ENTRY *list; \
		(block)->flags &= k_block_last; \
		list = &(heap)->free_lists[units]; \
		if (IsListEmpty(list)) \
			SET_FREE_BIT(heap, block) \
		InsertTailList(list, &(block)->free) \
	}

// For a longer block, which goes in front of the first block that is not shorter.
#define INSERT_LARGE_BLOCK(heap, block, units) \
	{ \
		LIST_ENTRY *list, *place; \
		s_heap_block *other; \
		(block)->flags &= k_block_last; \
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

// For a block of any length.
#define INSERT_ANY_BLOCK(heap, block, units) \
	{ \
		if ((units) < k_free_lists) \
			INSERT_SMALL_BLOCK(heap, block, units) \
		else \
			INSERT_LARGE_BLOCK(heap, block, units) \
	}

// Tells a debug monitor that a block was allocated or freed: `code` is k_monitor_allocated or k_monitor_freed.
__forceinline void notify_monitor(DWORD code, void *memory, SIZE_T size)
{
	s_heap_notify notify;
	notify.memory = memory;
	notify.size = size;
	notify.reserved_8 = 0;
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(code, &notify);
}

// Joins a free block with the free blocks before and after it, which leave their lists, as long as the whole is not longer than
// one block may be. `size` is in units and grows. `listed` says that the block itself is in a list. Returns where the joined
// block begins. It is in no list and not counted in `total_free`, except if `listed` was set and there was nothing to join.
// @retail 0x2d34a6
s_heap_block *WINAPI RtlpCoalesceFreeBlocks(s_heap *heap, s_heap_block *block, SIZE_T *size, BOOLEAN listed)
{
	s_heap_block *other;

	// the block in front
	other = block - block->previous_size;
	if (other != block && !(other->flags & k_block_busy) && *size + other->size <= k_maximum_units)
	{
		if (listed)
		{
			REMOVE_FREE_BLOCK(heap, block)
			heap->total_free -= block->size;
			listed = FALSE;
		}
		REMOVE_FREE_BLOCK(heap, other)
		other->flags = block->flags & k_block_last;
		if (other->flags & k_block_last)
			heap->segments[other->segment]->last = other;
		block = other;
		*size += other->size;
		heap->total_free -= other->size;
		other->size = (WORD)*size;
		if (!(other->flags & k_block_last))
			(other + *size)->previous_size = (WORD)*size;
	}
	// the block after this one
	if (!(block->flags & k_block_last))
	{
		other = block + *size;
		if (!(other->flags & k_block_busy) && *size + other->size <= k_maximum_units)
		{
			if (listed)
			{
				REMOVE_FREE_BLOCK(heap, block)
				heap->total_free -= block->size;
				listed = FALSE;
			}
			block->flags = other->flags & k_block_last;
			if (block->flags & k_block_last)
				heap->segments[block->segment]->last = block;
			REMOVE_FREE_BLOCK(heap, other)
			*size += other->size;
			heap->total_free -= other->size;
			block->size = (WORD)*size;
			if (!(block->flags & k_block_last))
				(block + *size)->previous_size = (WORD)*size;
		}
	}
	return block;
}

// Puts free memory of `size` units into the lists, as several blocks if it is longer than one block may be. Counts it in
// `total_free`.
// @retail 0x2d374b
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
		if (size > k_maximum_units)
		{
			units = k_maximum_units;
			if (size == k_maximum_units + 1)
				units -= 16;                     // so that not a single unit is left over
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
	if (!(flags & k_block_last))
		block->previous_size = previous_size;
}

// Returns where the s_heap_extra of a block is: in front of a direct block, else in the last unit of the block.
// @retail 0x2d3845
void *WINAPI RtlpGetExtraStuffPointer(s_heap_block *block)
{
	if (block->flags & k_block_direct)
		return &CONTAINING_RECORD(block, s_heap_direct, block)->extra;
	return block + block->size - 1;
}

// Makes a block longer if the memory after it is free or can be committed. `bytes` is what the caller wants to use, `units` the
// new length of the whole block. Up to two units that are left over stay with the block, more become a free block. Returns FALSE
// if the block cannot grow in its place.
// @retail 0x2d38f0
BOOLEAN WINAPI RtlpGrowBlockInPlace(s_heap *heap, ULONG flags, s_heap_block *block, SIZE_T bytes, SIZE_T units)
{
	SIZE_T free_units, old_bytes;
	s_heap_block *rest, *next;
	BYTE block_flags, next_flags;

	if (units > heap->direct_threshold)
		return FALSE;
	block_flags = block->flags;
	next = block + block->size;
	if (block_flags & k_block_last)
	{
		// commits the pages after the block; up to that call `free_units` counts bytes
		free_units = (units - block->size) * k_unit;
		free_units = free_units + (PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
		next = RtlpFindAndCommitPages(heap, heap->segments[block->segment], &free_units, next);
		if (next == 0)
			return FALSE;
		free_units = free_units / k_unit;
		next = RtlpCoalesceFreeBlocks(heap, next, &free_units, FALSE);
		next_flags = next->flags;
		if (free_units + block->size < units)
		{
			RtlpInsertFreeBlock(heap, next, free_units);
			heap->total_free += free_units;      // as in the original they are counted twice: RtlpInsertFreeBlock has done it already
			return FALSE;
		}
		free_units += block->size;
	}
	else
	{
		// takes the block after this one, if it is free and long enough
		next_flags = next->flags;
		if (next_flags & k_block_busy)
			return FALSE;
		free_units = block->size + next->size;
		if (free_units < units)
			return FALSE;
		REMOVE_FREE_BLOCK(heap, next)
		heap->total_free -= next->size;
	}
	// `free_units` was the length of both together; now it is what is left over
	free_units -= units;
	old_bytes = (block->size * k_unit) - block->unused_bytes;
	if (free_units <= 2)
	{
		units += free_units;
		free_units = 0;
	}
	// the extra record moves to the new last unit
	if (block_flags & k_block_extra)
	{
		s_heap_extra *old_extra = (s_heap_extra *)(block + block->size - 1);
		s_heap_extra *new_extra = (s_heap_extra *)(block + units - 1);
		*new_extra = *old_extra;
	}
	if (free_units == 0)
	{
		// the block takes everything
		block->size = (WORD)units;
		BYTE last = next_flags & k_block_last;
		block->flags |= last;
		block->unused_bytes = (BYTE)((units * k_unit) - bytes);
		if (!last)
			(block + block->size)->previous_size = block->size;
		else
			heap->segments[block->segment]->last = block;
	}
	else
	{
		block->size = (WORD)units;
		block->unused_bytes = (BYTE)((units * k_unit) - bytes);
		// `rest` becomes a free block, joined with a free block after it
		rest = block + units;
		rest->previous_size = (WORD)units;
		rest->segment = block->segment;
		if (next_flags & k_block_last)
		{
			// the free block ends at a gap or at the end of the segment
			heap->segments[rest->segment]->last = rest;
			rest->flags = next_flags;
			rest->size = (WORD)free_units;
			INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
			heap->total_free += free_units;
		}
		else
		{
			next = rest + free_units;
			if (next->flags & k_block_busy)
			{
				// a block in use is after it
				rest->flags = next_flags & ~k_block_last;
				rest->size = (WORD)free_units;
				(rest + free_units)->previous_size = (WORD)free_units;
				INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
				heap->total_free += free_units;
			}
			else
			{
				// joins it with the free block after it
				next_flags = next->flags;
				REMOVE_FREE_BLOCK(heap, next)
				heap->total_free -= next->size;
				free_units += next->size;
				rest->flags = next_flags;
				if (free_units <= k_maximum_units)
				{
					rest->size = (WORD)free_units;
					if (!(next_flags & k_block_last))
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
	// clears the new bytes if asked and takes over the user's flags from this call
	if ((flags & HEAP_ZERO_MEMORY) && bytes > old_bytes)
		memset((BYTE *)(block + 1) + old_bytes, 0, bytes - old_bytes);
	block->flags &= ~k_block_user_flags;
	block->flags |= flags >> k_user_flags_shift & k_block_user_flags;
	return TRUE;
}

// Returns the size in bytes that was asked for last, when the block was allocated or resized, or -1 if the block is not in use. For a
// direct block it can be too large after RtlReAllocateHeap, see there.
// @retail 0x2d3cee
SIZE_T WINAPI RtlSizeHeap(HANDLE, ULONG, void *memory)
{
	s_heap_block *block = (s_heap_block *)memory - 1;
	if (!(block->flags & k_block_busy))
		return (SIZE_T)-1;
	if (block->flags & k_block_direct)
		return CONTAINING_RECORD(block, s_heap_direct, block)->committed - block->size;
	return (block->size * k_unit) - block->unused_bytes;
}

// For the switch in RtlAllocateHeap: if `word` has a bit left the search is over, and `list` becomes the first of the 32 lists of this word. Else the
// next case goes on with the next word.
#define CHOOSE_LIST(first) \
	if (word != 0) \
	{ \
		list = &heap->free_lists[first]; \
		break; \
	}

// Fills in the record of a block that came straight from the kernel, and puts it into the heap's list of these.
__forceinline void begin_direct_block(s_heap *heap, s_heap_direct *&direct, SIZE_T &bytes, SIZE_T size)
{
	memset(direct, 0, sizeof(*direct));
	direct->block.size = (WORD)(bytes - size);
	direct->block.flags = k_block_busy | k_block_extra | k_block_direct;
	direct->committed = bytes;
	direct->reserved = bytes;
	InsertTailList(&heap->direct_blocks, &direct->entry)
}

// For RtlAllocateHeap: the memory after the first `units` units of a new block becomes a free block, `rest`, of `free_units` units, joined with a free
// block after it. `block_flags` are those that the whole had. A block with k_block_last ends at a gap or at the end of the segment.
__forceinline void split_new_block(s_heap *heap, s_heap_block *busy, SIZE_T units, BYTE block_flags, s_heap_block *&rest, SIZE_T &free_units)
{
	s_heap_block *next;

	rest = busy + units;
	rest->flags = block_flags;
	rest->previous_size = (WORD)units;
	rest->segment = busy->segment;
	rest->size = (WORD)free_units;
	if (block_flags & k_block_last)
	{
		// the block ends at a gap or at the end of the segment
		INSERT_ANY_BLOCK(heap, rest, (WORD)free_units)
		heap->total_free += free_units;
	}
	else
	{
		next = rest + free_units;
		if (next->flags & k_block_busy)
		{
			// a block in use is after it
			next->previous_size = (WORD)free_units;
			INSERT_ANY_BLOCK(heap, rest, (WORD)free_units)
			heap->total_free += free_units;
		}
		else
		{
			// joins it with the free block after it
			rest->flags = next->flags;
			REMOVE_ANY_BLOCK(heap, next)
			heap->total_free -= next->size;
			free_units += next->size;
			if (free_units <= k_maximum_units)
			{
				rest->size = (WORD)free_units;
				if (!(rest->flags & k_block_last))
					(rest + free_units)->previous_size = (WORD)free_units;
				INSERT_ANY_BLOCK(heap, rest, (WORD)free_units)
				heap->total_free += free_units;
			}
			else
				RtlpInsertFreeBlock(heap, rest, free_units);
		}
	}
}

// Allocates a block of at least `size` bytes. One of fewer than k_free_lists units comes from the list of its size, else from the
// list of the next larger size that has a block. If neither has one, the heap searches the large blocks before asking for
// more memory (RtlpExtendHeap). From k_free_lists units up it starts with the large blocks unless the request exceeds
// direct_threshold. Then it goes straight to the kernel if the heap may grow. Failure returns 0 or raises STATUS_NO_MEMORY
// with HEAP_GENERATE_EXCEPTIONS.
// @retail 0x2d4690
void *WINAPI RtlAllocateHeap(HANDLE handle, ULONG flags, SIZE_T size)
{
	s_heap *heap = (s_heap *)handle;
	BOOLEAN locked = FALSE;
	void *result;
	SIZE_T bytes, units, free_units;
	LIST_ENTRY *list, *entry;
	s_heap_block *block, *busy, *rest;
	BYTE block_flags;
	DWORD word_index, word;
	DWORD *words;
	s_heap_segment *segment;
	EXCEPTION_RECORD record;
	NTSTATUS status;                         // of a direct block; what the other branches set is not looked at

	flags |= heap->forced_flags;
	// as in the original a size less than 32 bytes below 4 GB is not refused: the sum wraps around to nearly nothing, and so is
	// the block
	bytes = ((size != 0 ? size : 1) + k_unit + (k_unit - 1)) & ~(k_unit - 1);
	units = bytes / k_unit;
	__try
	{
		if (!(flags & HEAP_NO_SERIALIZE))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
		}
		if (units < k_free_lists)
		{
			// a block of just this size, if there is one
			list = &heap->free_lists[units];
			if (!IsListEmpty(list))
			{
				block = CONTAINING_RECORD(list->Blink, s_heap_block, free);
				block_flags = block->flags;
				REMOVE_SMALL_BLOCK(heap, block)
				heap->total_free -= units;
				busy = block;
				busy->flags = k_block_busy | (block_flags & k_block_last);
				busy->unused_bytes = (BYTE)(bytes - size);
				busy->tag = 0;
				goto allocated;
			}
			// The next larger size: looks for the first bit that is set in free_bits, 32 in each word, from the bit for this size on. Without one
			// the large blocks are searched.
			word_index = units >> 5;
			words = (DWORD *)heap->free_bits + word_index;
			word = *words++ & ~((1 << (units & 31)) - 1);
			switch (word_index)
			{
			case 0:
				CHOOSE_LIST(0)
				word = *words++;
			case 1:
				CHOOSE_LIST(32)
				word = *words++;
			case 2:
				CHOOSE_LIST(64)
				word = *words++;
			case 3:
				CHOOSE_LIST(96)
			default:
				goto large;
			}
			list += lowest_bit_number(word);
			block = CONTAINING_RECORD(list->Blink, s_heap_block, free);
			REMOVE_SMALL_BLOCK(heap, block)
			goto found;
		}
		else if (units <= heap->direct_threshold)
			goto large;
		else if (heap->flags & HEAP_GROWABLE)
		{
			// longer than direct_threshold: gets memory of its own straight from the kernel
			s_heap_direct *direct;
			direct = 0;
			bytes += sizeof(s_heap_direct) - k_unit;      // the block's header is counted already
			status = NtAllocateVirtualMemory((void **)&direct, 0, &bytes, MEM_COMMIT | (flags & HEAP_ZERO_MEMORY ? 0 : MEM_NOZERO), PAGE_READWRITE);
			if (NT_SUCCESS(status))
			{
				begin_direct_block(heap, direct, bytes, size);
				result = direct + 1;
				goto done;
			}
		}
		else
			status = STATUS_BUFFER_TOO_SMALL;
failed:             // A failed extension joins requests that could not get a direct block.
		if (flags & HEAP_GENERATE_EXCEPTIONS)
			RAISE_NO_MEMORY(record, bytes)
		result = 0;
		goto done;
large:
		// the large blocks, the shortest first: is the last one long enough, and which is the first that is?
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
		// more memory for the heap
		block = RtlpExtendHeap(heap, bytes);
		if (block != 0)
		{
			RemoveEntryList(&block->free)
			goto found;
		}
		status = STATUS_NO_MEMORY;
		goto failed;
found:
		// A block that is long enough, already out of its list. What is left over after it becomes a free block. A single unit stays with
		// the block.
		block_flags = block->flags;
		heap->total_free -= block->size;
		busy = block;
		busy->flags = k_block_busy;
		free_units = busy->size - units;
		busy->size = (WORD)units;
		busy->unused_bytes = (BYTE)(bytes - size);
		busy->tag = 0;
		if (free_units != 0)
		{
			if (free_units == 1)
			{
				busy->size += 1;
				busy->unused_bytes += k_unit;
			}
			else
			{
				split_new_block(heap, busy, units, block_flags, rest, free_units);
				block_flags = 0;             // now it is `rest` that may be the last block
				if (rest->flags & k_block_last)
				{
					segment = heap->segments[rest->segment];
					segment->last = rest;
				}
			}
		}
		if (block_flags & k_block_last)
			busy->flags |= k_block_last;
allocated:          // Exact fits and split blocks both put the caller's data just past the header.
		result = busy + 1;
		if (locked)
		{
			RtlLeaveCriticalSection(heap->lock);
			locked = FALSE;
		}
		if (flags & HEAP_ZERO_MEMORY)
			memset(result, 0, size);
done:               // Direct allocations and failures leave the lock for the final cleanup.
		;
	}
	__finally
	{
		if (locked)
			RtlLeaveCriticalSection(heap->lock);
	}
	if (result != 0)
		notify_monitor(k_monitor_allocated, result, size);
	return result;
}

// Frees a block and joins it with free neighbors up to k_maximum_units. At the thresholds the heap can give whole pages
// back to the kernel unless it has its own commit function. `memory` may be 0. Whether the block is in use at all is not checked.
// Returns FALSE only if the kernel does not take the memory of a direct block back.
// @retail 0x2d4e0b
BOOLEAN WINAPI RtlFreeHeap(HANDLE handle, ULONG flags, void *memory)
{
	s_heap *heap = (s_heap *)handle;
	BOOLEAN locked = FALSE;
	BOOLEAN result = TRUE;
	s_heap_block *block, *joined;
	SIZE_T units;
	NTSTATUS status;

	if (memory == 0)
		return TRUE;
	notify_monitor(k_monitor_freed, memory, 0);
	flags |= heap->forced_flags;
	block = (s_heap_block *)memory - 1;
	__try
	{
		if (!(flags & HEAP_NO_SERIALIZE))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
		}
		if (!(block->flags & k_block_direct))
		{
			// joins it with its neighbors; then it goes into a list, or its pages go back to the kernel
			units = block->size;
			joined = RtlpCoalesceFreeBlocks(heap, block, &units, FALSE);
			if (units < k_free_lists)
			{
				INSERT_SMALL_BLOCK(heap, joined, (WORD)units)
				heap->total_free += units;
			}
			else if (units >= heap->decommit_block_threshold && heap->total_free + units >= heap->decommit_total_threshold)
				RtlpDeCommitFreeBlock(heap, joined, units);
			else if (units <= k_maximum_units)
			{
				INSERT_LARGE_BLOCK(heap, joined, (WORD)units)
				heap->total_free += units;
			}
			else
				RtlpInsertFreeBlock(heap, joined, units);
		}
		else
		{
			// a direct block goes back as a whole; that needs no lock anymore
			s_heap_direct *direct;
			direct = CONTAINING_RECORD(block, s_heap_direct, block);
			RemoveEntryList(&direct->entry)
			if (locked)
			{
				RtlLeaveCriticalSection(heap->lock);
				locked = FALSE;
			}
			units = 0;                       // for the kernel, the size: 0 releases all of it
			status = NtFreeVirtualMemory((void **)&direct, &units, MEM_RELEASE);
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

// For RtlReAllocateHeap: notes how much of a block that stays in its place is not used, and moves an extra record to its new last unit. The last two
// parameters are variables of the caller, only for the compiler; so are those of the next functions.
__forceinline void note_new_size(s_heap_block *block, SIZE_T units, SIZE_T bytes, SIZE_T size, s_heap_extra *&old_extra, s_heap_extra *&new_extra)
{
	if (block->flags & k_block_direct)
		block->size = (WORD)(bytes - size);
	else if (block->flags & k_block_extra)
	{
		old_extra = (s_heap_extra *)(block + block->size - 1);
		new_extra = (s_heap_extra *)(block + units - 1);
		*new_extra = *old_extra;
		block->unused_bytes = (BYTE)(bytes - size);
	}
	else
		block->unused_bytes = (BYTE)(bytes - size);
}

// For RtlReAllocateHeap: makes a block shorter, `units` long, and a free block of what is left over, joined with a free block after it. The flags
// are those of the block, but not in use.
__forceinline void split_shorter_block(s_heap *heap, s_heap_block *block, SIZE_T units, BYTE free_flags)
{
	s_heap_block *rest;
	s_heap_block *next;
	SIZE_T free_units;

	rest = block + units;
	rest->flags = free_flags;
	rest->previous_size = (WORD)units;
	rest->segment = block->segment;
	free_units = block->size - units;
	block->size = (WORD)units;
	block->flags &= ~k_block_last;
	if (free_flags & k_block_last)
	{
		// the block ends at a gap or at the end of the segment
		s_heap_segment *segment = heap->segments[rest->segment];
		segment->last = rest;
		rest->size = (WORD)free_units;
		INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
		heap->total_free += free_units;
	}
	else
	{
		next = rest + free_units;
		if (next->flags & k_block_busy)
		{
			// a block in use is after it
			rest->size = (WORD)free_units;
			(rest + free_units)->previous_size = (WORD)free_units;
			INSERT_FREE_BLOCK(heap, rest, (WORD)free_units)
			heap->total_free += free_units;
		}
		else
		{
			// joins it with the free block after it
			rest->flags = next->flags;
			REMOVE_FREE_BLOCK(heap, next)
			heap->total_free -= next->size;
			free_units += next->size;
			if (free_units <= k_maximum_units)
			{
				rest->size = (WORD)free_units;
				if (!(rest->flags & k_block_last))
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

// For RtlReAllocateHeap: gives the pages of a direct block after the first `bytes` bytes back to the kernel.
__forceinline void give_pages_back(s_heap_block *block, SIZE_T old_units, SIZE_T bytes, void *&free_address, SIZE_T &free_size, NTSTATUS &status)
{
	s_heap_direct *direct = CONTAINING_RECORD(block, s_heap_direct, block);
	free_address = (BYTE *)direct + bytes;
	free_size = (old_units * k_unit) - bytes;
	status = NtFreeVirtualMemory(&free_address, &free_size, MEM_RELEASE);
	if (NT_SUCCESS(status))
		direct->committed -= free_size;
}

// For RtlReAllocateHeap: allocates a new block, copies the content and frees the old one. `new_memory` is 0 if there is no memory, and the old block stays.
// Of an extra record only `carried_value` goes along.
__forceinline void copy_to_new_block(s_heap *heap, ULONG flags, s_heap_block *block, void *memory, SIZE_T size, SIZE_T old_bytes,
	void *&new_memory, s_heap_block *&new_block, s_heap_extra *&new_extra, s_heap_extra *&old_extra)
{
	new_memory = RtlAllocateHeap(heap, flags & ~HEAP_ZERO_MEMORY, size);
	if (new_memory != 0)
	{
		new_block = (s_heap_block *)new_memory - 1;
		if (new_block->flags & k_block_extra)
		{
			new_extra = (s_heap_extra *)RtlpGetExtraStuffPointer(new_block);
			if (block->flags & k_block_extra)
			{
				old_extra = (s_heap_extra *)RtlpGetExtraStuffPointer(block);
				new_extra->carried_value = old_extra->carried_value;
			}
			else
				memset(new_extra, 0, sizeof(*new_extra));
		}
		memmove(new_memory, memory, size < old_bytes ? size : old_bytes);
		if (size > old_bytes && (flags & HEAP_ZERO_MEMORY))
			memset((BYTE *)new_memory + old_bytes, 0, size - old_bytes);
		RtlFreeHeap(heap, flags, memory);
	}
}

// Changes the size of a block and returns where it is now. A block that is long enough stays and gives back what is left over. If
// it is too short, a block of a segment first tries to grow into the free memory after it (RtlpGrowBlockInPlace). Where that fails,
// and always for a direct block, the block moves, unless HEAP_REALLOC_IN_PLACE_ONLY forbids it.
// If allocation fails, the old block stays in use. The result is 0 unless HEAP_GENERATE_EXCEPTIONS raises STATUS_NO_MEMORY.
// An exception reading the tag clears k_block_extra. The outer handler returns 0 for exceptions other than STATUS_NO_MEMORY.
// Returns 0 also if `memory` is 0 or `size` is 2 GB or more. A block that is not in use comes back unchanged, as if all were well.
// @retail 0x2d4fff
void *WINAPI RtlReAllocateHeap(HANDLE handle, ULONG flags, void *memory, SIZE_T size)
{
	s_heap *heap = (s_heap *)handle;
	BOOLEAN locked = FALSE;
	void *old_memory, *new_memory;
	SIZE_T bytes, units, old_bytes, old_units, free_size;
	s_heap_block *block, *new_block;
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
	// the size with the header and, if needed, one more unit for an s_heap_extra
	bytes = ((size != 0 ? size : 1) + heap->alignment_round) & heap->alignment_mask;
	if ((flags & (k_long_tag | k_heap_settable_user_value)) || heap->tag_records != 0 || (((s_heap_block *)memory - 1)->flags & k_block_extra))
		bytes += k_unit;
	__try
	{
		if (!(flags & HEAP_NO_SERIALIZE))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
			flags ^= HEAP_NO_SERIALIZE;      // sets it: the calls below need not take the lock again
		}
		__try
		{
			block = (s_heap_block *)memory - 1;
			if (block->flags & k_block_busy)
			{
				// the old size: `old_bytes` is what RtlSizeHeap says, `old_units` the whole block
				if (block->flags & k_block_direct)
				{
					s_heap_direct *direct = CONTAINING_RECORD(block, s_heap_direct, block);
					old_bytes = direct->committed - block->size;
					old_units = (block->size + old_bytes) / k_unit;
					bytes += sizeof(s_heap_direct) - k_unit;
					bytes = (bytes + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1);
				}
				else
				{
					old_units = block->size;
					old_bytes = (old_units * k_unit) - block->unused_bytes;
				}
				units = bytes / k_unit;
				if (units <= old_units)
				{
					// There is room enough. A single unit that would be left over stays with the block.
					if (units + 1 == old_units)
					{
						units++;
						bytes += k_unit;
					}
					note_new_size(block, units, bytes, size, old_extra, new_extra);
					if (size > old_bytes && (flags & HEAP_ZERO_MEMORY))
						memset((BYTE *)memory + old_bytes, 0, size - old_bytes);
					// What is left over. As in the original the new size of a direct block is noted even if the kernel does not take its pages back:
					// `committed` then stays as it was, and RtlSizeHeap says too much.
					if (units != old_units)
					{
						free_flags = block->flags & ~k_block_busy;
						if (free_flags & k_block_direct)
							give_pages_back(block, old_units, bytes, free_address, free_size, status);
						else
							split_shorter_block(heap, block, units, free_flags);
					}
				}
				else if ((block->flags & k_block_direct) || !RtlpGrowBlockInPlace(heap, flags, block, size, units))
				{
					if (flags & HEAP_REALLOC_IN_PLACE_ONLY)
						memory = 0;
					else
					{
						// Passes the tag unless k_extra_tag_stays is set, and the user flags only with an extra record. RtlAllocateHeap ignores both.
						flags &= ~k_heap_tag_mask;
						if (block->flags & k_block_extra)
						{
							flags &= ~k_heap_settable_user_flags;
							flags |= ((block->flags & k_block_user_flags) | k_heap_settable_user_value >> k_user_flags_shift) << k_user_flags_shift;
							old_extra = (s_heap_extra *)RtlpGetExtraStuffPointer(block);
							__try
							{
								if (old_extra->tag != 0 && !(old_extra->tag & k_extra_tag_stays))
									flags |= old_extra->tag << k_heap_tag_shift;
							}
							__except (EXCEPTION_EXECUTE_HANDLER)
							{
								block->flags &= ~k_block_extra;
							}
						}
						else if (block->tag != 0)
							flags |= block->tag << k_heap_tag_shift;
						copy_to_new_block(heap, flags, block, memory, size, old_bytes, new_memory, new_block, new_extra, old_extra);
						memory = new_memory;
					}
				}
				if (memory == 0 && (flags & HEAP_GENERATE_EXCEPTIONS))
					RAISE_NO_MEMORY(record, bytes)
			}
		}
		__except (_exception_code() == STATUS_NO_MEMORY ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER)
		{
			memory = 0;
		}
	}
	__finally
	{
		if (locked)
			RtlLeaveCriticalSection(heap->lock);
	}
	// if the block has moved, RtlAllocateHeap and RtlFreeHeap have told the debug monitor already
	if (old_memory == memory)
	{
		notify_monitor(k_monitor_freed, memory, 0);
		notify_monitor(k_monitor_allocated, memory, size);
	}
	return memory;
}
