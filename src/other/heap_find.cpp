// Heap library: finding the page of an address. A table of lists holds all pages by their addresses; a second one, `recent`,
// remembers the page of each address that was looked up, cut down to the smallest page size. The second one is used only after
// recent_threshold calls. If an address is not among the recent ones, the search begins at the page of the top cache and goes
// down from page to smaller page. Begin with find_allocation and delete_allocation.
// @flags /O2 /GX
#include "other_lib.h"

#define k_shortest_hash 0x400         // entries
#define k_shortest_recent 0x80

// Lengths of the two tables, powers of two; the calls after which the second one is used; whether heaps share the table;
// whether it may grow. Lengths that do not fit, and a lack of memory, are reported.
// @symbol ??0c_find@@QAE@JJJ_N0PAUc_area_source@@PAUc_thread_safe@@@Z 0x32cdf0
c_find::c_find(long hash_entries, long recent_entries, long threshold, bool all_heaps, bool growing, c_area_source *area_source, c_thread_safe *lock)
{
	long mask = area_source->get_page_size() - 1;

	if (is_power_of_two(mask + 1) && threshold >= 0 && hash_entries >= k_shortest_hash && get_shift(hash_entries, &hash_mask)
		&& recent_entries >= k_shortest_recent && get_shift(recent_entries, &recent_mask))
	{
		long hash_bytes = hash_entries * sizeof(c_list);
		long recent_bytes = recent_entries * sizeof(s_recent_page);
		long size = hash_bytes + recent_bytes;
		hash_size = hash_entries;
		hash_shift = 32 - hash_mask;            // get_shift has left the exponents in the masks
		hash_mask = (1 << hash_mask) - 1;
		shared = all_heaps;
		can_grow = growing;
		recent_size = recent_entries;
		top_mask = -1;                          // not known yet
		smallest_page_mask = -1;
		recent_calls = 0;
		recent_shift = 32 - recent_mask;
		recent_mask = (1 << recent_mask) - 1;
		recent_threshold = threshold;
		source = area_source;
		thread_safe = lock;
		hash = (c_list *)area_source->new_area(mask, size, false);
		recent = (s_recent_page *)(hash + hash_size);
		if (hash != 0)
		{
			long i;
			for (i = 0; i < hash_entries; i++)
				new (&hash[i]) c_list;
			for (i = 0; i < recent_size; i++)
			{
				s_recent_page *entry = &recent[i];
				entry->address = k_no_address;
				entry->page = k_no_page;
			}
			page_count = 0;
		}
		else
			report_failure("Create hash fails in constructor for FIND", true);
	}
	else
		report_failure("Hash table size in constructor for FIND", true);
}

// Looks for an address among the recent ones; true if it is there. As long as they are not in use this only counts the calls.
__forceinline bool c_find::find_recent(void *address, c_page **page)
{
	dword start = (dword)address & ~smallest_page_mask;
	if (recent_calls >= recent_threshold)
	{
		s_recent_page *entry = get_recent(start);
		if (start == entry->address)
		{
			*page = entry->page;
			return true;
		}
	}
	else
		recent_calls++;
	return false;
}

// Takes a page out of the table, and its addresses out of the recent ones.
// @retail 0x32cff0
void c_find::delete_page(c_page *page)
{
	byte *address = page->address;
	claim_exclusive();
	if (!shared)
		page->own_link.remove(get_list(address));
	else
		page->shared_link.remove(get_list(address));
	if (recent_calls >= recent_threshold)
	{
		// all addresses under which the page may have been looked up
		c_cache *cache = page->cache;
		long step = cache->allocation_size;
		if (step <= (long)smallest_page_mask)
			step = smallest_page_mask + 1;
		for (long offset = 0; offset < cache->page_size; offset += step)
		{
			dword start = (dword)(address + offset) & ~smallest_page_mask;
			s_recent_page *entry = get_recent(start);
			if (start == entry->address)
			{
				entry->address = k_no_address;
				entry->page = k_no_page;
			}
		}
	}
	page_count--;
	release_exclusive();
}

// True if the address lies in a page of the top cache, or in the first part of a large allocation, as long as such a page.
// @retail 0x32d140
bool c_find::contains(void *address, c_cache *top_cache)
{
	claim_shared();
	c_page *page = top_cache->find_page(address, this);
	release_shared();
	return page != 0 ? true : false;
}

// Enters an address that was just looked up in the table of recent ones, if that is in use. The caller has the lock for
// reading; it is given back. Claiming it for writing lets other threads in, so the page is entered only if its version is still
// the same.
// @retail 0x32d1f0
void c_find::remember_page(void *address, c_page *page, long version)
{
	if (recent_calls >= recent_threshold)
	{
		upgrade();
		if (version == page->version)
		{
			dword start = (dword)address & ~smallest_page_mask;
			s_recent_page *entry = get_recent(start);
			entry->address = start;
			entry->page = page;
		}
		release_exclusive();
	}
	else
		release_shared();
}

// Takes over the page sizes of a heap, each less 1. All heaps with one table must have the same size in the top cache,
// otherwise a failure is reported; of the smallest sizes the least counts.
// @retail 0x32d300
void c_find::set_masks(dword new_top_mask, dword new_smallest_page_mask)
{
	if (top_mask == -1 || top_mask == new_top_mask)
	{
		claim_exclusive();
		top_mask = new_top_mask;
		if (smallest_page_mask > new_smallest_page_mask)
			smallest_page_mask = new_smallest_page_mask;
		release_exclusive();
	}
	else
		report_failure("Different 'TopCache' sizes with 'SingleImage'", true);
}

// Steps from one allocation to the next, or to the first if *address is 0. False at the end, or if *address is not the start of
// an allocation; then nothing is written.
// @retail 0x32d3f0
bool c_find::next_allocation(bool *allocated, void **address, c_cache *top_cache, long *size)
{
	void *start = *address;
	bool result;
	bool missed;
	c_page *page;
	s_allocation allocation;

	claim_shared();
	if (start != 0)
	{
		missed = !find_recent(start, &page);
		if (missed)
			page = top_cache->find_page(start, this);
		if (page != 0 && (page = page->find_allocation(start, &allocation, this, true)) != 0)
		{
			if (!allocation.exact)
				result = false;
			else
			{
				result = page->next_allocation(&allocation, this);
				if (result)
				{
					*allocated = (*allocation.vector & allocation.allocated_mask) != 0;
					*address = allocation.address;
					*size = allocation.page->get_allocation_size();
					if (missed)
						missed = ((dword)start & ~smallest_page_mask) == ((dword)allocation.address & ~smallest_page_mask);
				}
			}
		}
		else
			result = false;
	}
	else
	{
		page = 0;
		missed = false;
		allocation.address = 0;
		allocation.cache = top_cache;
		allocation.page = 0;
		result = page->next_allocation(&allocation, this);
		if (result)
		{
			*allocated = (*allocation.vector & allocation.allocated_mask) != 0;
			*address = allocation.address;
			*size = allocation.page->get_allocation_size();
		}
	}
	if (missed && result)                           // only a step inside the same smallest page is worth it
		remember_page(start, page, page->version);
	else
		release_shared();
	return result;
}

// Gives the tables back. The pages belong to c_new_pages.
// @symbol ??1c_find@@QAE@XZ 0x32d600
c_find::~c_find()
{
	long hash_bytes = hash_size * sizeof(c_list);
	long recent_bytes = recent_size * sizeof(s_recent_page);
	long size = hash_bytes + recent_bytes;
	for (long i = 0; i < hash_size; i++)
		hash[i].~c_list();
	source->delete_area(hash, size, false);
}

// Finds the page of an address and gives the allocation to its cache. The search begins at the pages of start_cache and goes
// down. False if there is no page.
// @retail 0x32d6a0
bool c_find::delete_allocation(void *address, c_cache *start_cache)
{
	c_page *page;
	claim_shared();
	bool missed = !find_recent(address, &page);
	if (missed)
	{
		page = start_cache->find_page(address, this);
		if (page != 0)
			page = page->find_allocation(address, 0, this, true);
	}
	if (page != 0)
	{
		c_cache *cache = page->cache;
		long version = page->version;
		if (thread_safe != 0)
			prefetch_once(cache, sizeof(c_cache));
		if (missed)
			remember_page(address, page, version);
		else
			release_shared();
		return cache->delete_allocation(address, page, version);
	}
	release_shared();
	return false;
}

// Finds the page of an address, the length of the allocations there, and, if `allocation` is given, everything about this one.
// False if there is no page.
// @retail 0x32d870
bool c_find::find_allocation(void *address, s_allocation *allocation, c_cache *top_cache, long *size)
{
	c_page *page;
	claim_shared();
	bool missed = !find_recent(address, &page);
	if (missed)
	{
		page = top_cache->find_page(address, this);
		if (page != 0)
			page = page->find_allocation(address, allocation, this, true);
	}
	else if (allocation != 0)
		page = page->find_allocation(address, allocation, this, true);
	bool result = page != 0;
	if (result)
		*size = page->get_allocation_size();
	if (missed && result)
		remember_page(address, page, page->version);
	else
		release_shared();
	return result;
}

// The page that begins at an address and was cut from a page of the cache `parent` (k_no_parent: it is an area), or 0. Both are
// needed: a page and the first page cut from it have the same address.
// @retail 0x32d9c0
c_page *c_find::find_page(void *address, c_cache *parent)
{
	c_page *page;
	if (!shared)
	{
		c_list *list = get_list(address);
		for (page = c_page::from_own_link(list->first); page != 0; page = c_page::from_own_link(page->own_link.first))
			if (address == page->address && parent == page->parent)
				return page;
	}
	else
	{
		c_list *list = get_list(address);
		for (page = c_page::from_shared_link(list->first); page != 0; page = c_page::from_shared_link(page->shared_link.first))
			if (address == page->address && parent == page->parent)
				return page;
	}
	return 0;
}

// Makes both tables twice as long if the first is more than three quarters full. The caller has the lock for writing; it is
// free while memory comes and goes. Without memory the tables stay as they are for ever. Another thread that comes meanwhile
// goes on without waiting.
// @retail 0x32da70
void c_find::grow()
{
	if (can_grow && spinlock.try_claim())
	{
		long mask = source->get_page_size() - 1;
		long new_hash_size = hash_size * 2;
		long new_recent_size = recent_size * 2;
		long new_hash_bytes = new_hash_size * sizeof(c_list);
		long old_hash_bytes = hash_size * sizeof(c_list);
		long old_recent_bytes = recent_size * sizeof(s_recent_page);
		long old_size = old_hash_bytes + old_recent_bytes;
		long new_size = new_hash_bytes + new_recent_size * sizeof(s_recent_page);
		long new_hash_bits;                     // the exponents. Other names for these two can swap their places on the stack
		long new_recent_bits;
		if (is_power_of_two(mask + 1) && new_hash_size > 0 && get_shift(new_hash_size, &new_hash_bits)
			&& new_recent_size > 0 && get_shift(new_recent_size, &new_recent_bits)
			&& page_count + hash_size / 4 > hash_size)
		{
			long i;
			release_exclusive();
			c_list *new_hash = (c_list *)source->new_area(mask, new_size, false);
			s_recent_page *new_recent = (s_recent_page *)(new_hash + new_hash_size);
			if (new_hash != 0)
			{
				for (i = 0; i < new_hash_size; i++)
					new (&new_hash[i]) c_list;
				for (i = 0; i < new_recent_size; i++)
				{
					new_recent[i].address = k_no_address;
					new_recent[i].page = k_no_page;
				}
			}
			claim_exclusive();
			if (new_hash != 0)
			{
				long old_hash_size = hash_size;
				c_list *old_hash = hash;
				hash_size = new_hash_size;
				hash_shift = 32 - new_hash_bits;
				hash_mask = (1 << new_hash_bits) - 1;
				recent_size = new_recent_size;
				recent_shift = 32 - new_recent_bits;
				recent_mask = (1 << new_recent_bits) - 1;
				hash = new_hash;
				recent = new_recent;
				for (i = 0; i < old_hash_size; i++)
				{
					c_list *list = &old_hash[i];
					if (!shared)
					{
						while (list->first != 0)
						{
							c_page *page = c_page::from_own_link(list->first);
							c_list *target = get_list(page->address);
							page->own_link.remove(list);
							page->own_link.insert_first(target);
						}
					}
					else
					{
						while (list->first != 0)
						{
							c_page *page = c_page::from_shared_link(list->first);
							c_list *target = get_list(page->address);
							page->shared_link.remove(list);
							page->shared_link.insert_first(target);
						}
					}
				}
				release_exclusive();
				for (i = 0; i < old_hash_size; i++)
					old_hash[i].~c_list();
				source->delete_area(old_hash, old_size, false);
				claim_exclusive();
			}
			else
				can_grow = false;
		}
		spinlock.release();
	}
}

// Enters a page in the table, and its addresses in that of the recent ones; both grow when they become too full.
// @retail 0x32deb0
void c_find::insert_page(c_page *page)
{
	byte *address = page->address;
	claim_exclusive();
	if (!shared)
		page->own_link.insert_first(get_list(address));
	else
		page->shared_link.insert_first(get_list(address));
	if (recent_calls >= recent_threshold)
	{
		// all addresses under which the page may have been looked up
		c_cache *cache = page->cache;
		long step = cache->allocation_size;
		if (step <= (long)smallest_page_mask)
			step = smallest_page_mask + 1;
		for (long offset = 0; offset < cache->page_size; offset += step)
		{
			dword start = (dword)(address + offset) & ~smallest_page_mask;
			s_recent_page *entry = get_recent(start);
			entry->address = start;
			entry->page = page;
		}
	}
	page_count++;
	if (page_count + hash_size / 4 > hash_size)
		grow();
	release_exclusive();
}
