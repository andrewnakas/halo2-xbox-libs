// Online library: cache files on the disk: places in the file, blocks with signatures, marks, the table of keys and the latest entry. How
// such a file looks stands in xonline_cache.h. These functions do one thing each and are called by the tasks in cache_tasks.cpp; begin
// there. The find_..._place functions set c_cache::range, on which the functions behind them work.
// @flags /O1 /Oi
#include "xonline_cache.h"
#include <xboxkrnl/xboxkrnl.h>
#include "cache_range.cpp"

// Results
#define STATUS_OBJECT_PATH_NOT_FOUND 0xc000003a

// Tags of memory
#define TAG_BLOCKS 0x13

// Rounded up to the content of whole blocks: a record with data starts on a block of its own.
__forceinline dword whole_blocks(dword size)
{
	if (size % CONTENT != 0)
		size = (size / CONTENT + 1) * CONTENT;
	return size;
}

// What the data of a record of this kind take, with their two marks.
__forceinline dword contents_size(dword kind)
{
	return whole_blocks(g_online_cache_kinds[kind].data_size + 2);
}


// Sets the function that compares keys; E_FAIL if a task uses the file.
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

// The task that opened the file; it may be used again for the next operation.
// @retail 0x3beca2
c_cache_task *c_client::cache_get_open_task(c_cache *cache)
{
	return cache->open_task;
}

// The result of the transfer; E_FAIL if it did not move just as many bytes as it should.
// @retail 0x3bede1
HRESULT c_cache_task::check_size(dword size)
{
	dword done = 0;
	HRESULT result = client->file_transfer_get_result(transfer, &done, 0);
	if (SUCCEEDED(result) && done != size)
		result = E_FAIL;
	return result;
}

// The task is done: others may use the file.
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
			if (state < STATE_READING || state > STATE_READING_REST)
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
	if (file != INVALID_HANDLE)
		CloseHandle(file);
	if (blocks != 0)
	{
		if (pooled != 0)
			client->heap_free(blocks);
		else
			client->memory_free(blocks, TAG_BLOCKS);
	}
	client->caches[kind] = 0;
	if (pooled != 0)
		client->heap_free(this);
	else
		client->memory_free(this, TAG_CACHE);
}

// Sets the range to the entry that is kept as the latest; it holds key and data. 0 if this kind has none.
// @retail 0x3beed3
long c_cache::find_latest_place(dword index)
{
	if (index < head->latest)
	{
		range.set((g_online_cache_kinds[kind].key_size + g_online_cache_kinds[kind].data_size + LATEST_EXTRA) * index + sizeof(s_cache_head), g_online_cache_kinds[kind].key_size + g_online_cache_kinds[kind].data_size + LATEST_EXTRA, index);
		return 1;
	}
	return 0;
}

// Sets the range to an entry of the table; 0 if the table is not so long. An entry never goes over the end of a block.
// @retail 0x3bef50
long c_cache::find_key_place(dword index)
{
	if (index < head->entries)
	{
		dword size = g_online_cache_kinds[kind].key_size + KEY_AT;
		dword start = table;
		dword left = size * index;
		dword room = CONTENT - start % CONTENT;
		while (left > room)
		{
			start += room;
			left -= room - room % size;
			room = CONTENT;
		}
		if (room - left >= size)
			start += left;
		else
			start += room;
		range.set(start, size, index);
		return 1;
	}
	return 0;
}

// Sets the range to the data of the present entry, with their marks; 0 if there is no present entry.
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

// Puts a signature with the key of the console behind the content of each block, from the first to the last one; see is_signed.
// @retail 0x3bf0bb
void c_cache::sign_blocks(byte *data, dword first, dword last)
{
	for (dword i = first; i <= last; i++)
	{
		byte digest[20];
		XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), data + i * BLOCK, CONTENT, 0, 0, digest);
		memcpy(data + i * BLOCK + CONTENT, digest, BLOCK - CONTENT);
	}
}

// Works out where the table and the data begin.
// @retail 0x3bf12b
void c_cache::lay_out()
{
	dword size = g_online_cache_kinds[kind].key_size + KEY_AT;
	table = (g_online_cache_kinds[kind].data_size + g_online_cache_kinds[kind].key_size + LATEST_EXTRA) * g_online_cache_kinds[kind].latest + sizeof(s_cache_head);
	dword room = CONTENT - table % CONTENT;
	if (room < size)
	{
		table += room;
		room = CONTENT;
	}
	contents = table;
	dword left = g_online_cache_kinds[kind].entries * size;
	while (left > room)
	{
		contents += room;
		left -= room - room % size;
		room = CONTENT;
	}
	contents += room;
}

// Copies content out of blocks, past the signatures.
// @retail 0x3bf20a
void c_cache::copy_out(const byte *data, const c_range *place, dword size, void *out)
{
	dword room = CONTENT - place->first_offset;
	const byte *from = data + place->first_block * BLOCK + place->first_offset;
	while (room < size)
	{
		memmove(out, from, room);
		size -= room;
		out = (byte *)out + room;
		from += room + (BLOCK - CONTENT);
		room = CONTENT;
	}
	memmove(out, from, size);
}

// Copies content into blocks, past the signatures. Returns the source behind the copied bytes.
// @retail 0x3bf263
const byte *c_cache::copy_in(const byte *from, const c_range *place, byte *data)
{
	dword size = place->size;
	dword room = CONTENT - place->first_offset;
	byte *to = data + place->first_block * BLOCK + place->first_offset;
	while (room < size)
	{
		memcpy(to, from, room);
		from += room;
		size -= room;
		to += room + (BLOCK - CONTENT);
		room = CONTENT;
	}
	memcpy(to, from, size);
	return from + size;
}

// How many bytes a read of the data brings. Data of more than four blocks come in two reads: first as many whole blocks as fit into the
// memory of the caller, then with `rest` the others into the buffer. Shorter ones all go into the buffer.
// @retail 0x3bf2d9
dword c_cache::read_size(s_query *query, long rest)
{
	dword count;
	if (range.last_block - range.first_block >= BUFFER_BLOCKS)
	{
		if (rest != 0)
			count = range.last_block - query->data_size / BLOCK - range.first_block + 1;
		else
			count = query->data_size / BLOCK;
	}
	else
		count = range.last_block - range.first_block + 1;
	return count * BLOCK;
}

// Takes the data that were read out of their blocks, into the memory of the caller. The marks in front and behind must be the one of the
// table, else the data are not whole: then the result is E_FAIL, and query->found is 0.
// @retail 0x3bf31b
HRESULT c_cache::unpack_data(s_query *query)
{
	c_range place(range);
	byte *out = (byte *)query->data;
	HRESULT result = 0;
	byte first, last;
	if (range.last_block - range.first_block >= BUFFER_BLOCKS)
	{
		place.keep_blocks(query->data_size / BLOCK);
		copy_out(out, &place, 1, &first);
		place.skip_front(1);
		copy_out(out, &place, place.size, out);
		out += place.size;
		place = range;
		place.skip_blocks(query->data_size / BLOCK);
		copy_out(buffer, &place, (query->data_size + 1) % CONTENT + place.last_block * CONTENT, out);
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

// Checks the signatures of the blocks that were read. As in the original it leaves out the last block of each read. E_FAIL if one is wrong;
// query->found is then 0.
// @retail 0x3bf475
HRESULT c_cache::check_signatures(s_query *query, long rest)
{
	c_range place(range);
	byte *data = buffer;
	if (range.last_block - range.first_block >= BUFFER_BLOCKS)
	{
		if (rest == 0)
		{
			place.keep_blocks(query->data_size / BLOCK);
			data = (byte *)query->data;
		}
		else
			place.skip_blocks(query->data_size / BLOCK);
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

// Puts a new mark in front of a record: the old one plus one, but never the one that means empty.
// @retail 0x3bf537
void c_cache::put_first_mark(byte *data, c_range *place)
{
	mark = data[place->first_block * BLOCK + place->first_offset] + 1;
	if (mark == EMPTY)
		mark = EMPTY + 1;
	data[place->first_block * BLOCK + place->first_offset] = mark;
	place->skip_front(1);
}

// Puts the same mark behind the record.
// @retail 0x3bf57d
void c_cache::put_last_mark(byte *data, c_range *place)
{
	data[place->last_block * BLOCK + place->last_offset] = mark;
	place->drop_back(1);
}

// Not 0 if the key of an entry is the wanted one: by the function of the caller, or by the first bytes.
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
	memset(blocks, 0, block_count * BLOCK);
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
		blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	}
	for (i = 0; i < head->entries; i++)
	{
		find_key_place(i);
		blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	}
}

// Opens or creates the file; makes its folder if there is none. Returns 0 or the error of the system. ERROR_ALREADY_EXISTS as the last
// error (GetLastError) says that the file was there.
// @retail 0x3bfa36
HRESULT c_cache::open_file()
{
	HRESULT result = 0;
	NTSTATUS status;
	char path[100];
	IO_STATUS_BLOCK io;
	HANDLE directory;
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	online_print(path, sizeof(path), "\\Device\\Harddisk0\\partition1\\CACHE%.4s\\LocalCache%02d.bin", client->suffix(), kind);
	long again;
	do
	{
		again = 0;
		RtlInitAnsiString(&name, path);
		InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, 0, 0);
		status = NtCreateFile(&file, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE | FILE_READ_ATTRIBUTES, &attributes, &io, 0, FILE_ATTRIBUTE_NORMAL,
			FILE_SHARE_READ, FILE_OPEN_IF, FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_NO_INTERMEDIATE_BUFFERING);
		if (file == INVALID_HANDLE)
		{
			if (status == STATUS_OBJECT_PATH_NOT_FOUND)
			{
				char folder[100];
				online_print(folder, sizeof(folder), "\\Device\\Harddisk0\\partition1\\CACHE%.4s\\", client->suffix());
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

// The size of the whole file in blocks.
// @retail 0x3bfba2
dword c_cache::count_all_blocks()
{
	dword size = contents;
	if (g_online_cache_kinds[kind].data_size != 0)
		size += contents_size(kind) * g_online_cache_kinds[kind].entries;
	return count_blocks(size);
}

// Looks for a key in the entry that is kept as the latest. Its data are at hand at once: if query->data is not 0 they are copied there.
// With `copy_key` the whole key goes to query->key. If the two marks are not the same the entry is damaged and becomes empty. Returns
// query->found.
// @retail 0x3bfcdd
long c_cache::find_latest(long copy_key, s_query *query)
{
	void *key = query->key;
	byte *found = buffer;
	query->found = 0;
	if (g_online_cache_kinds[kind].latest == 0)
		return 0;
	find_latest_place(0);
	if ((blocks + range.first_block * BLOCK)[range.first_offset] != EMPTY)
	{
		copy_out(blocks, &range, g_online_cache_kinds[kind].key_size + KEY_AT, found);
		found += KEY_AT;
		query->found = is_key(key, found);
		if (query->found != 0)
		{
			byte first, last;
			if (copy_key != 0)
				memcpy(query->key, found, g_online_cache_kinds[kind].key_size);
			copy_out(blocks, &range, 1, &first);
			range.skip_front(1);
			copy_out(blocks, &range, 4, &entry);
			query->pending = 1;
			range.skip_front(g_online_cache_kinds[kind].key_size + 4);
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
				blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
			}
		}
	}
	is_latest = query->found;
	return query->found;
}

// Looks for a key in the table, from the start or behind the last find. Its data have to be read then (query->pending). If there is none
// it chooses the place for a new entry: an empty one, else the oldest. `entry` and `range` are what was found or chosen. Returns
// query->found.
// @retail 0x3bfe71
long c_cache::find_key(long copy_key, s_query *query, long from_start)
{
	dword oldest = 0xffffffff;
	long empty = 0;
	c_range best;
	void *key = query->key;
	query->found = 0;
	if (from_start == 1)
		entry = 0;
	else
		entry++;
	for (dword i = entry; i < g_online_cache_kinds[kind].entries && query->found == 0; i++)
	{
		find_key_place(i);
		if (blocks[range.first_block * BLOCK + range.first_offset] == EMPTY)
		{
			if (empty == 0)
			{
				best = range;
				empty = 1;
			}
		}
		else
		{
			byte *here = buffer;
			copy_out(blocks, &range, g_online_cache_kinds[kind].key_size + KEY_AT, here);
			byte *here_key = here + KEY_AT;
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
				else if (age >= head->next_age)      // cannot be: such an entry goes first
				{
					best = range;
					oldest = 0;
				}
			}
		}
	}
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
	client->file_transfer_init(file, buffer, (part->last_block - part->first_block + 1) * BLOCK, at_position(part->first_block * BLOCK), event, transfer);
	return client->file_transfer_start(transfer, 1);
}

// Puts the next data into the blocks of the buffer, with the marks around the record and zeros behind its end. `last` says that the
// record may end here: it does if fewer than `blocks` blocks lie between its first and last one. Returns the source behind the copied bytes.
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
			place->size = g_online_cache_kinds[kind].data_size % ((dword)BUFFER_BLOCKS * CONTENT);
		}
		else
		{
			memset(out, 0, place->size);
			place->size = (g_online_cache_kinds[kind].data_size + 1) % ((dword)BUFFER_BLOCKS * CONTENT);
		}
	}
	return copy_in(data, place, out);
}

// Writes mark, age and key into the table in memory.
// @retail 0x3c012b
void c_cache::enter_key(const void *key)
{
	find_key_place(entry);
	byte *to = blocks + range.first_block * BLOCK + range.first_offset;
	to[0] = mark;
	memcpy(to + KEY_AT, key, g_online_cache_kinds[kind].key_size);
	dword age = head->next_age++;
	*(dword *)(to + 1) = age;
}

// Enters the key and starts to write its block of the table.
// @retail 0x3c018c
HRESULT c_cache::write_key(const void *key, s_transfer *transfer)
{
	enter_key(key);
	sign_blocks(blocks, range.first_block, range.last_block);
	client->file_transfer_init(file, blocks + range.first_block * BLOCK, BLOCK, at_position(range.first_block * BLOCK), event, transfer);
	return client->file_transfer_start(transfer, 0);
}

// Starts to read the data of the entry that was found: into the memory of the caller if they are longer than the buffer (see read_size).
// E_FAIL if the entry has another key by now.
// @retail 0x3c01f3
HRESULT c_cache::read_data(s_query *query, s_transfer *transfer)
{
	byte *data = buffer;
	find_key_place(entry);
	copy_out(blocks, &range, g_online_cache_kinds[kind].key_size + KEY_AT, data);
	if (!is_key(query->key, data + KEY_AT))
		return E_FAIL;
	mark = data[0];
	find_data_place();
	dword position = range.first_block * BLOCK;
	dword count = range.last_block - range.first_block;
	if (count >= BUFFER_BLOCKS)
	{
		data = (byte *)query->data;
		count = query->data_size / BLOCK;
	}
	else
		count++;
	client->file_transfer_init(file, data, count * BLOCK, at_position(position), event, transfer);
	return client->file_transfer_start(transfer, 1);
}

// Starts to read what did not fit into the memory of the caller into the buffer.
// @retail 0x3c02af
HRESULT c_cache::read_rest(s_query *query, s_transfer *transfer)
{
	client->file_transfer_init(file, buffer, (range.last_block - range.first_block - query->data_size / BLOCK + 1) * BLOCK,
		at_position((range.first_block + query->data_size / BLOCK) * BLOCK), event, transfer);
	return client->file_transfer_start(transfer, 1);
}

// Makes a record the latest one, in memory. Does nothing for kinds that keep none. `data` may be 0; the old data then stay there.
// @retail 0x3c030e
void c_cache::set_latest(const void *key, const void *data)
{
	if (g_online_cache_kinds[kind].latest == 0)
		return;
	find_latest_place(0);
	c_range *place = &range;
	byte *to = blocks + place->first_block * BLOCK + place->first_offset;
	put_first_mark(blocks, &range);
	*(dword *)(to + 1) = entry;
	range.skip_front(4);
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

// Marks the present entry as empty, in memory.
// @retail 0x3c03e8
void c_cache::remove_entry()
{
	find_key_place(entry);
	blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	if (g_online_cache_kinds[kind].latest != 0 && is_latest != 0)
	{
		find_latest_place(0);
		blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	}
	entry = g_online_cache_kinds[kind].entries;
}

// Gives the file its full size. Results as file_set_size.
// @retail 0x3c0848
HRESULT c_cache::set_file_size()
{
	return client->file_set_size(file, count_all_blocks() * BLOCK);
}

// Packs and signs one piece of the data and starts to write it; *data goes on behind it. If it begins in the last block of the table, the
// copy of that block in memory is kept up to date.
// @retail 0x3c0864
HRESULT c_cache::write_part(c_range *part, const byte **data, s_transfer *transfer)
{
	s_large position;
	position.low = part->first_block * BLOCK;
	position.high = 0;
	dword count = part->last_block - part->first_block + 1;
	c_range place(*part);
	place.last_block -= place.first_block;
	place.first_block = 0;
	*data = pack_data(*data, &place, BUFFER_BLOCKS, 1, buffer);
	if (part->first_block == block_count - 1)
		memcpy(blocks + part->first_block * BLOCK + part->first_offset, buffer + part->first_offset, CONTENT - part->first_offset);
	sign_blocks(buffer, 0, count - 1);
	client->file_transfer_init(file, buffer, count * BLOCK, position, event, transfer);
	return client->write(transfer);
}

// Sets up a cache and the memory for its head and table; E_OUTOFMEMORY if there is none. The file is not opened here.
// @retail 0x3c0f67
HRESULT c_cache::init_cache(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, c_client *client)
{
	HRESULT result = 0;
	file = INVALID_HANDLE;
	this->kind = kind;
	this->compare = compare;
	this->event = event;
	this->client = client;
	task.init_cache_task(this, event, client);
	entry = 0;
	lay_out();
	dword count = count_blocks(contents);
	blocks = (byte *)(pooled != 0 ? client->heap_allocate(count * BLOCK, TAG_BLOCKS) : client->memory_allocate(count * BLOCK, TAG_BLOCKS));
	if (blocks == 0)
		result = E_OUTOFMEMORY;
	else
	{
		block_count = count;
		head = (s_cache_head *)blocks;
	}
	return result;
}
