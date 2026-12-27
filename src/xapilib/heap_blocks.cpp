// The blocks of a heap. Begin with RtlAllocateHeap and RtlFreeHeap, then RtlReAllocateHeap; in front stand the parts that they
// share.
// @flags /O1 /Oi
#include "xapi_heap.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned long __cdecl _exception_code(void);
}

#define LONG_TAG 0x3c000000                  // a tag above 255, for which the header of a block has no room

// Takes a free block of any length out of its list; a list that becomes empty loses its bit.
#define REMOVE_ANY_BLOCK(heap, block) \
	{ \
		LIST_ENTRY *next_entry = (block)->free.Flink; \
		LIST_ENTRY *previous_entry = (block)->free.Blink; \
		previous_entry->Flink = next_entry; \
		next_entry->Blink = previous_entry; \
		if (next_entry == previous_entry && (block)->size < FREE_LISTS) \
			CLEAR_FREE_BIT(heap, block) \
	}

// The same, and looks whether a block that was filled still is; what comes out is not used.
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

// The same for a block of fewer than FREE_LISTS units.
#define REMOVE_SMALL_BLOCK(heap, block) \
	{ \
		LIST_ENTRY *next_entry = (block)->free.Flink; \
		LIST_ENTRY *previous_entry = (block)->free.Blink; \
		previous_entry->Flink = next_entry; \
		next_entry->Blink = previous_entry; \
		if (next_entry == previous_entry) \
			CLEAR_FREE_BIT(heap, block) \
	}

// Puts a free block into a list, by its length in units. Like INSERT_FREE_BLOCK, but clears all flags except BLOCK_LAST.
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
		if ((units) < FREE_LISTS) \
			INSERT_SMALL_BLOCK(heap, block, units) \
		else \
			INSERT_LARGE_BLOCK(heap, block, units) \
	}

// Tells a debug monitor that a block was allocated or freed.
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

// Joins a free block with the free blocks before and behind it, which leave their lists. `size` is in units and grows; `listed`
// says that the block itself is in a list. Returns where the joined block begins; it is in no list.
// @retail 0x2d34a6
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

// Puts free memory into the lists, as several blocks if it is longer than one block may be. Counts it in `total_free`.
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

// Where the extra facts of a block stand: in front of the block for memory straight from the kernel, else in its last unit.
// @retail 0x2d3845
void *WINAPI RtlpGetExtraStuffPointer(s_heap_block *block)
{
	if (block->flags & BLOCK_DIRECT)
		return &CONTAINING_RECORD(block, s_heap_direct, block)->extra;
	return block + block->size - 1;
}

// Makes a block longer if the memory behind it is free or can be committed; what is left over becomes a free block. FALSE if
// that is not possible.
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
	if (block_flags & BLOCK_LAST)
	{
		free_units = (units - block->size) << 4;
		free_units = free_units + (PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
		next = RtlpFindAndCommitPages(heap, heap->segments[block->segment], &free_units, next);
		if (next == 0)
			return FALSE;
		free_units = free_units / UNIT;
		next = RtlpCoalesceFreeBlocks(heap, next, &free_units, FALSE);
		next_flags = next->flags;
		if (free_units + block->size < units)
		{
			RtlpInsertFreeBlock(heap, next, free_units);
			heap->total_free += free_units;      // as in the original: RtlpInsertFreeBlock has counted them already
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
	if ((flags & HEAP_ZERO_MEMORY) && bytes > old_bytes)
		memset((BYTE *)(block + 1) + old_bytes, 0, bytes - old_bytes);
	block->flags &= ~BLOCK_USER_FLAGS;
	block->flags |= flags >> 4 & BLOCK_USER_FLAGS;
	return TRUE;
}

// The size in bytes that was asked for when the block was allocated, or -1 if it is not in use.
// @retail 0x2d3cee
SIZE_T WINAPI RtlSizeHeap(HANDLE, ULONG, void *memory)
{
	s_heap_block *block = (s_heap_block *)memory - 1;
	if (!(block->flags & BLOCK_BUSY))
		return (SIZE_T)-1;
	if (block->flags & BLOCK_DIRECT)
		return CONTAINING_RECORD(block, s_heap_direct, block)->committed - block->size;
	return (block->size << 4) - block->unused_bytes;
}

// Allocates a block: from the list of its size, else from the next larger one, from the large blocks, or from the system. Very
// large blocks come straight from the kernel. Returns 0 if there is no memory, or raises STATUS_NO_MEMORY with
// HEAP_GENERATE_EXCEPTIONS.
// @retail 0x2d4690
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
	EXCEPTION_RECORD record;
	NTSTATUS status;

	flags |= heap->forced_flags;
	bytes = ((size != 0 ? size : 1) + UNIT + (UNIT - 1)) & ~(UNIT - 1);
	units = bytes >> 4;
	__try
	{
		if (!(flags & HEAP_NO_SERIALIZE))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
		}
		if (units < FREE_LISTS)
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
				list += lowest_bit_number(word);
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
			if (flags & HEAP_ZERO_MEMORY)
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
			status = STATUS_NO_MEMORY;
		}
		else if (heap->flags & HEAP_GROWABLE)
		{
			s_heap_direct *direct;
			direct = 0;
			bytes += sizeof(s_heap_direct) - UNIT;
			status = NtAllocateVirtualMemory((void **)&direct, 0, &bytes, MEM_COMMIT | (flags & HEAP_ZERO_MEMORY ? 0 : MEM_NOZERO), PAGE_READWRITE);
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
			status = STATUS_BUFFER_TOO_SMALL;
		if (flags & HEAP_GENERATE_EXCEPTIONS)
		{
			record.ExceptionCode = STATUS_NO_MEMORY;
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
		notify_monitor(MONITOR_ALLOCATED, result, size);
	return result;
}

// Frees a block and joins it with its free neighbours. FALSE only if the kernel does not take memory back that came straight
// from it.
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
	notify_monitor(MONITOR_FREED, memory, 0);
	flags |= heap->forced_flags;
	block = (s_heap_block *)memory - 1;
	__try
	{
		if (!(flags & HEAP_NO_SERIALIZE))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
		}
		if (!(block->flags & BLOCK_DIRECT))
		{
			units = block->size;
			joined = RtlpCoalesceFreeBlocks(heap, block, &units, FALSE);
			if (units < FREE_LISTS)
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

// Changes the size of a block: in its place if possible, else the block moves, unless HEAP_REALLOC_IN_PLACE_ONLY forbids it.
// Returns where the block is now, or 0 on failure; the old block then stays as it was.
// @retail 0x2d4fff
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
	if ((flags & (LONG_TAG | HEAP_SETTABLE_USER_VALUE)) || heap->tag_records != 0 || (((s_heap_block *)memory - 1)->flags & BLOCK_EXTRA))
		bytes += UNIT;
	__try
	{
		if (!(flags & HEAP_NO_SERIALIZE))
		{
			RtlEnterCriticalSection(heap->lock);
			locked = TRUE;
			flags ^= HEAP_NO_SERIALIZE;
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
					bytes = (bytes + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1);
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
					if (size > old_bytes && (flags & HEAP_ZERO_MEMORY))
						memset((BYTE *)memory + old_bytes, 0, size - old_bytes);
					if (units != old_units)
					{
						free_flags = block->flags & ~BLOCK_BUSY;
						if (free_flags & BLOCK_DIRECT)
						{
							s_heap_direct *direct = CONTAINING_RECORD(block, s_heap_direct, block);
							free_address = (BYTE *)direct + bytes;
							free_size = (old_units << 4) - bytes;
							status = NtFreeVirtualMemory(&free_address, &free_size, MEM_RELEASE);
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
					if (flags & HEAP_REALLOC_IN_PLACE_ONLY)
						memory = 0;
					else
					{
						flags &= ~HEAP_TAG_MASK;
						if (block->flags & BLOCK_EXTRA)
						{
							flags &= ~HEAP_SETTABLE_USER_FLAGS;
							flags |= ((block->flags & BLOCK_USER_FLAGS) | HEAP_SETTABLE_USER_VALUE >> 4) << 4;
							old_extra = (s_heap_extra *)RtlpGetExtraStuffPointer(block);
							__try
							{
								if (old_extra->tag != 0 && !(old_extra->tag & 0x8000))
									flags |= old_extra->tag << HEAP_TAG_SHIFT;
							}
							__except (EXCEPTION_EXECUTE_HANDLER)
							{
								block->flags &= ~BLOCK_EXTRA;
							}
						}
						else if (block->tag != 0)
							flags |= block->tag << HEAP_TAG_SHIFT;
						new_memory = RtlAllocateHeap(heap, flags & ~HEAP_ZERO_MEMORY, size);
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
							if (size > old_bytes && (flags & HEAP_ZERO_MEMORY))
								memset((BYTE *)new_memory + old_bytes, 0, size - old_bytes);
							RtlFreeHeap(heap, flags, memory);
						}
						memory = new_memory;
					}
				}
				if (memory == 0 && (flags & HEAP_GENERATE_EXCEPTIONS))
				{
					record.ExceptionCode = STATUS_NO_MEMORY;
					record.ExceptionRecord = 0;
					record.NumberParameters = 1;
					record.ExceptionFlags = 0;
					record.ExceptionInformation[0] = bytes;
					RtlRaiseException(&record);
				}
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
	if (old_memory == memory)
	{
		notify_monitor(MONITOR_FREED, memory, 0);
		notify_monitor(MONITOR_ALLOCATED, memory, size);
	}
	return memory;
}
