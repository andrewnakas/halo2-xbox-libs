// Heap library: finding the page of an address. A hash table of lists, the page table, holds each page by the address where it
// begins. An address inside a page has to be searched: first the page of the top cache, which begins at a multiple of its size,
// then the smaller page that was made of its allocation, and so on. So that this is not done each time, a second table
// remembers the recent addresses, cut down to the smallest page size, with their pages. It is used after recent_threshold
// searches, whatever their addresses (calls of find_recent), and then the beginnings of the allocations of each new page are entered as well. An
// entry has room for one address: a new one takes the place of an old one. Begin with find_allocation and delete_allocation.
// @flags /O2 /GX
#include "other_lib.h"

#define k_shortest_hash 0x400          // lists that the page table must have at least
#define k_shortest_recent 0x80         // entries that the table of recent addresses must have at least

// Makes the page table and the table of recent addresses, both empty and in one area. hash_entries and recent_entries are their
// lengths, which must be powers of two; `threshold` says after how many calls of find_recent the second one is used, `all_heaps` whether
// heaps share the table, and `growing` whether it may grow. It is reported if the numbers do not fit, or if there is no memory.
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
		top_page_mask = -1;                     // not known yet
		smallest_page_mask = -1;
		recent_calls = 0;
		recent_shift = 32 - recent_mask;
		recent_mask = (1 << recent_mask) - 1;
		recent_threshold = threshold;
		source = area_source;
		thread_safe = lock;
		// one area for both: the lists, then the recent addresses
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
				entry->clear();
			}
			page_count = 0;
		}
		else
			report_failure("Create hash fails in constructor for FIND", true);
	}
	else
		report_failure("Hash table size in constructor for FIND", true);
}

// Looks for an address among the recent ones. True if it is there; then *page gets its page. As long as the table of recent
// addresses is not in use, this only counts the calls.
__forceinline bool c_find::find_recent(void *address, c_page **page)
{
	size_t start = smallest_page_of(address);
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

// Takes a page out of the page table, and the beginnings of its allocations out of the recent addresses. As in the original an address
// further on in an allocation, in another of the smallest pages than its beginning, stays in the table of recent addresses if somebody has
// looked it up: who asks for it later gets the header of the page that has gone, which can stand for another page by then. If the table of
// recent addresses is not in use at the moment (reset_recent), all of them stay.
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
		// all smallest pages in which an allocation of this page begins
		c_cache *cache = page->cache;
		long step = recent_step(cache);
		for (long offset = 0; offset < cache->page_size; offset += step)
		{
			size_t start = smallest_page_of(address + offset);
			s_recent_page *entry = get_recent(start);
			if (start == entry->address)
				entry->clear();
		}
	}
	page_count--;
	release_exclusive();
}

// Returns true if the address lies in a page of the top cache, allocated or not. An external allocation counts as if it were as
// long as such a page: of a longer one the rest does not count, and after a shorter one there are addresses that count although
// they do not belong to it. The same goes for all functions here that search for the page of an address from the top cache.
// @retail 0x32d140
bool c_find::contains(void *address, c_cache *top_cache)
{
	claim_shared();
	c_page *page = top_cache->find_page(address, this);
	release_shared();
	return page != 0 ? true : false;
}

// Enters an address that was just looked up, with its page, among the recent ones, if their table is in use. The caller has the
// lock for reading; it is given back in any case, also if nothing is entered. Claiming it for writing can let other threads in, so the
// page is entered only if its version is still the same.
// @retail 0x32d1f0
void c_find::remember_page(void *address, c_page *page, long version)
{
	if (recent_calls >= recent_threshold)
	{
		upgrade();
		if (version == page->version)
		{
			size_t start = smallest_page_of(address);
			s_recent_page *entry = get_recent(start);
			entry->address = start;
			entry->page = page;
		}
		release_exclusive();
	}
	else
		release_shared();
}

// Takes over two page sizes of a heap, each less 1: that of the top cache and the smallest one. All heaps with one table must
// have the same size in the top cache, otherwise that is reported; of their smallest sizes the least counts.
// @retail 0x32d300
void c_find::set_masks(dword new_top_mask, dword new_smallest_page_mask)
{
	if (top_page_mask == -1 || top_page_mask == new_top_mask)
	{
		claim_exclusive();
		top_page_mask = new_top_mask;
		if (smallest_page_mask > new_smallest_page_mask)
			smallest_page_mask = new_smallest_page_mask;
		release_exclusive();
	}
	else
		report_failure("Different 'TopCache' sizes with 'SingleImage'", true);
}

// Gives the caller of next_allocation the address of the allocation to which it has come, its length, and whether its page counts it as
// allocated.
__forceinline void copy_result(s_allocation *allocation, bool *allocated, void **address, long *size)
{
	*allocated = allocation->is_allocated();
	*address = allocation->address;
	*size = allocation->page->get_allocation_size();
}

// Steps from the allocation at *address to the next one, or to the first one if *address is 0. Then *allocated says whether its
// page counts it as allocated, also while it waits in a stack of its cache (c_heap::next_allocation looks there), and *size gets
// its length. False at the end, or if no allocation begins at *address; then nothing is written.
// @retail 0x32d3f0
bool c_find::next_allocation(bool *allocated, void **address, c_cache *top_cache, long *size)
{
	void *start = *address;
	bool result;
	bool remember;                                  // `start` is not among the recent addresses, but should be
	c_page *page;
	s_allocation allocation;

	claim_shared();
	if (start != 0)
	{
		// from the allocation at `start` to the one after it
		remember = !find_recent(start, &page);
		if (remember)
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
					copy_result(&allocation, allocated, address, size);
					if (remember)           // only the next step can use it, and only if it begins in the same smallest page
						remember = smallest_page_of(start) == smallest_page_of(allocation.address);
				}
			}
		}
		else
			result = false;
	}
	else
	{
		// The first one of all: the step begins at the top cache, without a page. As in the original the method is called on a null pointer;
		// that does no harm, because it does not use `this`.
		page = 0;
		remember = false;
		allocation.address = 0;
		allocation.cache = top_cache;
		allocation.page = 0;
		result = page->next_allocation(&allocation, this);
		if (result)
			copy_result(&allocation, allocated, address, size);
	}
	if (remember && result)
		remember_page(start, page, page->version);
	else
		release_shared();
	return result;
}

// Gives both tables back. The pages belong to c_new_pages.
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

// Finds the page of an address and gives the allocation back to its cache. If the address is not among the recent ones, the
// search begins at the pages of start_cache and goes down to smaller ones. False if there is no page, or if the cache does not
// take the allocation.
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
		if (thread_safe != 0)                   // always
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

// Finds the page of an address. *size gets the length of the allocations there, and `allocation`, if it is given, everything
// about this one. False if there is no page. If the address is among the recent ones, the page that is remembered is taken without a look
// at the page table; delete_page says when that one can be gone.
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

// Returns the page that begins at an address and was cut from a page of the cache `parent`, or 0. With k_no_parent it is a page
// that is an area. Both are needed, because a page and the first page cut from it begin at the same address.
// @retail 0x32d9c0
c_page *c_find::find_page(void *address, c_cache *parent)
{
	c_page *page;
	if (!shared)
	{
		c_list *list = get_list(address);
		for (page = c_page::from_own_link(list->first); page != 0; page = c_page::from_own_link(page->own_link.next))
			if (address == page->address && parent == page->parent)
				return page;
	}
	else
	{
		c_list *list = get_list(address);
		for (page = c_page::from_shared_link(list->first); page != 0; page = c_page::from_shared_link(page->shared_link.next))
			if (address == page->address && parent == page->parent)
				return page;
	}
	return 0;
}

// Makes both tables twice as long if there are too many pages for the lists. The caller has the lock for writing; it is free
// while memory comes and goes. Only one thread does this at a time; another one goes on without waiting. If there is no memory
// the tables stay as they are and never grow again. The new table of recent addresses begins empty.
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
			&& is_crowded())
		{
			// make the new tables, with the lock free
			long i;
			release_exclusive();
			c_list *new_hash = (c_list *)source->new_area(mask, new_size, false);
			s_recent_page *new_recent = (s_recent_page *)(new_hash + new_hash_size);
			if (new_hash != 0)
			{
				for (i = 0; i < new_hash_size; i++)
					new (&new_hash[i]) c_list;
				for (i = 0; i < new_recent_size; i++)
					new_recent[i].clear();
			}
			claim_exclusive();
			if (new_hash != 0)
			{
				// put them in place, and move the pages over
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
				// give the old tables back, with the lock free again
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

// Enters a page in the page table, and its addresses among the recent ones, if their table is in use. Then the tables may grow,
// see `grow`.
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
		// all smallest pages in which an allocation of this page begins
		c_cache *cache = page->cache;
		long step = recent_step(cache);
		for (long offset = 0; offset < cache->page_size; offset += step)
		{
			size_t start = smallest_page_of(address + offset);
			s_recent_page *entry = get_recent(start);
			entry->address = start;
			entry->page = page;
		}
	}
	page_count++;
	if (is_crowded())
		grow();
	release_exclusive();
}
