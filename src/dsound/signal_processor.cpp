// The memory of the two signal processors, which they see through page tables: begin with c_signal_processor::map_memory. effects.cpp
// and encoder.cpp load the programs that run on them.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Has no memory yet; `in_kind` is _signal_processor_encoder or _signal_processor_effects.
// @retail 0x383c2c
c_signal_processor::c_signal_processor(long in_kind) : end(0), kind(in_kind)
{
	memset(&scratch, 0, sizeof(scratch));
}

// Unlocks and frees the memory of allocate_scratch.
// @retail 0x383c46
void c_signal_processor::free_scratch()
{
	if (scratch.address && scratch.size)
	{
		MmLockUnlockBufferPages(scratch.address, scratch.size, k_unlock_pages);
		if (scratch.address)
		{
			sound_pool_free(scratch.address);
			scratch.address = 0;
		}
	}
}

// Fills the processor's page table with its memory and leaves the last `in_reserved` entries free, which map_blocks and
// allocate_scratch use.
// @retail 0x383c74
void c_signal_processor::map_memory(dword in_reserved)
{
	void *address;
	dword size;
	dword used;
	dword block = kind == _signal_processor_effects ? _shared_effects : _shared_encoder;
	memory = &g_shared_memory[block];
	page_table = &g_shared_memory[block + 1];
	end = (word)(page_table->size / sizeof(s_page_entry));
	reserved = in_reserved;
	s_page_entry *table = (s_page_entry *)page_table->address;
	size = memory->size;
	used = 0;
	address = memory->address;
	for (dword i = 0; i < end - in_reserved; i++)
	{
		table[i].address = physical_next_page(&address, &size, &used);
		table[i].control = 0;
	}
	if (kind)                     // _signal_processor_effects
	{
		APU(EFFECTS_PAGES_ADDRESS) = page_table->physical;
		APU(EFFECTS_PAGE_COUNT) = first_reserved();
	}
	else
	{
		APU(ENCODER_PAGES_ADDRESS) = page_table->physical;
		APU(ENCODER_PAGE_COUNT) = end;
	}
}

// Lets the effects processor see `count` more blocks, a page of each. `offset` gets where it sees the first one, in bytes. The
// caller must have reserved enough entries; this function does not check it.
// @retail 0x383d27
void c_signal_processor::map_blocks(const s_block *blocks, dword count, dword *offset)
{
	dword page = first_reserved();
	reserved -= count;
	s_page_entry *table = (s_page_entry *)g_shared_memory[_shared_effects_pages].address;
	for (dword i = 0; i < count; i++)
	{
		table[page + i].address = blocks[i].physical;
		table[page + i].control = 0;
	}
	APU(EFFECTS_PAGE_COUNT) = first_reserved();
	*offset = page << PAGE_SHIFT;
}

// Copies `size` bytes into the memory of the signal processor, to `offset` bytes from its start.
// @retail 0x383d79
void c_signal_processor::write(dword offset, const void *data, dword size)
{
	memcpy((byte *)memory->address + offset, data, size);
}

// Gives the effects `size` bytes of memory of their own, after the blocks of map_blocks. Memory that is large enough already
// stays. The processor only sees whole pages of it: a rest is left out. Fails if there are too few reserved entries, or if there
// is no memory. In the second case, as in the original, the address of the old memory is lost and the new size is noted all the
// same: a second call with this size does nothing and returns 0, though there is no memory.
// @retail 0x383da1
HRESULT c_signal_processor::allocate_scratch(dword size)
{
	dword page = first_reserved();
	s_page_entry *table = (s_page_entry *)g_shared_memory[_shared_effects_pages].address;
	dword pages = size >> PAGE_SHIFT;
	if (pages > reserved)
		goto no_memory;
	if (scratch.size < size)
	{
		s_shared_memory old;
		old = scratch;
		scratch.size = size;
		scratch.address = sound_pool_allocate(k_data_tag, size, 1);
		if (!scratch.address)
			goto no_memory;
		MmLockUnlockBufferPages(scratch.address, size, k_lock_pages);
		for (dword i = 0; i < pages; i++)
		{
			table[page + i].address = MmGetPhysicalAddress((byte *)scratch.address + i * PAGE_SIZE);
			table[page + i].control = 0;
		}
		APU(EFFECTS_PAGE_COUNT) = first_reserved() + pages;
		if (old.size)
		{
			MmLockUnlockBufferPages(old.address, old.size, k_unlock_pages);
			if (old.address)
				sound_pool_free(old.address);
		}
	}
	return 0;
no_memory:
	return E_OUTOFMEMORY;
}
