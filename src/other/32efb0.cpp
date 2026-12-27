// Heap library: a page of allocations of one size. Two bits of its bit map belong to each allocation: allocated, and
// divided, which says that a smaller cache uses the allocation as one of its own pages.
// @flags /O2 /GX
#include "other_lib.h"

c_find_link::c_find_link()
{
}

c_find_link::~c_find_link()
{
}

c_page::c_page(void *page_address, c_cache *page_cache, long page_size, c_cache *page_parent, long page_version)
{
	short elements = page_cache->allocations;
	short words = page_cache->vector_size;
	address = (byte *)page_address;
	size = page_size;
	version = page_version;
	allocated = 0;
	available = elements;
	first_free = 0;
	cache = page_cache;
	parent = page_parent;
	for (long i = 0; i < words; i++)
		vector[i] = 0;
}

long c_page::get_size_32f160()
{
	return parent == k_no_parent ? size : cache->allocation_size;
}

bool c_page::delete_allocation_32f180(s_allocation *allocation)
{
	if ((*allocation->vector & allocation->allocated_mask) && allocation->exact)
	{
		*allocation->vector &= ~(allocation->allocated_mask | allocation->divided_mask);
		if (first_free > allocation->word)
			first_free = (short)allocation->word;
		if (available <= 0)
			cache->insert_page_32fa40(this);
		allocated--;
		available++;
		if (allocated <= 0)
		{
			if (cache->parent != k_no_parent)
				cache->new_pages->delete_page_32b2c0(this);
			else
				cache->release_space_32fc30(cache->heap->maximum_free_pages);
		}
		return true;
	}
	return false;
}

// forgets all allocations but those that smaller caches use as pages
void c_page::delete_all_32f210()
{
	bool full = available <= 0;
	allocated = 0;
	available = cache->allocations;
	first_free = 0;
	if (cache->children > 0)
	{
		long count = cache->vector_size;
		for (long i = 0; i < count; i++)
		{
			dword divided = (vector[i] >> 1) & vector[i] & 0x55555555;
			dword used = (divided << 1) | divided;
			vector[i] &= used;
			if (used != 0)
			{
				long found = 0;
				for (; used != 0; used >>= 2)
					found += used & 1;
				allocated += (short)found;
				available -= (short)found;
			}
		}
	}
	else
	{
		long words = cache->vector_size;
		for (long i = 0; i < words; i++)
			vector[i] = 0;
	}
	if (full && available > 0)
		cache->insert_page_32fa40(this);
}

c_page *c_page::find_page_32f2c0(void *wanted, s_allocation *allocation, c_find *find, bool recursive)
{
	if (cache->children > 0 || allocation != 0)
	{
		bool exact;
		long index = cache->index_of((byte *)wanted - address, &exact);
		long word = index / 16;
		long shift = (15 - (index - word * 16)) * 2;
		dword allocated_mask = 2 << shift;
		dword divided_mask = 1 << shift;
		if (recursive && (vector[word] & allocated_mask) && (vector[word] & divided_mask))
		{
			c_page *child = cache->find_child_page_32e320(wanted, find);
			return child != 0 ? child->find_page_32f2c0(wanted, allocation, find, recursive) : 0;
		}
		if (allocation != 0)
		{
			allocation->address = wanted;
			allocation->cache = cache;
			allocation->exact = exact;
			allocation->page = this;
			allocation->divided_mask = divided_mask;
			allocation->vector = &vector[word];
			allocation->index = index;
			allocation->allocated_mask = allocated_mask;
			allocation->word = word;
			allocation->shift = shift;
		}
	}
	return this;
}

// fills the array from its end
bool c_page::multiple_new_32f3b0(long *actual, void **addresses, long requested)
{
	if (available > 0 && *actual < requested)
	{
		short words = cache->vector_size;
		for (; first_free < words; first_free++)
		{
			long word = first_free;
			long base = word * 16;
			dword &bits = vector[word];
			dword mask = 0x80000000;
			long bit = 0;
			while ((bits & 0xaaaaaaaa) != 0xaaaaaaaa)
			{
				for (; vector[word] & mask; mask >>= 2)
					bit++;
				if (bit < 16)
				{
					long index = base + bit;
					if (index >= cache->allocations)
						break;
					allocated++;
					available--;
					bits |= mask;
					if (available <= 0)
						cache->remove_page_32f9f0(this);
					addresses[requested - *actual - 1] = cache->address_of(address, index);
					if (++*actual >= requested)
						return true;
				}
				else
					report_failure_32ae60("Bit vector is corrupt in MultipleNew", true);
			}
		}
	}
	return *actual >= requested ? true : false;
}

void *c_page::new_allocation_32f500(bool divided)
{
	if (available > 0)
	{
		short words = cache->vector_size;
		for (; first_free < words; first_free++)
		{
			long word = first_free;
			dword &bits = vector[word];
			if ((bits & 0xaaaaaaaa) != 0xaaaaaaaa)
			{
				long bit = 0;
				dword mask = 0x80000000;
				for (; bits & mask; mask >>= 2)
					bit++;
				if (bit < 16)
				{
					long index = word * 16 + bit;
					if (index < cache->allocations)
					{
						allocated++;
						available--;
						vector[word] |= (divided ? mask >> 1 : 0) | mask;
						if (available <= 0)
							cache->remove_page_32f9f0(this);
						return cache->address_of(address, index);
					}
				}
				else
					report_failure_32ae60("Bit vector is corrupt in New", true);
			}
		}
	}
	return 0;
}

// steps to the next living allocation
bool c_page::walk_32f5d0(s_allocation *allocation, c_find *find)
{
	bool fresh = false;
	do
	{
		if (allocation->address != 0)
		{
			c_page *page = allocation->page;
			long count = allocation->cache->allocations;
			long start = allocation->index;
			for (long i = fresh ? 0 : 1; start + i < count; i++)
			{
				bool exact;
				void *found = page->cache->address_of(page->address, start + i);
				allocation->address = found;

				long index = page->cache->index_of((byte *)allocation->address - page->address, &exact);
				long word = index / 16;
				long shift = (15 - (index - word * 16)) * 2;
				allocation->address = found;
				allocation->cache = page->cache;
				allocation->exact = exact;
				allocation->page = page;
				allocation->allocated_mask = 2 << shift;
				allocation->divided_mask = 1 << shift;
				allocation->vector = &page->vector[word];
				allocation->index = index;
				allocation->word = word;
				allocation->shift = shift;
				if (!(*allocation->vector & allocation->divided_mask))
					return true;
			}
		}
		fresh = true;
	}
	while (allocation->cache->walk(allocation, find));
	return false;
}

// what somebody remembers about the page is out of date
c_page::~c_page()
{
	version++;
}
