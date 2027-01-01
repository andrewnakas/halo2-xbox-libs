// Online library: cache files on the disk: places in the file, blocks with signatures, marks, the table of keys and the latest entry.
// xonline_cache.h describes such a file. These functions do one thing each and are called by the tasks in cache_tasks.cpp; begin
// there. The find_..._place functions set c_cache::range, on which the functions after them work.
// @flags /O1 /Oi
#include "xonline_cache.h"
#include <xboxkrnl/xboxkrnl.h>
#include "cache_range.cpp"

// Tags of memory
#define k_tag_blocks 0x13

// Returns the size rounded up to the content of whole blocks: a record with data starts on a block of its own.
__forceinline dword whole_blocks(dword size)
{
	if (size % k_content != 0)
		size = (size / k_content + 1) * k_content;
	return size;
}

// Returns how many bytes the data of a record of this kind takes: with its two marks, in whole blocks.
__forceinline dword contents_size(dword kind)
{
	return whole_blocks(g_online_cache_kinds[kind].data_size + 2);
}

// Returns the size of an entry of the table: mark, age and key.
__forceinline dword key_entry_size(dword kind)
{
	return g_online_cache_kinds[kind].key_size + k_key_at;
}

// The size of the entry that is kept as the latest: two marks, the number of the entry, key and data.
#define LATEST_SIZE(kind) (g_online_cache_kinds[kind].key_size + g_online_cache_kinds[kind].data_size + k_latest_extra)

// Sets the function that compares keys. Returns E_FAIL if a task uses the file.
// @retail 0x3bec86
HRESULT c_client::cache_set_compare(c_cache *cache, long (__stdcall *compare)(const void *, const void *))
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
		cache->compare = compare;
	return result;
}

// Returns the task that opened the file; it may be used again for the next operation.
// @retail 0x3beca2
c_cache_task *c_client::cache_get_open_task(c_cache *cache)
{
	return cache->open_task;
}

// Returns the result of the transfer, but E_FAIL if it is good but has not moved `size` bytes.
// @retail 0x3bede1
HRESULT c_cache_task::check_size(dword size)
{
	dword done = 0;
	HRESULT result = client->file_transfer_get_result(transfer, &done, 0);
	if (SUCCEEDED(result) && done != size)
		result = E_FAIL;
	return result;
}

// Lets others use the file, because the task is done.
// @retail 0x3bee0f
void c_cache_task::release_cache()
{
	transfer = 0;
	if (cache != 0)
		cache->busy = 0;
}

// Waits for the transfer that still runs, then lets others use the file.
// @retail 0x3bee1f
void c_cache_task::wait_for_end()
{
	if (cache != 0 && cache->busy != 0)
	{
		s_transfer *wait = transfer;
		if (wait != 0)
		{
			if (state < k_state_reading || state > k_state_reading_rest)     // while a record is stored `transfer` is the task for a part
				wait = cache->task.transfer;
			if (wait != 0)
			{
				do
					result = client->task_continue(wait);
				while (result == 0);
			}
		}
		cache->busy = 0;
	}
}

// Closes the file and frees the cache.
// @retail 0x3bee68
void c_cache::close()
{
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	if (blocks != 0)
	{
		if (pooled != 0)
			client->heap_free(blocks);
		else
			client->memory_free(blocks, k_tag_blocks);
	}
	client->caches[kind] = 0;
	if (pooled != 0)
		client->heap_free(this);
	else
		client->memory_free(this, k_cache_tag);
}

// Sets the range to one of the latest entries, which hold key and data. Returns 0, and leaves the range, if this kind does not keep so many.
// @retail 0x3beed3
long c_cache::find_latest_place(dword index)
{
	if (index < head->latest)
	{
		range.set(LATEST_SIZE(kind) * index + sizeof(s_cache_head), LATEST_SIZE(kind), index);
		return 1;
	}
	return 0;
}

// Goes past all blocks that the first `left` bytes of a row of entries fill. Entries of `size` bytes do not go over the end of a block, so a
// few bytes there can be free. `start` is where the row begins and `room` what is left in that block; at the end they are the place of the
// last block and its room, and `left` the bytes of entries in it. (An inline function gives other code in lay_out.)
#define SKIP_FULL_BLOCKS(start, left, room, size) \
	while (left > room) \
	{ \
		start += room; \
		left -= room - room % size; \
		room = k_content; \
	}

// Sets the range to an entry of the table. Returns 0 if the table is not that long. An entry never goes over the end of a block.
// @retail 0x3bef50
long c_cache::find_key_place(dword index)
{
	if (index < head->entries)
	{
		dword size = key_entry_size(kind);
		dword start = table;
		dword left = size * index;
		dword room = k_content - start % k_content;
		SKIP_FULL_BLOCKS(start, left, room, size)
		if (room - left >= size)
			start += left;
		else
			start += room;
		range.set(start, size, index);
		return 1;
	}
	return 0;
}

// Sets the range to the data of the present entry, with its marks. Returns 0 if there is no present entry.
// @retail 0x3bf00a
long c_cache::find_data_place()
{
	if (entry < head->entries)
	{
		dword start = contents_size(kind) * entry + contents;
		range.set(start, contents_size(kind), entry);
		return 1;
	}
	return 0;
}

// Puts a signature with the key of the console after the content of each block, from the first to the last one; see is_signed.
// @retail 0x3bf0bb
void c_cache::sign_blocks(byte *data, dword first, dword last)
{
	for (dword i = first; i <= last; i++)
	{
		byte digest[k_digest_size];
		XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), data + i * k_block, k_content, 0, 0, digest);
		memcpy(data + i * k_block + k_content, digest, k_block - k_content);
	}
}

// Locates the cache index after the latest records and aligns the start of record data to a block boundary.
// @retail 0x3bf12b
void c_cache::lay_out()
{
	dword size = key_entry_size(kind);
	table = LATEST_SIZE(kind) * g_online_cache_kinds[kind].latest + sizeof(s_cache_head);
	dword room = k_content - table % k_content;
	if (room < size)
	{
		table += room;
		room = k_content;
	}
	contents = table;
	dword left = g_online_cache_kinds[kind].entries * size;
	SKIP_FULL_BLOCKS(contents, left, room, size)
	contents += room;
}

// Copies content out of blocks, past the signatures.
// @retail 0x3bf20a
void c_cache::copy_out(const byte *data, const c_range *place, dword size, void *out)
{
	dword room = k_content - place->first_offset;
	const byte *from = data + place->first_block * k_block + place->first_offset;
	while (room < size)
	{
		memmove(out, from, room);
		size -= room;
		out = (byte *)out + room;
		from += room + (k_block - k_content);
		room = k_content;
	}
	memmove(out, from, size);
}

// Copies content into blocks, past the signatures. Returns the source after the copied bytes.
// @retail 0x3bf263
const byte *c_cache::copy_in(const byte *from, const c_range *place, byte *data)
{
	dword size = place->size;
	dword room = k_content - place->first_offset;
	byte *to = data + place->first_block * k_block + place->first_offset;
	while (room < size)
	{
		memcpy(to, from, room);
		from += room;
		size -= room;
		to += room + (k_block - k_content);
		room = k_content;
	}
	memcpy(to, from, size);
	return from + size;
}


// Returns how many bytes a read of the data brings. Data of more than four blocks come in two reads: first as many whole blocks as fit into the
// memory of the caller, then with `rest` the others into the buffer. Shorter ones all go into the buffer.
// @retail 0x3bf2d9
dword c_cache::read_size(s_query *query, long rest)
{
	dword count;
	if (range.last_block - range.first_block >= k_buffer_blocks)
	{
		if (rest != 0)
			count = range.last_block - query->data_size / k_block - range.first_block + 1;
		else
			count = query->data_size / k_block;
	}
	else
		count = range.last_block - range.first_block + 1;
	return count * k_block;
}

// Takes the data that was read out of its blocks, into the memory of the caller. The marks in front and after must be the one of the
// table, else the data is not whole: then the result is E_FAIL, and query->found is 0.
// @retail 0x3bf31b
HRESULT c_cache::unpack_data(s_query *query)
{
	c_range place(range);
	byte *out = (byte *)query->data;
	HRESULT result = 0;
	byte first, last;
	if (range.last_block - range.first_block >= k_buffer_blocks)
	{
		// the first blocks are in the memory of the caller already, but with their signatures: moves their content together
		place.keep_blocks(query->data_size / k_block);
		copy_out(out, &place, 1, &first);
		place.skip_front(1);
		copy_out(out, &place, place.size, out);
		// the rest is in the buffer
		out += place.size;
		place = range;
		place.skip_blocks(query->data_size / k_block);
		copy_out(buffer, &place, (query->data_size + 1) % k_content + place.last_block * k_content, out);
		place.skip_front(place.size - 1);
		copy_out(buffer, &place, 1, &last);
	}
	else
	{
		place.last_block -= place.first_block;
		place.first_block = 0;
		copy_out(buffer, &place, 1, &first);
		place.skip_front(1);
		copy_out(buffer, &place, query->data_size, out);
		place.skip_front(place.size - 1);
		copy_out(buffer, &place, 1, &last);
	}
	if (last != first || first != mark)
	{
		query->found = 0;
		result = E_FAIL;
	}
	return result;
}

// Checks the signatures of the blocks that were read. As in the original the last block of each read is left out, so that data of only
// one block are not checked at all: that such a block is damaged can only be seen from its marks. Returns E_FAIL if one is wrong;
// query->found is then 0.
// @retail 0x3bf475
HRESULT c_cache::check_signatures(s_query *query, long rest)
{
	c_range place(range);
	byte *data = buffer;
	if (range.last_block - range.first_block >= k_buffer_blocks)
	{
		if (rest == 0)
		{
			place.keep_blocks(query->data_size / k_block);
			data = (byte *)query->data;
		}
		else
			place.skip_blocks(query->data_size / k_block);
	}
	else
	{
		place.last_block -= place.first_block;
		place.first_block = 0;
	}
	for (dword i = place.first_block; i < place.last_block; i++)
	{
		if (!is_signed(data, i))
		{
			query->found = 0;
			return E_FAIL;
		}
	}
	return 0;
}

// Puts a new mark in front of a record: the byte that stands there in `data` plus one, but never the one that means empty.
// @retail 0x3bf537
void c_cache::put_first_mark(byte *data, c_range *place)
{
	mark = data[place->first_block * k_block + place->first_offset] + 1;
	if (mark == k_empty)
		mark = k_empty + 1;
	data[place->first_block * k_block + place->first_offset] = mark;
	place->skip_front(1);
}

// Writes the record's closing marker and removes that byte from the remaining data range.
// @retail 0x3bf57d
void c_cache::put_last_mark(byte *data, c_range *place)
{
	data[place->last_block * k_block + place->last_offset] = mark;
	place->drop_back(1);
}

// Returns whether the key of an entry is the wanted one (not 0) or not: by the function of the caller, or by the first bytes.
// @retail 0x3bf5a5
long c_cache::is_key(const void *key, const void *entry_key)
{
	if (compare == 0)
	{
		int difference = memcmp(key, entry_key, g_online_cache_kinds[kind].compared);
		return difference == 0;
	}
	return compare(key, entry_key);
}

// Makes an empty head and table in memory.
// @retail 0x3bf94e
void c_cache::format()
{
	memset(blocks, 0, block_count * k_block);
	head->entries = g_online_cache_kinds[kind].entries;
	head->latest = g_online_cache_kinds[kind].latest;
	head->key_size = g_online_cache_kinds[kind].key_size;
	head->compared = g_online_cache_kinds[kind].compared;
	head->data_size = g_online_cache_kinds[kind].data_size;
	head->next_age = 1;
	dword i;
	for (i = 0; i < head->latest; i++)
	{
		find_latest_place(i);
		blocks[range.first_block * k_block + range.first_offset] = k_empty;
	}
	for (i = 0; i < head->entries; i++)
	{
		find_key_place(i);
		blocks[range.first_block * k_block + range.first_offset] = k_empty;
	}
}

// Opens or creates the file, and makes its folder if there is none. Returns 0 or the error of the system. If the file was there already the
// last error (GetLastError) becomes ERROR_ALREADY_EXISTS, by which c_cache_task::start_open knows it. As in the original the last error
// stays as it was for a new file: if it is ERROR_ALREADY_EXISTS from an earlier call, start_open takes the empty file for an old one and
// tries to read its head.
// @retail 0x3bfa36
HRESULT c_cache::open_file()
{
	HRESULT result = 0;
	NTSTATUS status;
	char path[k_cache_path_size];
	IO_STATUS_BLOCK io;
	HANDLE directory;
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	online_print(path, sizeof(path), k_cache_path_format, client->suffix(), kind);
	long again;
	do
	{
		again = 0;
		RtlInitAnsiString(&name, path);
		InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, 0, 0);
		status = NtCreateFile(&file, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE | FILE_READ_ATTRIBUTES, &attributes, &io, 0, FILE_ATTRIBUTE_NORMAL,
			FILE_SHARE_READ, FILE_OPEN_IF, FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_NO_INTERMEDIATE_BUFFERING);
		if (file == INVALID_HANDLE_VALUE)
		{
			if (status == STATUS_OBJECT_PATH_NOT_FOUND)
			{
				// the folder is missing: makes it, and tries once more
				char folder[k_cache_path_size];
				online_print(folder, sizeof(folder), k_cache_folder_format, client->suffix());
				RtlInitAnsiString(&name, folder);
				InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, 0, 0);
				status = NtCreateFile(&directory, SYNCHRONIZE | FILE_LIST_DIRECTORY, &attributes, &io, 0, FILE_ATTRIBUTE_NORMAL,
					FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_CREATE, FILE_OPEN_FOR_BACKUP_INTENT | FILE_SYNCHRONOUS_IO_NONALERT | FILE_DIRECTORY_FILE);
				if (status >= 0)
				{
					NtClose(directory);
					again = 1;
				}
				else
					result = HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
			}
			else
				result = HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
		}
		else if (io.Information == FILE_OPENED)
			SetLastError(ERROR_ALREADY_EXISTS);
	}
	while (again);
	return result;
}

// Returns the size of the whole file in blocks.
// @retail 0x3bfba2
dword c_cache::count_all_blocks()
{
	dword size = contents;
	if (g_online_cache_kinds[kind].data_size != 0)
		size += contents_size(kind) * g_online_cache_kinds[kind].entries;
	return count_blocks(size);
}

// Looks for a key in the entry that is kept as the latest. Its data is at hand at once: if query->data is not 0 it is copied there.
// With `copy_key` the whole key goes to query->key. If the key matches but the marks differ, the entry becomes empty.
// The query keeps any key or data already copied. Returns query->found.
// @retail 0x3bfcdd
long c_cache::find_latest(long copy_key, s_query *query)
{
	void *key = query->key;
	byte *latest = buffer;               // the entry, then its key
	query->found = 0;
	if (g_online_cache_kinds[kind].latest == 0)
		return 0;
	find_latest_place(0);
	if ((blocks + range.first_block * k_block)[range.first_offset] != k_empty)
	{
		copy_out(blocks, &range, key_entry_size(kind), latest);
		latest += k_key_at;
		query->found = is_key(key, latest);
		if (query->found != 0)
		{
			// takes it: the key, the first mark, the number of its entry in the table, the data, the last mark
			byte first, last;
			if (copy_key != 0)
				memcpy(query->key, latest, g_online_cache_kinds[kind].key_size);
			copy_out(blocks, &range, 1, &first);
			range.skip_front(1);
			copy_out(blocks, &range, sizeof(entry), &entry);
			query->pending = 1;
			range.skip_front(g_online_cache_kinds[kind].key_size + sizeof(entry));
			if (g_online_cache_kinds[kind].data_size > 0)
			{
				if (query->data != 0)
				{
					copy_out(blocks, &range, query->data_size, query->data);
					query->pending = 0;
				}
			}
			else
				query->pending = 0;
			range.skip_front(g_online_cache_kinds[kind].data_size);
			copy_out(blocks, &range, 1, &last);
			if (first != last)
			{
				query->found = 0;
				find_latest_place(0);
				blocks[range.first_block * k_block + range.first_offset] = k_empty;
			}
		}
	}
	is_latest = query->found;
	return query->found;
}

// Looks for a key in the table and returns query->found. The search starts at the first entry if `from_start` is 1, otherwise after
// the last find. On a match, `copy_key` asks for the whole key in query->key. A set query->pending means the data still need a read.
// On a miss, the first empty entry in the search wins. If all are in use, the search keeps the smallest age seen so far.
// An age at least as large as both that age and head->next_age takes its place and resets the age to beat to 0.
// `entry` and `range` identify the match or the chosen place. Both are zero if the search starts past the last entry.
// @retail 0x3bfe71
long c_cache::find_key(long copy_key, s_query *query, long from_start)
{
	dword oldest = 0xffffffff;
	long empty = 0;
	c_range best;
	void *key = query->key;
	query->found = 0;
	// where the search begins
	if (from_start == 1)
		entry = 0;
	else
		entry++;
	for (dword i = entry; i < g_online_cache_kinds[kind].entries && query->found == 0; i++)
	{
		find_key_place(i);
		// an empty entry: the first one is the best place
		if (blocks[range.first_block * k_block + range.first_offset] == k_empty)
		{
			if (empty == 0)
			{
				best = range;
				empty = 1;
			}
		}
		else
		{
			// an entry in use: the wanted one, or perhaps the oldest
			byte *here = buffer;
			copy_out(blocks, &range, key_entry_size(kind), here);
			byte *here_key = here + k_key_at;
			query->found = is_key(key, here_key);
			if (query->found != 0)
			{
				entry = range.index;
				if (copy_key != 0)
					memcpy(query->key, here_key, g_online_cache_kinds[kind].key_size);
				query->pending = g_online_cache_kinds[kind].data_size > 0;
			}
			else if (empty == 0)
			{
				dword age = *(dword *)(here + 1);
				if (oldest > age)
				{
					best = range;
					oldest = age;
				}
				else if (age >= head->next_age)      // treat this entry as a candidate for reuse
				{                                    // with 0 as the oldest no smaller age can replace it
					best = range;
					oldest = 0;
				}
			}
		}
	}
	// not found: the best place for a new entry
	if (query->found == 0)
	{
		range = best;
		entry = range.index;
	}
	return query->found;
}

// Starts to read the blocks of a piece into the buffer.
// @retail 0x3c002a
HRESULT c_cache::read_part(c_range *part, s_transfer *transfer)
{
	client->file_transfer_init(file, buffer, (part->last_block - part->first_block + 1) * k_block, at_position(part->first_block * k_block), event, transfer);
	return client->file_transfer_start(transfer, k_file_read);
}

// Puts the next piece of the data into the blocks at `out`, which are `place`. In front of the first piece (first_write) goes the mark; after
// the last one go zeros, and the same mark as the last byte of the range. A piece is the last one if `last` is set, as the only caller has it,
// and what is left of the range fits into `blocks` blocks. Returns the source after the copied bytes. As in the original the zeros are counted
// without the signatures between the blocks, so that up to 36 bytes in front of the last mark keep what the buffer has held before: this gets
// to the disk, but does not count as data.
// @retail 0x3c007a
const byte *c_cache::pack_data(const byte *data, c_range *place, dword blocks, long last, byte *out)
{
	long first = 0;
	if (first_write != 0)
	{
		put_first_mark(out, place);
		first_write = 0;
		first = 1;
	}
	if (last != 0 && range.last_block - range.first_block < blocks)
	{
		put_last_mark(out, place);
		if (first != 0)
		{
			memset(out + 1, 0, place->size);
			place->size = g_online_cache_kinds[kind].data_size % ((dword)k_buffer_blocks * k_content);
		}
		else
		{
			memset(out, 0, place->size);
			place->size = (g_online_cache_kinds[kind].data_size + 1) % ((dword)k_buffer_blocks * k_content);
		}
	}
	return copy_in(data, place, out);
}

// Writes mark, age and key into the table in memory.
// @retail 0x3c012b
void c_cache::enter_key(const void *key)
{
	find_key_place(entry);
	byte *to = blocks + range.first_block * k_block + range.first_offset;
	to[0] = mark;
	memcpy(to + k_key_at, key, g_online_cache_kinds[kind].key_size);
	dword age = head->next_age++;
	*(dword *)(to + 1) = age;
}

// Enters the key and starts to write its block of the table.
// @retail 0x3c018c
HRESULT c_cache::write_key(const void *key, s_transfer *transfer)
{
	enter_key(key);
	sign_blocks(blocks, range.first_block, range.last_block);
	client->file_transfer_init(file, blocks + range.first_block * k_block, k_block, at_position(range.first_block * k_block), event, transfer);
	return client->file_transfer_start(transfer, k_file_write);
}

// Starts to read the data of the entry that was found: into the memory of the caller if they are longer than the buffer (see read_size).
// Takes the mark that they must have from the table. Returns E_FAIL if the entry has another key by now.
// @retail 0x3c01f3
HRESULT c_cache::read_data(s_query *query, s_transfer *transfer)
{
	byte *data = buffer;
	find_key_place(entry);
	copy_out(blocks, &range, key_entry_size(kind), data);
	if (!is_key(query->key, data + k_key_at))
		return E_FAIL;
	mark = data[0];
	find_data_place();
	dword position = range.first_block * k_block;
	dword count = range.last_block - range.first_block;
	if (count >= k_buffer_blocks)
	{
		data = (byte *)query->data;
		count = query->data_size / k_block;
	}
	else
		count++;
	client->file_transfer_init(file, data, count * k_block, at_position(position), event, transfer);
	return client->file_transfer_start(transfer, k_file_read);
}

// Starts to read what did not fit into the memory of the caller into the buffer: as many bytes as read_size says for the rest.
// @retail 0x3c02af
HRESULT c_cache::read_rest(s_query *query, s_transfer *transfer)
{
	client->file_transfer_init(file, buffer, (range.last_block - range.first_block - query->data_size / k_block + 1) * k_block,
		at_position((range.first_block + query->data_size / k_block) * k_block), event, transfer);
	return client->file_transfer_start(transfer, k_file_read);
}

// Makes a record the latest one, in memory. Does nothing for kinds that keep none. `data` may be 0; the old data then stay there.
// @retail 0x3c030e
void c_cache::set_latest(const void *key, const void *data)
{
	if (g_online_cache_kinds[kind].latest == 0)
		return;
	find_latest_place(0);
	c_range *place = &range;
	byte *to = blocks + place->first_block * k_block + place->first_offset;
	put_first_mark(blocks, &range);
	*(dword *)(to + 1) = entry;
	range.skip_front(sizeof(entry));
	range.size = g_online_cache_kinds[kind].key_size;
	copy_in((const byte *)key, &range, blocks);
	if (data != 0)
	{
		range.skip_front(g_online_cache_kinds[kind].key_size);
		range.size = g_online_cache_kinds[kind].data_size + 1;
		put_last_mark(blocks, &range);
		copy_in((const byte *)data, &range, blocks);
	}
	else
	{
		range.skip_front(g_online_cache_kinds[kind].data_size);
		put_last_mark(blocks, &range);
	}
}

// Marks the present entry as empty, in memory, and the latest one too if the last find_latest has found its key there. No entry is the present one
// then.
// @retail 0x3c03e8
void c_cache::remove_entry()
{
	find_key_place(entry);
	blocks[range.first_block * k_block + range.first_offset] = k_empty;
	if (g_online_cache_kinds[kind].latest != 0 && is_latest != 0)
	{
		find_latest_place(0);
		blocks[range.first_block * k_block + range.first_offset] = k_empty;
	}
	entry = g_online_cache_kinds[kind].entries;
}

// Resizes the cache file to the byte length of its full block layout and returns the system error on failure.
// @retail 0x3c0848
HRESULT c_cache::set_file_size()
{
	return client->file_set_size(file, count_all_blocks() * k_block);
}

// Packs and signs one piece of the data and starts to write it; *data goes on after it. If the piece began in the last block of the table the
// copy of that block in memory would be kept up to date, but lay_out begins the data in a new block.
// @retail 0x3c0864
HRESULT c_cache::write_part(c_range *part, const byte **data, s_transfer *transfer)
{
	s_large position;
	position.low = part->first_block * k_block;
	position.high = 0;
	dword count = part->last_block - part->first_block + 1;
	c_range place(*part);
	place.last_block -= place.first_block;
	place.first_block = 0;
	*data = pack_data(*data, &place, k_buffer_blocks, 1, buffer);
	if (part->first_block == block_count - 1)
		memcpy(blocks + part->first_block * k_block + part->first_offset, buffer + part->first_offset, k_content - part->first_offset);
	sign_blocks(buffer, 0, count - 1);
	client->file_transfer_init(file, buffer, count * k_block, position, event, transfer);
	return client->write(transfer);
}

// Sets up a cache and the memory for its head and table. Returns E_OUTOFMEMORY if there is none. The file is not opened here.
// @retail 0x3c0f67
HRESULT c_cache::init_cache(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, c_client *client)
{
	HRESULT result = 0;
	file = INVALID_HANDLE_VALUE;
	this->kind = kind;
	this->compare = compare;
	this->event = event;
	this->client = client;
	task.init_cache_task(this, event, client);
	entry = 0;
	lay_out();
	dword count = count_blocks(contents);
	blocks = (byte *)(pooled != 0 ? client->heap_allocate(count * k_block, k_tag_blocks) : client->memory_allocate(count * k_block, k_tag_blocks));
	if (blocks == 0)
		result = E_OUTOFMEMORY;
	else
	{
		block_count = count;
		head = (s_cache_head *)blocks;
	}
	return result;
}
