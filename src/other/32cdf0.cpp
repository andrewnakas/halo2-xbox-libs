// Heap library: finding the page of an address: a hash table of pages, and in front of it a table that remembers the page of
// the addresses looked up last, used only when the first table is asked often.
// @flags /O2 /GX
#include "other_lib.h"

c_find::c_find(long hash_entries, long lookaside_entries, long threshold, bool all_heaps, bool growing, c_area_source *area_source, c_thread_safe *lock)
{
	long mask = area_source->get_page_size_329d60() - 1;

	if (is_power_of_two_32ee00(mask + 1) && threshold >= 0 && hash_entries >= 0x400 && get_shift_32edd0(hash_entries, &hash_mask)
		&& lookaside_entries >= 0x80 && get_shift_32edd0(lookaside_entries, &lookaside_mask))
	{
		long hash_bytes = hash_entries * sizeof(c_list);
		long lookaside_bytes = lookaside_entries * sizeof(s_lookaside);
		long size = hash_bytes + lookaside_bytes;
		hash_size = hash_entries;
		hash_shift = 32 - hash_mask;
		hash_mask = (1 << hash_mask) - 1;
		shared = all_heaps;
		can_grow = growing;
		lookaside_size = lookaside_entries;
		single_mask = -1;
		page_mask = -1;
		lookaside_use = 0;
		lookaside_shift = 32 - lookaside_mask;
		lookaside_mask = (1 << lookaside_mask) - 1;
		lookaside_threshold = threshold;
		source = area_source;
		thread_safe = lock;
		hash = (c_list *)area_source->new_area_329d80(mask, size, false);
		lookaside = (s_lookaside *)(hash + hash_size);
		if (hash != 0)
		{
			long i;
			for (i = 0; i < hash_entries; i++)
				new (&hash[i]) c_list;
			for (i = 0; i < lookaside_size; i++)
			{
				s_lookaside *entry = &lookaside[i];
				entry->address = -1;
				entry->page = (c_page *)-1;
			}
			page_count = 0;
		}
		else
			report_failure_32ae60("Create hash fails in constructor for FIND", true);
	}
	else
		report_failure_32ae60("Hash table size in constructor for FIND", true);
}

// the table of the last addresses; counts the calls until they are enough to use it
__forceinline bool c_find::find_lookaside(void *address, c_page **page)
{
	dword start = (dword)address & ~page_mask;
	if (lookaside_use >= lookaside_threshold)
	{
		s_lookaside *entry = get_lookaside(start);
		if (start == entry->address)
		{
			*page = entry->page;
			return true;
		}
	}
	else
		lookaside_use++;
	return false;
}

void c_find::delete_page_32cff0(c_page *page)
{
	byte *address = page->address;
	claim_exclusive();
	if (!shared)
		page->private_link.remove_32ee80(get_list(address));
	else
		page->public_link.remove_32ee80(get_list(address));
	if (lookaside_use >= lookaside_threshold)
	{
		c_cache *cache = page->cache;
		long step = cache->allocation_size;
		if (step <= (long)page_mask)
			step = page_mask + 1;
		for (long offset = 0; offset < cache->page_size; offset += step)
		{
			dword start = (dword)(address + offset) & ~page_mask;
			s_lookaside *entry = get_lookaside(start);
			if (start == entry->address)
			{
				entry->address = -1;
				entry->page = (c_page *)-1;
			}
		}
	}
	page_count--;
	release_exclusive();
}

bool c_find::known_32d140(void *address, c_cache *top_cache)
{
	claim_shared();
	c_page *page = top_cache->find_parent_page_32e340(address, this);
	release_shared();
	return page != 0 ? true : false;
}

// called with the lock claimed for reading, gives it back
void c_find::insert_lookaside_32d1f0(void *address, c_page *page, long version)
{
	if (lookaside_use >= lookaside_threshold)
	{
		upgrade();
		if (version == page->version)
		{
			dword start = (dword)address & ~page_mask;
			s_lookaside *entry = get_lookaside(start);
			entry->address = start;
			entry->page = page;
		}
		release_exclusive();
	}
	else
		release_shared();
}

void c_find::update_masks_32d300(dword new_single_mask, dword new_page_mask)
{
	if (single_mask == -1 || single_mask == new_single_mask)
	{
		claim_exclusive();
		single_mask = new_single_mask;
		if (page_mask > new_page_mask)
			page_mask = new_page_mask;
		release_exclusive();
	}
	else
		report_failure_32ae60("Different 'TopCache' sizes with 'SingleImage'", true);
}

// steps from one allocation to the next
bool c_find::walk_32d3f0(bool *is_active, void **address, c_cache *top_cache, long *size)
{
	void *start = *address;
	bool result;
	bool missed;
	c_page *page;
	s_allocation allocation;

	claim_shared();
	if (start != 0)
	{
		missed = !find_lookaside(start, &page);
		if (missed)
			page = top_cache->find_parent_page_32e340(start, this);
		if (page != 0 && (page = page->find_page_32f2c0(start, &allocation, this, true)) != 0)
		{
			if (!allocation.exact)
				result = false;
			else
			{
				result = page->walk_32f5d0(&allocation, this);
				if (result)
				{
					*is_active = (*allocation.vector & allocation.allocated_mask) != 0;
					*address = allocation.address;
					*size = allocation.page->get_size_32f160();
					if (missed)
						missed = ((dword)start & ~page_mask) == ((dword)allocation.address & ~page_mask);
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
		result = page->walk_32f5d0(&allocation, this);
		if (result)
		{
			*is_active = (*allocation.vector & allocation.allocated_mask) != 0;
			*address = allocation.address;
			*size = allocation.page->get_size_32f160();
		}
	}
	if (missed && result)
		insert_lookaside_32d1f0(start, page, page->version);
	else
		release_shared();
	return result;
}

c_find::~c_find()
{
	long hash_bytes = hash_size * sizeof(c_list);
	long lookaside_bytes = lookaside_size * sizeof(s_lookaside);
	long size = hash_bytes + lookaside_bytes;
	for (long i = 0; i < hash_size; i++)
		hash[i].~c_list();
	source->delete_area_329d30(hash, size, false);
}

bool c_find::delete_allocation_32d6a0(void *address, c_cache *parent)
{
	c_page *page;
	claim_shared();
	bool missed = !find_lookaside(address, &page);
	if (missed)
	{
		page = parent->find_parent_page_32e340(address, this);
		if (page != 0)
			page = page->find_page_32f2c0(address, 0, this, true);
	}
	if (page != 0)
	{
		c_cache *cache = page->cache;
		long version = page->version;
		if (thread_safe != 0)
			prefetch_block(cache, sizeof(c_cache));
		if (missed)
			insert_lookaside_32d1f0(address, page, version);
		else
			release_shared();
		return cache->delete_allocation_32e1f0(address, page, version);
	}
	release_shared();
	return false;
}

bool c_find::find_details_32d870(void *address, s_allocation *allocation, c_cache *top_cache, long *size)
{
	c_page *page;
	claim_shared();
	bool missed = !find_lookaside(address, &page);
	if (missed)
	{
		page = top_cache->find_parent_page_32e340(address, this);
		if (page != 0)
			page = page->find_page_32f2c0(address, allocation, this, true);
	}
	else if (allocation != 0)
		page = page->find_page_32f2c0(address, allocation, this, true);
	bool result = page != 0;
	if (result)
		*size = page->get_size_32f160();
	if (missed && result)
		insert_lookaside_32d1f0(address, page, page->version);
	else
		release_shared();
	return result;
}

c_page *c_find::find_page_32d9c0(void *address, c_cache *parent)
{
	c_page *page;
	if (!shared)
	{
		c_list *list = get_list(address);
		for (page = c_page::from_private_link(list->first); page != 0; page = c_page::from_private_link(page->private_link.first))
			if (address == page->address && parent == page->parent)
				return page;
	}
	else
	{
		c_list *list = get_list(address);
		for (page = c_page::from_public_link(list->first); page != 0; page = c_page::from_public_link(page->public_link.first))
			if (address == page->address && parent == page->parent)
				return page;
	}
	return 0;
}

// twice the size for both tables. The lock is claimed for writing; it is given back while areas come and go.
void c_find::grow_32da70()
{
	if (can_grow && spinlock.try_claim())
	{
		long mask = source->get_page_size_329d60() - 1;
		long new_hash_size = hash_size * 2;
		long new_lookaside_size = lookaside_size * 2;
		long new_hash_bytes = new_hash_size * sizeof(c_list);
		long old_hash_bytes = hash_size * sizeof(c_list);
		long old_lookaside_bytes = lookaside_size * sizeof(s_lookaside);
		long old_size = old_hash_bytes + old_lookaside_bytes;
		long new_size = new_hash_bytes + new_lookaside_size * sizeof(s_lookaside);
		long new_hash_shift;
		long new_lookaside_shift;
		if (is_power_of_two_32ee00(mask + 1) && new_hash_size > 0 && get_shift_32edd0(new_hash_size, &new_hash_shift)
			&& new_lookaside_size > 0 && get_shift_32edd0(new_lookaside_size, &new_lookaside_shift)
			&& page_count + hash_size / 4 > hash_size)
		{
			long i;
			release_exclusive();
			c_list *new_hash = (c_list *)source->new_area_329d80(mask, new_size, false);
			s_lookaside *new_lookaside = (s_lookaside *)(new_hash + new_hash_size);
			if (new_hash != 0)
			{
				for (i = 0; i < new_hash_size; i++)
					new (&new_hash[i]) c_list;
				for (i = 0; i < new_lookaside_size; i++)
				{
					new_lookaside[i].address = -1;
					new_lookaside[i].page = (c_page *)-1;
				}
			}
			claim_exclusive();
			if (new_hash != 0)
			{
				long old_hash_size = hash_size;
				c_list *old_hash = hash;
				hash_size = new_hash_size;
				hash_shift = 32 - new_hash_shift;
				hash_mask = (1 << new_hash_shift) - 1;
				lookaside_size = new_lookaside_size;
				lookaside_shift = 32 - new_lookaside_shift;
				lookaside_mask = (1 << new_lookaside_shift) - 1;
				hash = new_hash;
				lookaside = new_lookaside;
				for (i = 0; i < old_hash_size; i++)
				{
					c_list *list = &old_hash[i];
					if (!shared)
					{
						while (list->first != 0)
						{
							c_page *page = c_page::from_private_link(list->first);
							c_list *target = get_list(page->address);
							page->private_link.remove_32ee80(list);
							page->private_link.insert_32eed0(target);
						}
					}
					else
					{
						while (list->first != 0)
						{
							c_page *page = c_page::from_public_link(list->first);
							c_list *target = get_list(page->address);
							page->public_link.remove_32ee80(list);
							page->public_link.insert_32eed0(target);
						}
					}
				}
				release_exclusive();
				for (i = 0; i < old_hash_size; i++)
					old_hash[i].~c_list();
				source->delete_area_329d30(old_hash, old_size, false);
				claim_exclusive();
			}
			else
				can_grow = false;
		}
		spinlock.release();
	}
}

void c_find::insert_page_32deb0(c_page *page)
{
	byte *address = page->address;
	claim_exclusive();
	if (!shared)
		page->private_link.insert_32eed0(get_list(address));
	else
		page->public_link.insert_32eed0(get_list(address));
	if (lookaside_use >= lookaside_threshold)
	{
		c_cache *cache = page->cache;
		long step = cache->allocation_size;
		if (step <= (long)page_mask)
			step = page_mask + 1;
		for (long offset = 0; offset < cache->page_size; offset += step)
		{
			dword start = (dword)(address + offset) & ~page_mask;
			s_lookaside *entry = get_lookaside(start);
			entry->address = start;
			entry->page = page;
		}
	}
	page_count++;
	if (page_count + hash_size / 4 > hash_size)
		grow_32da70();
	release_exclusive();
}
