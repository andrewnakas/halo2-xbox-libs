// Heap library: a page of allocations of one length. Its bit vector has a pair of bits for each allocation: allocated, and
// split, which says that a smaller cache uses the allocation as one of its own pages. Begin with c_page::new_allocation and
// find_allocation. The locks are the business of the callers.
// @flags /O2 /GX
#include "other_lib.h"

// Starts a page with empty links for its bucket, header group and local page table.
// @symbol ??0c_find_link@@QAE@XZ 0x32f010
c_find_link::c_find_link()
{
}

// Clears a page's local table, header group and bucket links without removing it from their lists.
// @symbol ??1c_find_link@@QAE@XZ 0x32f070
c_find_link::~c_find_link()
{
}

// Fills in the header of a new page, in which nothing is allocated. page_size is k_usual_page, or the bytes of the page if it
// has an area of its own.
// @symbol ??0c_page@@QAE@PAXPAUc_cache@@J1J@Z 0x32f0d0
c_page::c_page(void *page_address, c_cache *page_cache, long page_size, c_cache *page_parent, long page_version)
{
	short elements = page_cache->allocations;
	short words = page_cache->vector_words;
	address = (byte *)page_address;
	size = page_size;
	version = page_version;
	allocated = 0;
	available = elements;
	first_free_word = 0;
	cache = page_cache;
	parent = page_parent;
	for (long i = 0; i < words; i++)
		vector[i] = 0;
}

// Returns the length of an allocation in this page, in bytes. A page that is an area is a single allocation.
// @retail 0x32f160
long c_page::get_allocation_size()
{
	return parent == k_no_parent ? size : cache->allocation_size;
}

// Marks an allocation as free. False if it is free already, or if the address does not count as its start (`exact`, see locate). If the
// page was full it goes back into the list of its bucket. If it is empty now it is deleted; in the top cache empty pages may stay, as
// long as no more than c_heap::free_pages_kept pages have room.
// @retail 0x32f180
bool c_page::delete_allocation(s_allocation *allocation)
{
	if (allocation->is_allocated() && allocation->exact)
	{
		*allocation->bits &= ~(allocation->allocated_mask | allocation->split_mask);
		if (first_free_word > allocation->word_index)
			first_free_word = (short)allocation->word_index;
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

// Frees all allocations but those that smaller caches use as pages. If the page was full and has room now, it goes back into
// the list of its bucket.
// @retail 0x32f210
void c_page::delete_all()
{
	bool full = available <= 0;
	allocated = 0;
	available = cache->allocations;
	first_free_word = 0;
	if (cache->children > 0)
	{
		long count = cache->vector_words;
		for (long i = 0; i < count; i++)
		{
			dword split = (vector[i] >> 1) & vector[i] & k_split_bits;     // the pairs in which both bits are set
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
		long words = cache->vector_words;
		for (long i = 0; i < words; i++)
			vector[i] = 0;
	}
	if (full && available > 0)
		cache->insert_page(this);
}

// Finds the allocation in which an address of this page lies. Returns its number and says whether it begins at the address,
// which word of the bit vector has its pair of bits, and at which position in the word the pair is. The first byte of a gap between two
// chunks counts as the beginning of an allocation, too: see c_bucket::chunk_index_by_shift.
__forceinline long c_page::locate(void *place, bool *exact, long *word_index, long *shift)
{
	long index = cache->index_of((byte *)place - address, exact);
	*word_index = index / k_allocations_in_word;
	*shift = (k_allocations_in_word - 1 - (index - *word_index * k_allocations_in_word)) * 2;
	return index;
}

// Finds the page of an address, and fills in `allocation`, if it is given, with what is known about the address there. `find`
// is the page table. With `recursive` the search goes on in the page of a smaller cache if the allocation is one. Returns the
// page, or 0 if that smaller page is not in the table.
// @retail 0x32f2c0
c_page *c_page::find_allocation(void *wanted, s_allocation *allocation, c_find *find, bool recursive)
{
	if (cache->children > 0 || allocation != 0)     // else there is no smaller page, and more was not asked for
	{
		bool exact;
		long word_index, shift;
		long index = locate(wanted, &exact, &word_index, &shift);
		dword allocated_mask = 2 << shift;
		dword split_mask = 1 << shift;
		if (recursive && (vector[word_index] & allocated_mask) && (vector[word_index] & split_mask))
		{
			c_page *child = cache->find_child_page(wanted, find);
			return child != 0 ? child->find_allocation(wanted, allocation, find, recursive) : 0;
		}
		if (allocation != 0)
		{
			allocation->address = wanted;
			allocation->cache = cache;
			allocation->exact = exact;
			allocation->page = this;
			allocation->split_mask = split_mask;
			allocation->bits = &vector[word_index];
			allocation->index = index;
			allocation->allocated_mask = allocated_mask;
			allocation->word_index = word_index;
			allocation->shift = shift;
		}
	}
	return this;
}

// Moves `mask`, the higher bit of a pair, and `pair`, its number, on to the next pair in the word that is free. `pair` becomes
// k_allocations_in_word if there is none.
__forceinline void find_free_pair(const dword &word, dword &mask, long &pair)
{
	for (; word & mask; mask >>= 2)
		pair++;
}

// Marks a free allocation of a page as allocated, and with `split` as a page of a smaller cache. `mask` is the higher bit of its pair in
// `word`. A page that is full now leaves the list of its bucket.
__forceinline void mark_allocated(c_page *page, dword &word, dword mask, bool split)
{
	page->allocated++;
	page->available--;
	word |= (split ? mask >> 1 : 0) | mask;
	if (page->available <= 0)
		page->cache->remove_page(page);
}

// Makes allocations until there are `requested` or the page is full. *actual counts them; it goes on from its old value,
// because the page before this one may have given some already. The array is filled from its end. True if there are enough.
// @retail 0x32f3b0
bool c_page::multiple_new(long *actual, void **addresses, long requested)
{
	if (available > 0 && *actual < requested)
	{
		short words = cache->vector_words;
		for (; first_free_word < words; first_free_word++)
		{
			long word_index = first_free_word;
			long base = word_index * k_allocations_in_word;
			dword &bits = vector[word_index];
			dword mask = k_first_allocated_bit;
			long pair = 0;
			while ((bits & k_allocated_bits) != k_allocated_bits)
			{
				find_free_pair(vector[word_index], mask, pair);
				if (pair < k_allocations_in_word)
				{
					long index = base + pair;
					if (index >= cache->allocations)
						break;                  // the last word may have more pairs than there are allocations
					mark_allocated(this, bits, mask, false);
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

// Makes the first free allocation of the page and returns its address, or 0 if the page is full. `split` marks it as a page of
// a smaller cache.
// @retail 0x32f500
void *c_page::new_allocation(bool split)
{
	if (available > 0)
	{
		short words = cache->vector_words;
		for (; first_free_word < words; first_free_word++)
		{
			long word_index = first_free_word;
			dword &bits = vector[word_index];
			if ((bits & k_allocated_bits) != k_allocated_bits)
			{
				long pair = 0;
				dword mask = k_first_allocated_bit;
				find_free_pair(bits, mask, pair);
				if (pair < k_allocations_in_word)
				{
					long index = word_index * k_allocations_in_word + pair;
					if (index < cache->allocations)         // the last word may have more pairs than there are allocations
					{
						mark_allocated(this, vector[word_index], mask, split);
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

// Fills in `allocation` with what is known about an address in this page. find_allocation does it by itself, because it needs
// the two masks before.
__forceinline void c_page::describe(void *found, s_allocation *allocation)
{
	bool exact;
	long word_index, shift;
	long index = locate(found, &exact, &word_index, &shift);
	allocation->address = found;
	allocation->cache = cache;
	allocation->exact = exact;
	allocation->page = this;
	allocation->allocated_mask = 2 << shift;
	allocation->split_mask = 1 << shift;
	allocation->bits = &vector[word_index];
	allocation->index = index;
	allocation->word_index = word_index;
	allocation->shift = shift;
}

// Steps to the next allocation, allocated or free, in the page that `allocation` names, then in the pages after it.
// Allocations that are pages of smaller caches are left out, because these pages come by themselves. For the first step the
// caller sets allocation->address to 0 and allocation->cache to a cache of the heap. False at the end. Does not use `this`,
// which is 0 at the first step.
// @retail 0x32f5d0
bool c_page::next_allocation(s_allocation *allocation, c_find *find)
{
	bool new_page = false;          // next_page has stepped to the first allocation of a page: look at that one, too
	do
	{
		if (allocation->address != 0)
		{
			c_page *page = allocation->page;
			long count = allocation->cache->allocations;
			long start = allocation->index;
			for (long i = new_page ? 0 : 1; start + i < count; i++)
			{
				allocation->address = page->cache->address_of(page->address, start + i);
				page->describe(allocation->address, allocation);
				if (!allocation->is_split())
					return true;
			}
		}
		new_page = true;
	}
	while (allocation->cache->next_page(allocation, find));
	return false;
}

// Counts the version up to an odd number: who has remembered the page can see that it is gone. The header can be used again.
// @symbol ??1c_page@@QAE@XZ 0x32f6e0
c_page::~c_page()
{
	version++;
}
