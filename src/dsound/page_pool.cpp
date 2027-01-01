// The page table through which the voices read their samples: begin with c_page_pool::map. An entry of the table shows one page
// of 4,096 bytes.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Fills in the record of a free range of `count` pages, from entry `first` of the page table on, and puts it into a list. Returns
// the record.
// @retail 0x3801fd
s_pages *c_page_pool::add_range(s_pages *range, word first, word count, s_list *list)
{
	list_insert_head(list, &range->entry);
	range->first = first;
	range->count = count;
	range->references = 0;
	range->base = 0;
	return range;
}

// Begins with two empty lists, one of ranges and one of records that are not used; open makes the records.
// @retail 0x38025a
c_page_pool::c_page_pool() : free_count(&g_free_pages)
{
	LIST_INIT(ranges);
	LIST_INIT(unused);
}

// Frees the page records and resets the free page count to zero.
// @retail 0x38027a
c_page_pool::~c_page_pool()
{
	FREE(entries);
	*free_count = 0;
}

// Makes the records for a table of `count` pages, one more than there can be ranges. In the beginning the pages are one free range. Fails
// if there is no memory.
// @retail 0x38029c
HRESULT c_page_pool::open(word count)
{
	*free_count = count;
	entries = (s_pages *)sound_allocate(k_data_tag, (count + 1) * sizeof(s_pages), 1);
	HRESULT result = HRESULT_FROM_POINTER(entries);
	if (SUCCEEDED(result))
	{
		largest = add_range(entries, 0, count, &ranges);
		for (dword i = 1; i < (dword)count + 1; i++)
			list_insert_tail(&unused, &entries[i].entry);
	}
	return result;
}

// Takes `count` pages out of the smallest free range that is large enough. `base` is the address of the memory that they will
// show. Returns the range with one reference, or null if no free range is large enough.
// @retail 0x380327
s_pages *c_page_pool::take_range(byte *base, word count)
{
	s_pages *found = 0;
	s_pages *range;
	if (largest && largest->count >= count)
	{
		for (range = (s_pages *)ranges.next; range != (s_pages *)&ranges; range = (s_pages *)range->entry.next)
		{
			if (!range->references && range->count >= count)
			{
				if (!found)
					found = range;
				else if (range->count < found->count)
					found = range;
			}
		}
		if (found)
		{
			if (count < found->count)
			{
				s_pages *rest = (s_pages *)list_unlink(unused.next);
				add_range(rest, found->first + count, found->count - count, &found->entry);
				found->count = count;
			}
			found->references = 1;
			found->base = base;
			*free_count -= found->count;
			if (found == largest)   // look for the free range that is the largest now
			{
				largest = 0;
				for (range = (s_pages *)ranges.next; range != (s_pages *)&ranges; range = (s_pages *)range->entry.next)
				{
					if (!range->references && (!largest || range->count > largest->count))
						largest = range;
				}
			}
		}
	}
	return found;
}

// Joins a free range with the free range after it. Returns the first one.
// @retail 0x3803f8
s_pages *c_page_pool::join(s_pages *range, s_pages *next)
{
	range->count += next->count;
	list_move_to_tail(&unused, &next->entry);
	return range;
}

// Locks `count` pages of memory from the address `base` on, so that they stay in place, and writes their physical addresses into
// the page table of the voices, from entry `first` on.
// @retail 0x380419
void __stdcall pages_show(dword first, byte *base, dword count)
{
	c_irql_level level;
	MmLockUnlockBufferPages(base, count << PAGE_SHIFT, k_lock_pages);
	for (; count; count--)
	{
		dword physical = MmGetPhysicalAddress(base);
		level.raise();
		APU_WAIT(2 * 4);
		APU(PAGE) = first;
		APU(PAGE_ADDRESS) = physical;
		level.lower();
		base += PAGE_SIZE;
		first++;
	}
}

// Unlocks memory that pages_show has locked. The entries of the page table stay as they are until they are used again.
// @retail 0x380486
void __stdcall pages_unlock(byte *base, dword count)
{
	MmLockUnlockBufferPages(base, count << PAGE_SHIFT, k_unlock_pages);
}

// Lets the voices read `size` bytes of memory and returns the range that shows them. The memory is locked in place until the last
// `unmap` of the range. If there is a range already that begins at the same page and has as many pages, it only gets one more
// reference. Else a single free range must be large enough: if there is none the function returns null, even if enough pages are free in all.
// @retail 0x3806be
s_pages *c_page_pool::map(void *data, dword size)
{
	c_irql_level level;
	dword count = (ADDRESS_BITS(data, k_page_mask) + size + k_page_mask) >> PAGE_SHIFT;
	data = (void *)((size_t)data & ~k_page_mask);
	s_pages *found;
	level.raise();
	for (s_pages *range = (s_pages *)ranges.next; range != (s_pages *)&ranges; range = (s_pages *)range->entry.next)
	{
		if (range->references && data == range->base && (word)count == range->count)
		{
			range->references++;
			found = range;
			goto done;
		}
	}
	found = take_range((byte *)data, (word)count);
	if (found)
	{
		level.lower();
		pages_show(found->first, (byte *)data, (word)count);
	}
done:
	level.lower();
	return found;
}

// Counts the pages of a range as free and joins the range with its free neighbors. The caller must have taken the last reference
// away before.
// @retail 0x38074d
void c_page_pool::free_range(s_pages *range)
{
	s_pages *other;
	*free_count += range->count;
	while ((other = (s_pages *)range->entry.next) != (s_pages *)&ranges)
	{
		if (other->references)
			break;
		range = join(range, other);
	}
	while ((other = (s_pages *)range->entry.prev) != (s_pages *)&ranges)
	{
		if (other->references)
			break;
		range = join(other, range);
	}
	if (!largest || range->count > largest->count)
		largest = range;
}

// Takes back one `map` of a range. After the last one its pages are free again and the memory is unlocked.
// @retail 0x38085d
void c_page_pool::unmap(s_pages *range)
{
	c_irql_lock lock;
	if (!--range->references)
	{
		byte *base = range->base;
		dword count = range->count;
		free_range(range);
		lock.lower();
		pages_unlock(base, count);
	}
}
