// Heap library: a cache: a bucket with two stacks in front of it, allocations ready to hand out and deleted ones that still
// have to go back to their pages. The stacks exist as soon as the first allocation is made.
// @flags /O2 /GX /arch:SSE
#include "other_lib.h"

c_cache::c_cache(long allocation, long size, long chunk, long page, bool reuse, c_thread_safe *lock) : c_bucket(allocation, chunk, page)
{
	if (size >= 0 && size < 0x1ffff)
	{
		cache_active = false;
		recycle = reuse;
		thread_safe = lock;
		cache_size = (short)size;
		fill = 1;
		children = 0;
		deleted = 0;
		ready = 0;
		deleted_count = 0;
		ready_count = 0;
	}
	else
		report_failure_32ae60("Cache size in constructor for CACHE", true);
}

void c_cache::create_tables_32e0f0()
{
	if (deleted == 0)
	{
		long size = cache_size * sizeof(s_deleted);
		deleted = (s_deleted *)new_pages->new_special_32ba90(size);
	}
	if (ready == 0)
	{
		long size = cache_size * sizeof(void *);
		ready = (void **)new_pages->new_special_32ba90(size);
	}
	if (ready != 0 && deleted != 0)
	{
		cache_active = true;
		fill = 1;
		deleted_count = 0;
		ready_count = 0;
	}
}

// a page for a smaller cache
void *c_cache::create_data_page_32e160()
{
	claim();
	void *result = new_allocation_32fbd0(true, -1);
	release();
	return result;
}

bool c_cache::delete_allocation_32e1f0(void *address, c_page *page, long version)
{
	bool result;
	claim();
	if (cache_active)
	{
		if (recycle && (byte *)address < first_page_end && ready_count < cache_size)
		{
			ready[ready_count++] = address;
			result = true;
		}
		else
		{
			s_deleted *entry = &deleted[deleted_count++];
			entry->address = address;
			entry->page = page;
			entry->version = version;
			if (deleted_count >= cache_size)
			{
				long actual;
				result = multiple_delete_32fab0(deleted, &actual, deleted_count);
				deleted_count = 0;
			}
			else
				result = true;
		}
	}
	else
		result = delete_allocation_32f9a0(address, page, version);
	release();
	return result;
}

void c_cache::delete_all_32e300()
{
	cache_active = false;
	fill = 1;
	deleted_count = 0;
	ready_count = 0;
}

c_page *c_cache::find_child_page_32e320(void *address, c_find *find)
{
	return find->find_page_32d9c0((void *)((dword)address & ~(allocation_size - 1)), this);
}

c_page *c_cache::find_parent_page_32e340(void *address, c_find *find)
{
	dword mask = ~(page_size - 1);
	return find->find_page_32d9c0((void *)((dword)address & mask), parent);
}

bool c_cache::multiple_new_32e360(long *actual, void **addresses, long requested)
{
	bool result;
	claim();
	if (cache_active)
	{
		if (requested > ready_count && recycle)
		{
			while (deleted_count > 0 && ready_count < cache_size)
				ready[ready_count++] = deleted[--deleted_count].address;
		}
		if (requested <= ready_count)
		{
			for (long i = 0; i < requested; i++)
				addresses[i] = ready[--ready_count];
			*actual = requested;
			result = true;
		}
		else
		{
			result = multiple_new_32fb30(actual, addresses, requested);
			if (ready_count <= cache_size / 2)
			{
				long count;
				long room = cache_size - ready_count;
				grow_fill();
				multiple_new_32fb30(&count, &ready[ready_count], fill < room ? fill : room);
				ready_count += count;
			}
		}
	}
	else
	{
		if (cache_size > 1)
			create_tables_32e0f0();
		result = multiple_new_32fb30(actual, addresses, requested);
	}
	release();
	return result;
}

void *c_cache::new_allocation_32e500()
{
	void *result;
	claim();
	if (cache_active)
	{
		if (ready_count > 0)
			result = ready[--ready_count];
		else if (deleted_count > 0 && recycle)
			result = deleted[--deleted_count].address;
		else
		{
			grow_fill();
			if (multiple_new_32fb30(&ready_count, ready, fill))
				result = ready[--ready_count];
			else
				result = 0;
		}
	}
	else
	{
		if (cache_size > 1)
			create_tables_32e0f0();
		result = new_allocation_32fbd0(false, -1);
	}
	release();
	prefetch(result, 0x20);
	return result;
}

void *c_cache::new_allocation_32e630(bool divided, long size)
{
	claim();
	void *result = new_allocation_32fbd0(divided, size);
	release();
	return result;
}

void c_cache::release_space_32e6d0(long maximum_pages)
{
	claim();
	release_space_32fc30(maximum_pages);
	release();
}

// whether an allocation is free although its page says that it is not
bool c_cache::search_32e760(void *address)
{
	bool found = false;
	if (cache_active)
	{
		claim();
		if (cache_active)
		{
			long i;
			for (i = ready_count - 1; i >= 0; i--)
				if (address == ready[i])
				{
					found = true;
					break;
				}
			if (!found)
				for (i = deleted_count - 1; i >= 0; i--)
					if (address == deleted[i].address)
					{
						found = true;
						break;
					}
		}
		release();
	}
	return found;
}

// gives everything in the stacks back to the pages
bool c_cache::truncate_32e840()
{
	bool result = true;

	claim();
	cache_active = false;
	fill = 1;
	if (deleted_count > 0)
	{
		long actual;
		result = multiple_delete_32fab0(deleted, &actual, deleted_count) ? true : false;
		deleted_count = 0;
	}
	if (ready_count > 0)
	{
		private_find->claim_shared();
		for (ready_count--; ready_count >= 0; ready_count--)
		{
			void *address = ready[ready_count];
			c_page *page = parent->find_child_page_32e320(address, private_find);
			if (page != 0)
			{
				s_deleted *entry = &deleted[deleted_count++];
				entry->address = address;
				entry->page = page;
				entry->version = page->version;
			}
			else
				result = false;
		}
		private_find->release_shared();
	}
	if (deleted_count > 0)
	{
		long actual;
		result = multiple_delete_32fab0(deleted, &actual, deleted_count) && result;
		deleted_count = 0;
	}
	release();
	return result;
}

void c_cache::update_32ea10(c_heap *new_heap, c_new_pages *pages, c_cache *new_parent, c_find *new_private, c_find *new_public)
{
	if (new_parent != k_no_parent)
		new_parent->children++;
	update_32fc70(new_heap, pages, new_parent, new_private, new_public);
}

c_cache::~c_cache()
{
	if (cache_active)
		report_failure_32ae60("Cache active in destructor for CACHE", true);
}

bool c_cache::delete_data_page_32eaa0(void *address)
{
	bool result;
	s_allocation allocation;

	claim();
	private_find->claim_shared();
	c_page *page = find_parent_page_32e340(address, private_find);
	if (page != 0)
		page = page->find_page_32f2c0(address, &allocation, private_find, false);
	private_find->release_shared();
	if (page != 0)
		result = page->delete_allocation_32f180(&allocation);
	else
		report_failure_32ae60("No data page in DeleteDataPage", true);
	release();
	return result;
}
