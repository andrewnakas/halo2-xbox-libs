// Heap library: the buckets. A bucket holds the pages of one length of allocations that have room, sorted by address. Begin
// with new_from_page and delete_from_page. In front is the arithmetic between the number of an allocation in its page and
// its address, one version for each kind of size; the constructor chooses. The locks are the business of c_cache.
// @flags /O2 /GX
#include "other_lib.h"

// Whether the allocations of a page are one after the other: the page is a single chunk, or no chunk has a rest that is too
// short for an allocation. A macro, because an inline function changes the code of the constructor.
#define HAS_NO_GAPS() (chunk_size == page_size || chunk_size % allocation_size == 0)

// Chooses the arithmetic for pages with gaps between their chunks.
__forceinline void c_bucket::use_chunks()
{
	if (get_shift(chunk_size, &chunk_shift))
	{
		get_address = &c_bucket::chunk_address_by_shift;
		get_index = &c_bucket::chunk_index_by_shift;
	}
	else
	{
		get_address = &c_bucket::chunk_address_by_multiplication;
		get_index = &c_bucket::chunk_index_by_division;
	}
}

// Makes an empty bucket: counts how many allocations a chunk and a page have, and chooses the arithmetic. The three lengths are
// in bytes. Each has to fit into the next one, and the page must be a power of two, otherwise that is reported.
// @symbol ??0c_bucket@@QAE@JJJ@Z 0x32fd20
c_bucket::c_bucket(long allocation, long chunk, long page)
{
	if (allocation > 0 && chunk >= allocation && chunk <= page && is_power_of_two(page))
	{
		allocation_size = allocation;
		chunk_size = chunk;
		page_size = page;
		active_pages = 0;
		allocation_shift = 0;
		chunk_shift = 0;
		if (get_shift(allocation, &allocation_shift))
		{
			if (HAS_NO_GAPS())
			{
				get_address = &c_bucket::address_by_shift;
				get_index = &c_bucket::index_by_shift;
			}
			else
				use_chunks();
		}
		else
		{
			if (HAS_NO_GAPS())
			{
				get_address = &c_bucket::address_by_multiplication;
				get_index = &c_bucket::index_by_division;
			}
			else
				use_chunks();
		}
		chunk_allocations = (short)(chunk_size / allocation_size);
		allocations = (short)(page_size / chunk_size * chunk_allocations);
		vector_words = (short)((allocations - 1) / k_allocations_in_word + 1);
		size_key = k_no_size_key;
	}
	else
		report_failure("Configuration in constructor for BUCKET", true);
}

// ---- from the number of an allocation to its address, and back; `address` is that of the page

// Returns the address of allocation number `index`, for allocations without gaps whose length is a power of two.
// @retail 0x32f840
void *c_bucket::address_by_shift(byte *address, long index)
{
	return address + (index << allocation_shift);
}

// Returns the address of allocation number `index`, for allocations without gaps of any other length.
// @retail 0x32f850
void *c_bucket::address_by_multiplication(byte *address, long index)
{
	return address + index * allocation_size;
}

// Returns the address of allocation number `index`, for chunks whose length is a power of two.
// @retail 0x32f860
void *c_bucket::chunk_address_by_shift(byte *address, long index)
{
	long chunk = index / chunk_allocations;
	long number = index - chunk * chunk_allocations;                // in the chunk
	return address + (chunk << chunk_shift) + number * allocation_size;
}

// Returns the address of allocation number `index`, for chunks of any other length.
// @retail 0x32f890
void *c_bucket::chunk_address_by_multiplication(byte *address, long index)
{
	long chunk = index / chunk_allocations;
	long number = index - chunk * chunk_allocations;                // in the chunk
	return address + chunk * chunk_size + number * allocation_size;
}

// Returns the number of the allocation at an offset in the page, and in `exact` whether the offset is its start; for
// allocations without gaps whose length is a power of two.
// @retail 0x32f8c0
long c_bucket::index_by_shift(long offset, bool *exact)
{
	long index = offset >> allocation_shift;
	*exact = offset == index << allocation_shift;
	return index;
}

// Returns the number of the allocation at an offset in the page, and in `exact` whether the offset is its start; for
// allocations without gaps of any other length.
// @retail 0x32f8e0
long c_bucket::index_by_division(long offset, bool *exact)
{
	long index = offset / allocation_size;
	*exact = offset == index * allocation_size;
	return index;
}

// Returns the number of the allocation at an offset in the page, and in `exact` whether the offset is its start; for chunks whose
// length is a power of two. As in the original the first byte of the gap after a chunk counts as the start of the first
// allocation in the next chunk, so that freeing this address frees that allocation: 60, for allocations of 12 bytes in chunks of
// 64, as the game's heap has them, although that allocation begins at 64. After the last chunk it is the number after the last
// allocation, which is never allocated.
// @retail 0x32f900
long c_bucket::chunk_index_by_shift(long offset, bool *exact)
{
	long chunk = offset >> chunk_shift;
	long chunk_offset = chunk << chunk_shift;
	long number = (offset - chunk_offset) / allocation_size;        // in the chunk
	long index = chunk * chunk_allocations + number;
	*exact = offset == chunk_offset + number * allocation_size;
	return index;
}

// Returns the number of the allocation at an offset in the page, and in `exact` whether the offset is its start; for chunks of
// any other length. A gap after a chunk counts as in chunk_index_by_shift.
// @retail 0x32f950
long c_bucket::chunk_index_by_division(long offset, bool *exact)
{
	long chunk = offset / chunk_size;
	long chunk_offset = chunk * chunk_size;
	long number = (offset - chunk_offset) / allocation_size;        // in the chunk
	long index = chunk * chunk_allocations + number;
	*exact = offset == chunk_offset + number * allocation_size;
	return index;
}

// ---- the pages

// Frees an allocation in its page. False if the page has gone since `version` was read, if the allocation is free already, or if
// none begins at the address. The first byte of a gap counts as such a beginning, see chunk_index_by_shift.
// @retail 0x32f9a0
bool c_bucket::delete_from_page(void *address, c_page *page, long version)
{
	s_allocation allocation;
	if (page->version == version && page->find_allocation(address, &allocation, own_find, false) != 0
		&& page->delete_allocation(&allocation))
		return true;
	return false;
}

// Takes a page out of the list of pages with room. If the count says that there is none, that is reported.
// @retail 0x32f9f0
void c_bucket::remove_page(c_page *page)
{
	if (--active_pages >= 0)
	{
		page->bucket_link.remove(&pages);
		if (first_page() != 0)
			first_page_last_byte = first_page()->address + page_size - 1;
		else
			first_page_last_byte = k_highest_address;
	}
	else
		report_failure("Active page count in DeleteFromBucketList", true);
}

// Puts a page into the list of pages with room, where its address belongs.
// @retail 0x32fa40
void c_bucket::insert_page(c_page *page)
{
	active_pages++;
	if (first_page() != 0)
	{
		byte *address = page->address;
		c_page *last = last_page();
		if (address < last->address)
		{
			for (c_page *other = first_page(); other != 0; other = other->next())
				if (address < other->address)
				{
					other->bucket_link.insert_before(&pages, &page->bucket_link);
					break;
				}
		}
		else
			last->bucket_link.insert_after(&pages, &page->bucket_link);
	}
	else
		page->bucket_link.insert_first(&pages);
	first_page_last_byte = first_page()->address + page_size - 1;
}

// Frees `count` allocations in their pages. *actual gets how many could be freed. True if all.
// @retail 0x32fab0
bool c_bucket::multiple_delete(s_deleted *deleted, long *actual, long count)
{
	*actual = 0;
	for (long i = 0; i < count; i++)
	{
		void *address = deleted[i].address;
		c_page *page = deleted[i].page;
		s_allocation allocation;
		if (deleted[i].version == page->version && page->find_allocation(address, &allocation, own_find, false) != 0
			&& page->delete_allocation(&allocation))
			++*actual;
	}
	return *actual == count ? true : false;
}

// Makes `requested` allocations in the pages with room, and makes new pages when these are full. *actual gets how many there
// are; they are at the beginning of `addresses`. If the memory ends before that, there are fewer, and the result is still true;
// it is false only if there is not even one.
// @retail 0x32fb30
bool c_bucket::multiple_new_from_pages(long *actual, void **addresses, long requested)
{
	*actual = 0;
	do
	{
		c_page *next;
		for (c_page *page = first_page(); page != 0; page = next)
		{
			next = page->next();            // a page that becomes full leaves the list
			if ((page->size == k_usual_page || page->size == page_size) && page->multiple_new(actual, addresses, requested))
				return true;
		}
	}
	while (new_pages->create_page((c_cache *)this, k_usual_page) != 0);

	if (*actual < requested)
	{
		if (*actual > 0)
		{
			// the pages fill the array from its end; move what there is to the front
			long unused = requested - *actual;
			for (long i = 0; i < *actual; i++)
				addresses[i] = addresses[unused + i];
		}
		else
			return false;
	}
	return true;
}

// Makes an allocation in the first page with room, or in a new one, and returns its address, or 0 if there is no memory. `size`
// is k_usual_page, or the bytes of an external allocation, which needs a page of exactly this length. `split` marks the
// allocation as a page of a smaller cache.
// @retail 0x32fbd0
void *c_bucket::new_from_page(bool split, long size)
{
	do
	{
		// every page fits, except in the external cache, where each has a length of its own
		for (c_page *page = first_page(); page != 0; page = page->next())
			if (page->size == k_usual_page || page->size == (size == k_usual_page ? page_size : size))
				return page->new_allocation(split);
	}
	while (new_pages->create_page((c_cache *)this, size) != 0);
	return 0;
}

// Deletes empty pages, the highest first, until no more than maximum_pages with room are left, or no empty ones.
// @retail 0x32fc30
void c_bucket::delete_empty_pages(long maximum_pages)
{
	if (active_pages > maximum_pages)
	{
		long count = active_pages;
		c_page *previous;
		for (c_page *page = last_page(); count > maximum_pages && page != 0; page = previous)
		{
			previous = page->previous();
			if (page->allocated <= 0)
			{
				count--;
				new_pages->delete_page(page);
			}
		}
	}
}

// Tells the bucket what it belongs to, and finds the group of page headers whose bit vector is long enough. If a page has too
// many allocations for all groups, that is reported.
// @retail 0x32fc70
void c_bucket::connect_bucket(c_heap *new_heap, c_new_pages *pages, c_cache *new_parent, c_find *new_own_find, c_find *new_shared_find)
{
	short key = pages->find_group(allocations);
	if (key != k_no_size_key)
	{
		size_key = key;
		set_connections(new_heap, pages, new_parent, new_own_find, new_shared_find);
	}
	else
		report_failure("Bucket can't get a size key in UpdateBucket", true);
}

// Has nothing to do; c_new_pages has deleted the pages.
// @symbol ??1c_bucket@@QAE@XZ 0x32fcd0
c_bucket::~c_bucket()
{
}
