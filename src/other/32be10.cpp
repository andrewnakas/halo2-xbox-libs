// Heap library: the heap: which cache serves which size, and everything that works on all caches together.
// @flags /O2 /GX
#include "other_lib.h"

bool c_heap::find_details_32be10(void *address, s_allocation *allocation, long *size)
{
	if (active)
	{
		long unused;
		if (size == 0)
			size = &unused;
		if (private_find->find_details_32d870(address, allocation, top_cache, size))
			return true;
		else if (public_find != 0 && public_find->find_details_32d870(address, allocation, top_cache, size))
			return true;
		else
			return false;
	}
	else
		return false;
}

c_cache *c_heap::find_cache_32be80(long size)
{
	if (size < large_size)
		return small_table[(size - 1) >> small_shift];
	else
		return large_table[(size - 1) >> large_shift];
}

bool c_heap::known_32beb0(void *address)
{
	if (active)
	{
		if (private_find->known_32d140(address, top_cache))
			return true;
		else if (public_find != 0)
			return public_find->known_32d140(address, top_cache);
	}
	return false;
}

void c_heap::lock_all_32bf00()
{
	if (active && thread_safe->claim_global_32ec50())
	{
		for (long i = 0; i < cache_count; i++)
			caches[i]->claim();
		private_find->claim_exclusive();
		new_pages->claim();
		thread_safe->engage_global_32ecb0();
	}
}

bool c_heap::multiple_delete_32c020(long count, void **addresses, long size)
{
	if (active)
	{
		bool result = true;
		long i;
		if (size > 0 && size <= maximum_size)
		{
			c_cache *parent = find_cache_32be80(size)->parent;
			for (i = 0; i < count; i++)
			{
				void *address = addresses[i];
				if (!private_find->delete_allocation_32d6a0(address, parent)
					&& !private_find->delete_allocation_32d6a0(address, top_cache)
					&& !public_find->delete_allocation_32d6a0(address, top_cache))
					result = false;
			}
		}
		else
		{
			for (i = 0; i < count; i++)
			{
				void *address = addresses[i];
				if (!private_find->delete_allocation_32d6a0(address, top_cache)
					&& !public_find->delete_allocation_32d6a0(address, top_cache))
					result = false;
			}
		}
		return result;
	}
	return false;
}

void *c_heap::new_allocation_32c110(long size, long *actual, bool zero)
{
	void *result = 0;
	if (active)
	{
		if (size > 0)
		{
			if (size <= maximum_size)
			{
				c_cache *cache = find_cache_32be80(size);
				result = cache->new_allocation_32e500();
				size = cache->allocation_size;
			}
			else
				result = external_cache->new_allocation_32e630(false, size);
		}
		else
			result = 0;
		if (result != 0)
		{
			if (actual != 0)
				*actual = size;
			if (zero)
				memset(result, 0, size);
		}
	}
	return result;
}

bool c_heap::truncate_32c180(long maximum_free_space)
{
	bool result = true;
	if (active)
	{
		for (long i = 0; i < cache_count; i++)
			if (!caches[i]->truncate_32e840())
				result = false;
		top_cache->release_space_32e6d0(maximum_free_space / top_cache->allocation_size);
	}
	return result;
}

void c_heap::unlock_all_32c1e0(bool partial)
{
	if (active && thread_safe->release_global_32ece0(true))
	{
		new_pages->release();
		private_find->release_exclusive();
		if (!partial)
			for (long i = 0; i < cache_count; i++)
				caches[i]->release();
	}
}

bool c_heap::verify_32c300(void *address, long *size)
{
	long actual;
	s_allocation allocation;
	if (active && find_details_32be10(address, &allocation, &actual) && (*allocation.vector & allocation.allocated_mask)
		&& allocation.exact && !(actual > 0 && actual <= maximum_size && allocation.cache->search_32e760(address)))
	{
		if (size != 0)
			*size = actual;
		return true;
	}
	return false;
}

// the parameter hides the member: the check of the heap became a check of the pointer
bool c_heap::walk_32c380(bool *active, void **address, long *size)
{
	if (active && private_find->walk_32d3f0(active, address, top_cache, size))
	{
		if (*size > 0 && *size <= maximum_size && find_cache_32be80(*size)->search_32e760(*address))
			*active = false;
		return true;
	}
	return false;
}

c_heap::~c_heap()
{
	active = false;
	lock_all_32bf00();
	for (long i = 0; i < cache_count; i++)
		caches[i]->delete_all_32e300();
	new_pages->delete_all_32b850(false);
	unlock_all_32c1e0(true);
	if (small_table != 0)
		source->delete_area_329d30(small_table, small_table_size + large_table_size, false);
}

c_heap::c_heap(c_cache **small_caches, c_cache **large_caches, long maximum_free_space, c_new_pages *pages, c_find *own_find,
	c_find *shared_find, c_area_source *area_source, long small_count, long large_count, long small_stride, long large_stride, c_thread_safe *lock)
{
	if (small_count >= 1 && large_count >= 3)
	{
		c_cache *first_small = small_caches[0];
		c_cache *first_large = large_caches[0];
		c_cache *last_large = large_caches[large_count - 3];
		cache_count = small_count + large_count;
		minimum_size = first_small->allocation_size;
		large_size = first_large->allocation_size;
		maximum_size = last_large->allocation_size;
		caches = small_caches;
		external_cache = large_caches[large_count - 1];
		new_pages = pages;
		private_find = own_find;
		public_find = shared_find;
		source = area_source;
		top_cache = large_caches[large_count - 2];
		if (external_cache->page_size == top_cache->page_size && is_power_of_two_32ee00(source->get_page_size_329d60())
			&& source->get_page_size_329d60() >= get_page_size() && top_cache->page_size >= get_page_size()
			&& is_power_of_two_32ee00(top_cache->page_size) && small_stride > 0 && is_power_of_two_32ee00(small_stride)
			&& large_stride >= small_stride && is_power_of_two_32ee00(large_stride) && get_shift_32edd0(small_stride, &small_shift)
			&& get_shift_32edd0(large_stride, &large_shift))
		{
			long top_size = top_cache->page_size;
			long small_entries = large_size / small_stride;
			long large_entries = top_size / large_stride;
			long i;

			maximum_free_pages = maximum_free_space / top_cache->allocation_size;
			smallest_mask = top_cache->allocation_size - 1;
			thread_safe = lock;
			small_table_size = small_entries * sizeof(c_cache *);
			large_table_size = large_entries * sizeof(c_cache *);

			for (i = 0; i < small_count; i++)
			{
				c_cache *cache = small_caches[i];
				c_cache *next = small_caches[i + 1];
				long size = cache->allocation_size;
				long chunk = cache->chunk_size;
				long page = cache->page_size;
				if (size % small_stride != 0)
					report_failure_32ae60("Cache size not multiple of stride", true);
				if (size >= next->allocation_size)
					report_failure_32ae60("Cache sizes not in ascending order", true);
				if (size > chunk || chunk > page)
					report_failure_32ae60("Chunk size not suitable for cache", true);
				if (size >= page)
					report_failure_32ae60("Cache size larger than parent size", true);
				if (page > top_size)
					report_failure_32ae60("Parent size exceeds 'TopCache' size", true);
			}
			for (i = 0; i < large_count - 2; i++)
			{
				c_cache *cache = large_caches[i];
				c_cache *next = large_caches[i + 1];
				long size = cache->allocation_size;
				long chunk = cache->chunk_size;
				long page = cache->page_size;
				if (size % large_stride != 0)
					report_failure_32ae60("Cache size not multiple of stride", true);
				if (size >= next->allocation_size)
					report_failure_32ae60("Cache sizes not in ascending order", true);
				if (size > chunk || chunk > page)
					report_failure_32ae60("Chunk size not suitable for cache", true);
				if (size >= page)
					report_failure_32ae60("Cache size larger than parent size", true);
				if (page > top_size)
					report_failure_32ae60("Parent size exceeds 'TopCache' size", true);
			}
			for (i = large_count - 2; i < large_count; i++)
			{
				c_cache *cache = large_caches[i];
				long size = cache->allocation_size;
				if (size % large_stride != 0)
					report_failure_32ae60("Top cache size not multiple of minimum", true);
				if (size != cache->chunk_size)
					report_failure_32ae60("Chunk size not suitable for top cache", true);
				if (size != cache->page_size)
					report_failure_32ae60("Page size not suitable for top cache", true);
				if (cache->cache_size != 0)
					report_failure_32ae60("Cache size not zero for top cache", true);
			}

			small_table = (c_cache **)source->new_area_329d80(source->get_page_size_329d60() - 1, small_table_size + large_table_size, false);
			if (small_table != 0)
			{
				long k = 0;
				for (i = 0; i < small_entries; i++)
				{
					if ((i + 1) * small_stride > small_caches[k]->allocation_size)
						k++;
					small_table[i] = small_caches[k];
				}
				large_table = (c_cache **)((byte *)small_table + small_table_size);
				k = 0;
				for (i = 0; i < large_entries; i++)
				{
					if ((i + 1) * large_stride > large_caches[k]->allocation_size)
						k++;
					large_table[i] = large_caches[k];
				}
				for (i = 0; i < cache_count - 1; i++)
				{
					c_cache *cache = caches[i];
					long page = cache->page_size;
					c_cache *parent = find_cache_32be80(page);
					bool top = cache == parent;
					if (is_power_of_two_32ee00(page) && page >= 0x20 && page == parent->allocation_size)
					{
						if ((dword)page < smallest_mask)
							smallest_mask = page - 1;
						cache->update_32ea10(this, pages, top ? NO_PARENT : parent, private_find, public_find);
					}
					else
						report_failure_32ae60("Parent bucket is invalid", true);
				}
				external_cache->update_32ea10(this, pages, top_cache, private_find, public_find);
				new_pages->top_cache = top_cache;
				private_find->update_masks_32d300(top_cache->allocation_size - 1, smallest_mask);
				if (public_find != 0)
					public_find->update_masks_32d300(top_cache->allocation_size - 1, smallest_mask);
				active = true;
			}
			else
				report_failure_32ae60("Mapping table in constructor for HEAP", true);
		}
		else
			report_failure_32ae60("The allocation sizes in constructor for HEAP", true);
	}
	else
		report_failure_32ae60("A heap size in constructor for HEAP", true);
}

bool c_heap::delete_allocation_32ca20(void *address, long size)
{
	if (active)
	{
		if (size > 0 && size <= maximum_size && private_find->delete_allocation_32d6a0(address, find_cache_32be80(size)))
			return true;
		if (private_find->delete_allocation_32d6a0(address, top_cache))
			return true;
		if (public_find != 0)
		{
			if (size > 0 && size <= maximum_size && public_find->delete_allocation_32d6a0(address, find_cache_32be80(size)))
				return true;
			return public_find->delete_allocation_32d6a0(address, top_cache);
		}
	}
	return false;
}

void c_heap::delete_all_32cab0(bool recycle)
{
	if (active)
	{
		lock_all_32bf00();
		private_find->clear_lookaside();
		for (long i = 0; i < cache_count; i++)
			caches[i]->delete_all_32e300();
		new_pages->delete_all_32b850(recycle);
		unlock_all_32c1e0(false);
		if (recycle)
			top_cache->release_space_32e6d0(maximum_free_pages);
	}
}

bool c_heap::multiple_new_32cb20(long *actual, void **addresses, long requested, long size, long *space, bool zero)
{
	if (active)
	{
		long unused;
		if (actual == 0)
			actual = &unused;
		*actual = 0;
		if (size > 0)
		{
			if (size <= maximum_size)
			{
				c_cache *cache = find_cache_32be80(size);
				size = cache->allocation_size;
				cache->multiple_new_32e360(actual, addresses, requested);
				if (space != 0)
					*space = size;
				if (zero)
					for (long i = *actual - 1; i >= 0; i--)
						memset(addresses[i], 0, size);
				return *actual == requested ? true : false;
			}
			else
			{
				for (; *actual < requested; ++*actual)
				{
					addresses[*actual] = new_allocation_32c110(size, 0, false);
					if (addresses[*actual] == 0)
						break;
				}
				if (space != 0)
					*space = size;
				return *actual == requested ? true : false;
			}
			
		}
	}
	return false;
}

#define ABSOLUTE(x) ((x) < 0 ? -(x) : (x))

// move: how much the allocation has to grow or shrink before a new one is made
void *c_heap::resize_32cc40(void *address, long new_size, long move, long *space, bool keep, bool zero)
{
	long size;
	if (active && find_details_32be10(address, 0, &size))
	{
		long used = size < new_size ? size : new_size;
		if (used > 0)
		{
			void *result;
			long actual;
			if (new_size <= maximum_size)
			{
				c_cache *cache = find_cache_32be80(new_size);
				actual = cache->allocation_size;
				long change = actual - size;
				if ((move > 0 && ABSOLUTE(change) >= move) || (move < 0 && (change > 0 || change <= move)))
					result = cache->new_allocation_32e500();
				else if (change > 0)
					return 0;
				else
				{
					if (space != 0)
						*space = size;
					return address;
				}
			}
			else
			{
				long change = new_size - size;
				if ((move > 0 && ABSOLUTE(change) >= move) || (move < 0 && (change > 0 || change <= move)))
				{
					actual = new_size;
					result = external_cache->new_allocation_32e630(false, new_size);
				}
				else if (change > 0)
					return 0;
				else
				{
					if (space != 0)
						*space = size;
					return address;
				}
			}
			if (result != 0)
			{
				memcpy(result, address, used);
				if (space != 0)
					*space = actual;
				if (!keep && !delete_allocation_32ca20(address, size))
					report_failure_32ae60("Deleting allocation in Resize", true);
				if (zero)
				{
					long rest = actual - used;
					if (rest > 0)
						memset((byte *)result + used, 0, rest);
				}
			}
			return result;
		}
	}
	return 0;
}
