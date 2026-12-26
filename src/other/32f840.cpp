// Heap library: a bucket: the pages of one allocation size, sorted by address, and the arithmetic between addresses and
// allocation numbers, one version for each kind of size.
// @flags /O2 /GX
#include "other_lib.h"

// allocations that do not fill their chunk
__forceinline void c_bucket::use_chunks()
{
	if (get_shift_32edd0(chunk_size, &chunk_shift))
	{
		get_address = &c_bucket::get_chunk_address_shift_32f860;
		get_index = &c_bucket::get_chunk_index_shift_32f900;
	}
	else
	{
		get_address = &c_bucket::get_chunk_address_multiply_32f890;
		get_index = &c_bucket::get_chunk_index_divide_32f950;
	}
}

c_bucket::c_bucket(long allocation, long chunk, long page)
{
	if (allocation > 0 && chunk >= allocation && chunk <= page && is_power_of_two_32ee00(page))
	{
		allocation_size = allocation;
		chunk_size = chunk;
		page_size = page;
		active_pages = 0;
		allocation_shift = 0;
		chunk_shift = 0;
		if (get_shift_32edd0(allocation, &allocation_shift))
		{
			if (chunk_size == page_size || chunk_size % allocation_size == 0)
			{
				get_address = &c_bucket::get_address_shift_32f840;
				get_index = &c_bucket::get_index_shift_32f8c0;
			}
			else
				use_chunks();
		}
		else
		{
			if (chunk_size == page_size || chunk_size % allocation_size == 0)
			{
				get_address = &c_bucket::get_address_multiply_32f850;
				get_index = &c_bucket::get_index_divide_32f8e0;
			}
			else
				use_chunks();
		}
		chunk_allocations = (short)(chunk_size / allocation_size);
		allocations = (short)(page_size / chunk_size * chunk_allocations);
		vector_size = (short)((allocations - 1) / 16 + 1);
		size_key = -1;
	}
	else
		report_failure_32ae60("Configuration in constructor for BUCKET", true);
}

void *c_bucket::get_address_shift_32f840(byte *address, long index)
{
	return address + (index << allocation_shift);
}

void *c_bucket::get_address_multiply_32f850(byte *address, long index)
{
	return address + index * allocation_size;
}

void *c_bucket::get_chunk_address_shift_32f860(byte *address, long index)
{
	long chunk = index / chunk_allocations;
	long rest = index - chunk * chunk_allocations;
	return address + (chunk << chunk_shift) + rest * allocation_size;
}

void *c_bucket::get_chunk_address_multiply_32f890(byte *address, long index)
{
	long chunk = index / chunk_allocations;
	long rest = index - chunk * chunk_allocations;
	return address + chunk * chunk_size + rest * allocation_size;
}

long c_bucket::get_index_shift_32f8c0(long offset, bool *exact)
{
	long index = offset >> allocation_shift;
	*exact = offset == index << allocation_shift;
	return index;
}

long c_bucket::get_index_divide_32f8e0(long offset, bool *exact)
{
	long index = offset / allocation_size;
	*exact = offset == index * allocation_size;
	return index;
}

long c_bucket::get_chunk_index_shift_32f900(long offset, bool *exact)
{
	long chunk = offset >> chunk_shift;
	long chunk_offset = chunk << chunk_shift;
	long index = (offset - chunk_offset) / allocation_size;
	long result = chunk * chunk_allocations + index;
	*exact = offset == chunk_offset + index * allocation_size;
	return result;
}

long c_bucket::get_chunk_index_divide_32f950(long offset, bool *exact)
{
	long chunk = offset / chunk_size;
	long chunk_offset = chunk * chunk_size;
	long index = (offset - chunk_offset) / allocation_size;
	long result = chunk * chunk_allocations + index;
	*exact = offset == chunk_offset + index * allocation_size;
	return result;
}

bool c_bucket::delete_allocation_32f9a0(void *address, c_page *page, long version)
{
	s_allocation allocation;
	if (page->version == version && page->find_page_32f2c0(address, &allocation, private_find, false) != 0
		&& page->delete_allocation_32f180(&allocation))
		return true;
	return false;
}

void c_bucket::remove_page_32f9f0(c_page *page)
{
	if (--active_pages >= 0)
	{
		page->bucket_link.remove_32ee80(&pages);
		if (first_page() != 0)
			first_page_end = first_page()->address + page_size - 1;
		else
			first_page_end = (byte *)-1;
	}
	else
		report_failure_32ae60("Active page count in DeleteFromBucketList", true);
}

void c_bucket::insert_page_32fa40(c_page *page)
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
					other->bucket_link.insert_before_32ef00(&pages, &page->bucket_link);
					break;
				}
		}
		else
			last->bucket_link.insert_after_32ef50(&pages, &page->bucket_link);
	}
	else
		page->bucket_link.insert_32eed0(&pages);
	first_page_end = first_page()->address + page_size - 1;
}

bool c_bucket::multiple_delete_32fab0(s_deleted *deleted, long *actual, long count)
{
	*actual = 0;
	for (long i = 0; i < count; i++)
	{
		void *address = deleted[i].address;
		c_page *page = deleted[i].page;
		s_allocation allocation;
		if (deleted[i].version == page->version && page->find_page_32f2c0(address, &allocation, private_find, false) != 0
			&& page->delete_allocation_32f180(&allocation))
			++*actual;
	}
	return *actual == count ? true : false;
}

// the pages fill the array from its end; what a failure leaves is moved to the front
bool c_bucket::multiple_new_32fb30(long *actual, void **addresses, long requested)
{
	*actual = 0;
	do
	{
		c_page *next;
		for (c_page *page = first_page(); page != 0; page = next)
		{
			next = page->next();
			if ((page->size == -1 || page->size == page_size) && page->multiple_new_32f3b0(actual, addresses, requested))
				return true;
		}
	}
	while (new_pages->create_page_32b4c0((c_cache *)this, -1) != 0);

	if (*actual < requested)
	{
		if (*actual > 0)
		{
			long unused = requested - *actual;
			for (long i = 0; i < *actual; i++)
				addresses[i] = addresses[unused + i];
		}
		else
			return false;
	}
	return true;
}

void *c_bucket::new_allocation_32fbd0(bool divided, long size)
{
	do
	{
		for (c_page *page = first_page(); page != 0; page = page->next())
			if (page->size == -1 || page->size == (size == -1 ? page_size : size))
				return page->new_allocation_32f500(divided);
	}
	while (new_pages->create_page_32b4c0((c_cache *)this, size) != 0);
	return 0;
}

void c_bucket::release_space_32fc30(long maximum_pages)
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
				new_pages->delete_page_32b2c0(page);
			}
		}
	}
}

void c_bucket::update_32fc70(c_heap *new_heap, c_new_pages *pages, c_cache *new_parent, c_find *new_private, c_find *new_public)
{
	short key = pages->find_group_32b400(allocations);
	if (key != -1)
	{
		size_key = key;
		connect_32f7c0(new_heap, pages, new_parent, new_private, new_public);
	}
	else
		report_failure_32ae60("Bucket can't get a size key in UpdateBucket", true);
}

c_bucket::~c_bucket()
{
}
