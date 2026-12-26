// Base library: allocating, freeing and resizing blocks of a heap, sections of the executable, free space of a disk, and the
// choice of a partition for the utility drive.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _memmove 0x320890
extern "C"
{
	void *__cdecl memmove(void *, const void *, unsigned int);
	unsigned long __cdecl _exception_code(void);

	extern DWORD data_461d80;                // the entry of the cache table that drive Z: uses
	extern OBJECT_STRING data_411cb4;        // the whole disk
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

__forceinline void copy_smaller(void *to, const void *from, SIZE_T count, SIZE_T limit)
{
	if (count >= limit)
		count = limit;
	memmove(to, from, count);
}
__forceinline void copy_smaller2(void *to, const void *from, SIZE_T count, SIZE_T limit)
{
	memmove(to, from, count < limit ? count : limit);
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
									new_extra->settable = old_extra->settable;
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

// ---- sections of the executable

HANDLE WINAPI XGetSectionHandleA(const char *name)
{
	OBJECT_STRING wanted, found;
	XBE_SECTION_HEADER *section, *end;

	RtlInitAnsiString(&wanted, name);
	section = EXECUTABLE->sections;
	end = section + EXECUTABLE->section_count;
	for (; section < end; section++)
	{
		RtlInitAnsiString(&found, (const char *)section->SectionName);
		if (RtlEqualString(&wanted, &found, TRUE))
			return section;
	}
	SetLastError(1168);
	return INVALID_HANDLE_VALUE;
}

void *WINAPI XLoadSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeLoadSection((XBE_SECTION_HEADER *)section);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return 0;
	}
	return (void *)((XBE_SECTION_HEADER *)section)->VirtualAddress;
}

BOOL WINAPI XFreeSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeUnloadSection((XBE_SECTION_HEADER *)section);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	return TRUE;
}

extern "C" void *WINAPI function_2d57d3(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XLoadSectionByHandle(section);
	return 0;
}

extern "C" BOOL WINAPI function_2d57ee(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XFreeSectionByHandle(section);
	return FALSE;
}

DWORD WINAPI XGetSectionSize(HANDLE section)
{
	return ((XBE_SECTION_HEADER *)section)->VirtualSize;
}

DWORD WINAPI XGetParentalControlSetting(void)
{
	ULONG type, value;
	if (NT_SUCCESS(function_2d6f9c(XC_P_CONTROL_GAMES, &type, &value, sizeof(value), 0)))
		return value;
	return 0;
}

// ---- disks

BOOL WINAPI GetDiskFreeSpaceExA(const char *path, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free)
{
	FILE_FS_SIZE_INFORMATION information;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING name;
	HANDLE file;
	NTSTATUS status;
	unsigned __int64 cluster_size;
	unsigned __int64 free_bytes, total_bytes;

	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), 0);
	status = NtOpenFile(&file, 0x100001, &attributes, &io, 3, 0x800021);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		if (GetLastError() == 2)
			SetLastError(3);
		return FALSE;
	}
	status = NtQueryVolumeInformationFile(file, &io, &information, sizeof(information), FileFsSizeInformation);
	NtClose(file);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	cluster_size = information.BytesPerSector * information.SectorsPerAllocationUnit;
	free_bytes = (unsigned __int64)cluster_size * information.AvailableAllocationUnits.QuadPart;
	total_bytes = (unsigned __int64)cluster_size * information.TotalAllocationUnits.QuadPart;
	if (available != 0)
		available->QuadPart = free_bytes;
	if (total != 0)
		total->QuadPart = total_bytes;
	if (free != 0)
		free->QuadPart = free_bytes;
	return TRUE;
}

// the title keeps its partition; else one that no entry names, else the one used longest ago
NTSTATUS WINAPI XapiSelectCachePartition(BOOL secondary, DWORD *result, BOOL *format)
{
	BYTE sector[512];
	s_cache_table *table = (s_cache_table *)sector;
	s_cache_partition *entries = table->entries;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER offset;
	HANDLE disk;
	NTSTATUS status;
	DWORD title_id = EXECUTABLE->certificate->title_id;
	DWORD count, last, partition, found, i, p;

	InitializeObjectAttributes(&attributes, &data_411cb4, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenFile(&disk, 0xc0100000, &attributes, &io, 3, 0x10);
	if (NT_SUCCESS(status))
	{
		offset.LowPart = 0x800;
		offset.HighPart = 0;
		status = NtReadFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
		if (NT_SUCCESS(status))
		{
			found = HalDiskCachePartitionCount - 1;
			if (table->magic != CACHE_TABLE_MAGIC || table->end != CACHE_TABLE_END || table->version != 2)
			{
				memset(table, 0, sizeof(sector));
				table->magic = CACHE_TABLE_MAGIC;
				table->version = 2;
				table->end = CACHE_TABLE_END;
			}
			*format = TRUE;
			count = HalDiskCachePartitionCount;
			if (count > CACHE_PARTITIONS)
				count = CACHE_PARTITIONS;
			last = count - 1;
			partition = 0;
			for (i = 0; i < count; i++)
			{
				if (title_id == entries[i].title_id && entries[i].valid)
				{
					partition = entries[i].partition + FIRST_CACHE_PARTITION;
					found = i;
					*format = FALSE;
					break;
				}
			}
			if (partition == 0)
			{
				for (p = 0; p < count; p++)
				{
					for (i = 0; i < count; i++)
						if (entries[i].valid && entries[i].partition == p)
							break;
					if (i == count)
						partition = p + FIRST_CACHE_PARTITION;
				}
				if (partition == 0)
					partition = entries[last].partition + FIRST_CACHE_PARTITION;
			}
			if (partition >= count + FIRST_CACHE_PARTITION)
				partition = count + FIRST_CACHE_PARTITION - 1;
			*result = partition;
			data_461d80 = secondary ? last : 0;
			if (data_461d80 < found)
				memmove(&entries[1], &entries[0], found * sizeof(entries[0]));
			else if (data_461d80 > found)
				memmove(&entries[found], &entries[found + 1], (last - found) * sizeof(entries[0]));
			entries[data_461d80].title_id = title_id;
			entries[data_461d80].partition = partition - FIRST_CACHE_PARTITION;
			entries[data_461d80].valid = secondary == 0;
			NtWriteFile(disk, 0, 0, 0, &io, sector, sizeof(sector), &offset);
		}
		NtClose(disk);
	}
	return status;
}
