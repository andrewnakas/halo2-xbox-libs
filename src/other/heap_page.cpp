// Heap library: a page of allocations of one length. Its bit vector has two bits for each allocation: allocated, and split,
// which says that a smaller cache uses the allocation as one of its own pages. Begin with c_page::new_allocation and
// find_allocation. The locks are the business of the callers.
// @flags /O2 /GX
#include "other_lib.h"

// Only calls the constructors of the links.
// @symbol ??0c_find_link@@QAE@XZ 0x32f010
c_find_link::c_find_link()
{
}

// Only calls the destructors of the links.
// @symbol ??1c_find_link@@QAE@XZ 0x32f070
c_find_link::~c_find_link()
{
}

// Fills in the header of a new page: nothing is allocated. page_size is k_usual_page or the bytes of the area.
// @symbol ??0c_page@@QAE@PAXPAUc_cache@@J1J@Z 0x32f0d0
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

// The bytes of an allocation in this page. A page with an area of its own is a single one.
// @retail 0x32f160
long c_page::get_allocation_size()
{
	return parent == k_no_parent ? size : cache->allocation_size;
}

// Marks an allocation as free. A page that was full goes back into the list of its bucket. An empty page is deleted; the top
// cache keeps as many as the heap says. False if the allocation is free already, or the address was not its start.
// @retail 0x32f180
bool c_page::delete_allocation(s_allocation *allocation)
{
	if ((*allocation->vector & allocation->allocated_mask) && allocation->exact)
	{
		*allocation->vector &= ~(allocation->allocated_mask | allocation->split_mask);
		if (first_free > allocation->word)
			first_free = (short)allocation->word;
		if (available <= 0)
			cache->insert_page(this);
		allocated--;
		available++;
		if (allocated <= 0)
		{
			if (cache->parent != k_no_parent)
				cache->new_pages->delete_page(this);
			else
				cache->delete_empty_pages(cache->heap->free_pages_kept);
		}
		return true;
	}
	return false;
}

// Forgets all allocations but those that smaller caches use as pages. A page that was full goes back into the list of its
// bucket if it has room now.
// @retail 0x32f210
void c_page::delete_all()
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
			dword split = (vector[i] >> 1) & vector[i] & k_split_bits;     // both bits are set
			dword kept = (split << 1) | split;
			vector[i] &= kept;
			if (kept != 0)
			{
				long found = 0;
				for (; kept != 0; kept >>= 2)
					found += kept & 1;                  // one for each pair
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
		cache->insert_page(this);
}

// Finds the page of an address, and, if `allocation` is given, where in it. With `recursive` it goes on into the page of a
// smaller cache if the allocation is one. Returns 0 if that page is not in the table.
// @retail 0x32f2c0
c_page *c_page::find_allocation(void *wanted, s_allocation *allocation, c_find *find, bool recursive)
{
	if (cache->children > 0 || allocation != 0)
	{
		bool exact;
		long index = cache->index_of((byte *)wanted - address, &exact);
		long word = index / k_allocations_in_word;
		long shift = (k_allocations_in_word - 1 - (index - word * k_allocations_in_word)) * 2;
		dword allocated_mask = 2 << shift;
		dword split_mask = 1 << shift;
		if (recursive && (vector[word] & allocated_mask) && (vector[word] & split_mask))
		{
			c_page *child = cache->find_smaller_page(wanted, find);
			return child != 0 ? child->find_allocation(wanted, allocation, find, recursive) : 0;
		}
		if (allocation != 0)
		{
			allocation->address = wanted;
			allocation->cache = cache;
			allocation->exact = exact;
			allocation->page = this;
			allocation->split_mask = split_mask;
			allocation->vector = &vector[word];
			allocation->index = index;
			allocation->allocated_mask = allocated_mask;
			allocation->word = word;
			allocation->shift = shift;
		}
	}
	return this;
}

// Makes allocations until `actual`, which goes on from its old value, reaches `requested`, or the page is full. Fills the array
// from its end. True if there are enough.
// @retail 0x32f3b0
bool c_page::multiple_new(long *actual, void **addresses, long requested)
{
	if (available > 0 && *actual < requested)
	{
		short words = cache->vector_size;
		for (; first_free < words; first_free++)
		{
			long word = first_free;
			long base = word * k_allocations_in_word;
			dword &bits = vector[word];
			dword mask = k_first_allocated_bit;
			long bit = 0;
			while ((bits & k_allocated_bits) != k_allocated_bits)
			{
				for (; vector[word] & mask; mask >>= 2)
					bit++;
				if (bit < k_allocations_in_word)
				{
					long index = base + bit;
					if (index >= cache->allocations)
						break;
					allocated++;
					available--;
					bits |= mask;
					if (available <= 0)
						cache->remove_page(this);
					addresses[requested - *actual - 1] = cache->address_of(address, index);
					if (++*actual >= requested)
						return true;
				}
				else
					report_failure("Bit vector is corrupt in MultipleNew", true);
			}
		}
	}
	return *actual >= requested ? true : false;
}

// Makes the first free allocation; `split` marks it as a page of a smaller cache. Returns 0 if the page is full.
// @retail 0x32f500
void *c_page::new_allocation(bool split)
{
	if (available > 0)
	{
		short words = cache->vector_size;
		for (; first_free < words; first_free++)
		{
			long word = first_free;
			dword &bits = vector[word];
			if ((bits & k_allocated_bits) != k_allocated_bits)
			{
				long bit = 0;
				dword mask = k_first_allocated_bit;
				for (; bits & mask; mask >>= 2)
					bit++;
				if (bit < k_allocations_in_word)
				{
					long index = word * k_allocations_in_word + bit;
					if (index < cache->allocations)
					{
						allocated++;
						available--;
						vector[word] |= (split ? mask >> 1 : 0) | mask;
						if (available <= 0)
							cache->remove_page(this);
						return cache->address_of(address, index);
					}
				}
				else
					report_failure("Bit vector is corrupt in New", true);
			}
		}
	}
	return 0;
}

// Steps to the next allocation, allocated or free, in the page that `allocation` names, then in the pages behind it.
// Allocations that are pages of smaller caches are left out, because these pages come by themselves. False at the end. Does not
// use `this`, which is 0 at the first step.
// @retail 0x32f5d0
bool c_page::next_allocation(s_allocation *allocation, c_find *find)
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
				long word = index / k_allocations_in_word;
				long shift = (k_allocations_in_word - 1 - (index - word * k_allocations_in_word)) * 2;
				allocation->address = found;
				allocation->cache = page->cache;
				allocation->exact = exact;
				allocation->page = page;
				allocation->allocated_mask = 2 << shift;
				allocation->split_mask = 1 << shift;
				allocation->vector = &page->vector[word];
				allocation->index = index;
				allocation->word = word;
				allocation->shift = shift;
				if (!(*allocation->vector & allocation->split_mask))
					return true;
			}
		}
		fresh = true;
	}
	while (allocation->cache->next_page(allocation, find));
	return false;
}

// What somebody remembers about the page is out of date now. The header can be used again.
// @symbol ??1c_page@@QAE@XZ 0x32f6e0
c_page::~c_page()
{
	version++;
}
