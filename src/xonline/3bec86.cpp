// Online library: the cache files on the disk. A file holds the records of one kind: a head, up to one entry kept apart as the
// latest, a table of keys with their ages, and the data behind it. It is made of blocks of 512 bytes, 500 of them content and
// the rest a signature. A cache object reads and writes its file with asynchronous transfers; a task per operation drives them.
// @flags /O1 /Oi
// @symbol _memmove 0x320890
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	dword __stdcall GetLastError();
	void __stdcall SetLastError(dword);
	int __stdcall CloseHandle(void *);
	dword __stdcall GetFileSize(void *, dword *);
}

// Results
#define E_FAIL 0x80004005
#define E_OUTOFMEMORY 0x8007000e
#define ONLINE_DONE 0x1500f0       // the task has ended well
#define ERROR_ALREADY_EXISTS 0xb7
#define STATUS_OBJECT_PATH_NOT_FOUND 0xc000003a
// The file
#define BLOCK 512
#define CONTENT 500                // of a block, the signature follows
#define BUFFER_BLOCKS 4            // as many go through the buffer of the cache at once
#define EMPTY '*'                 // the mark of an entry that is not used
#define KEY_AT 5                   // in an entry: before the key stand the mark and the age (for the latest: the number of the entry)
#define LATEST_EXTRA 6             // the same, and the second mark at the end
// Kinds of tasks
#define TASK_OPEN 0
#define TASK_STORE 1               // a record: data, key, latest
#define TASK_SAVE 2                // head and table
#define TASK_READ 3
#define TASK_FORMAT 4
#define TASK_SAVE_AND_CLOSE 5
#define TASK_WRITE_DATA 6          // this one and the next two are the parts of TASK_STORE
#define TASK_WRITE_KEY 7
#define TASK_WRITE_LATEST 8
// States of a task
#define STATE_DONE 1
#define STATE_READING 2
#define STATE_WRITING 3
#define STATE_READING_REST 4       // what did not fit into the memory of the caller
#define STATE_STORING_LATEST 5
#define STATE_STORING_KEY 6
#define STATE_STORING_DATA 7
// Tags of memory
#define TAG_BLOCKS 0x13
#define TAG_TASK 0x8011
#define TAG_CACHE 0x8012

union s_large { struct { dword low; long high; }; int64 value; };

struct s_cache_kind               // what the files of one kind look like
{
	word entries;
	word latest;                  // 0x2: 1 when the latest entry is kept in the first blocks, too
	word key_size;                // 0x4
	word compared;                // 0x6: the part of the key that must agree
	word data_size;               // 0x8
};

struct s_cache_head               // at the start of the first block
{
	dword entries;
	dword latest;
	dword key_size;               // 0x8
	dword compared;               // 0xc
	dword data_size;              // 0x10
	dword next_age;               // 0x14
};

struct s_transfer                 // an asynchronous read or write
{
	byte unknown_00[0x34];
};

struct s_query                    // a search: what is wanted and what was found
{
	long found;
	long pending;                 // 0x4: the data are not in memory and have to be read from the file
	void *key;                    // 0x8: after a search the whole key of the entry
	dword data_size;              // 0xc
	byte *data;                   // 0x10
};

struct __single_inheritance c_client;
struct c_cache_task;

struct c_range                    // 0x18 bytes: a piece of the content of a file
{
	dword index;
	dword size;
	dword first_block;            // 0x8
	dword first_offset;           // 0xc
	dword last_block;             // 0x10
	dword last_offset;            // 0x14

	c_range() : index(0), size(0), first_block(0), first_offset(0), last_block(0), last_offset(0) {}
	c_range(const c_range &other);
	__forceinline void set(dword start, dword size, dword index)
	{
		dword end = start + size - 1;
		first_block = start / CONTENT;
		first_offset = start % CONTENT;
		last_block = end / CONTENT;
		last_offset = end % CONTENT;
		this->size = end - start + 1;
		this->index = index;
	}
	c_range &operator=(const c_range &other);
	void skip_front(dword count);
	void drop_back(dword count);
	void skip_blocks(dword blocks);
	void keep_blocks(dword blocks);
};
// @symbol ??0c_range@@QAE@ABU0@@Z 0x3becaf
// @symbol ??4c_range@@QAEAAU0@ABU0@@Z 0x3becda
// @symbol ?run_format@c_cache_task@@QAEJXZ 0x3bf751

struct c_cache_task               // 0x38 bytes
{
	HRESULT (c_client::*run)(c_cache_task *);
	void (c_client::*cleanup)(c_cache_task *);
	void *event;                  // 0x8
	dword kind;                   // 0xc: TASK_...
	struct c_cache *cache;        // 0x10
	long state;                   // 0x14: 0 not begun, else STATE_...
	s_transfer *transfer;         // 0x18
	s_query *query;               // 0x1c
	void *key;                    // 0x20
	void *data;                   // 0x24
	long save;                    // 0x28: 0 = the record stays in memory until the next TASK_SAVE
	HRESULT result;               // 0x2c
	c_client *client;             // 0x30
	long pooled;                  // 0x34: from the heap of the client

	void prepare(dword kind, void *key, void *data, s_query *query, long save);
	HRESULT check_size(dword size);
	void release_cache();
	void wait_for_end();
	HRESULT start_save();
	HRESULT run_save();
	HRESULT run_format();
	HRESULT start_save_and_close();
	HRESULT run_save_and_close();
	HRESULT run_write_latest();
	HRESULT run_write_key();
	HRESULT check_read(long rest);
	HRESULT start_read();
	HRESULT run_read();
	HRESULT start_format();
	HRESULT start_write_latest();
	HRESULT start_write_key();
	HRESULT start_open();
	HRESULT run_open();
	HRESULT run_store();
	HRESULT start_part(c_range *part);
	HRESULT start_write_data();
	HRESULT run_write_data();
	void init_cache_task(c_cache *cache, void *event, c_client *client);
	HRESULT start_store();
};

struct c_cache                    // 0x8c8 bytes
{
	dword kind;
	void *file;                   // 0x4
	long busy;                    // 0x8
	byte *blocks;                 // 0xc: the head and the table in memory
	dword block_count;            // 0x10
	s_cache_head *head;           // 0x14
	dword table;                  // 0x18: where the table of keys starts
	dword contents;               // 0x1c: where the data start
	long (__stdcall *compare)(const void *, const void *);   // 0x20
	byte buffer[BUFFER_BLOCKS * BLOCK];       // 0x24
	c_range range;                // 0x824: of the entry or its data; what is still to be written begins at first_block
	byte mark;                    // 0x83c: stands before and behind a record, a new one for each writing
	long first_write;             // 0x840: the first mark has still to be put in front of the data
	dword entry;                  // 0x844: the one at work: found, or the place for a new one
	long is_latest;               // 0x848: the last search found its key in the latest entry
	s_transfer transfer;          // 0x84c
	c_cache_task task;            // 0x880: for the parts of TASK_STORE
	void *event;                  // 0x8b8: is set when a transfer ends
	c_client *client;             // 0x8bc
	long pooled;                  // 0x8c0
	c_cache_task *open_task;      // 0x8c4

	void close();
	long find_latest_place(dword index);
	long find_key_place(dword index);
	long find_data_place();
	void sign_blocks(byte *data, dword first, dword last);
	dword count_blocks(dword size);
	void lay_out();
	void get_part(c_range *part);
	void copy_out(const byte *data, const c_range *place, dword size, void *out);
	const byte *copy_in(const byte *from, const c_range *place, byte *data);
	dword read_size(s_query *query, long rest);
	HRESULT unpack_data(s_query *query);
	HRESULT check_signatures(s_query *query, long rest);
	void put_first_mark(byte *data, c_range *place);
	void put_last_mark(byte *data, c_range *place);
	long is_key(const void *key, const void *entry_key);
	void format();
	HRESULT open_file();
	dword count_all_blocks();
	HRESULT check_file(long *bad);
	long find_latest(long copy_key, s_query *query);
	long find_key(long copy_key, s_query *query, long from_start);
	HRESULT read_part(c_range *part, s_transfer *transfer);
	const byte *pack_data(const byte *data, c_range *place, dword blocks, long last, byte *out);
	void enter_key(const void *key);
	HRESULT write_key(const void *key, s_transfer *transfer);
	HRESULT read_data(s_query *query, s_transfer *transfer);
	HRESULT read_rest(s_query *query, s_transfer *transfer);
	void set_latest(const void *key, const void *data);
	void remove_entry();
	HRESULT set_file_size();
	__forceinline long next_part()
	{
		if (range.last_block - range.first_block < BUFFER_BLOCKS)
			return 0;
		range.first_block += BUFFER_BLOCKS;
		range.first_offset = 0;
		return 1;
	}
	HRESULT write_part(c_range *part, const byte **data, s_transfer *transfer);
	HRESULT init_cache(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, c_client *client);

	__forceinline HRESULT write_blocks(dword count, s_transfer *transfer);
	__forceinline HRESULT read_head(s_transfer *transfer);
};

struct c_client
{
	byte unknown_0000[0x1c];
	char domain[8];               // 0x1c: four letters and a zero
	byte unknown_0024[0x1870 - 0x24];
	c_cache *caches[13];          // 0x1870: the open file of each kind

	// the title domain GSRV has cache files of its own
	const char *suffix() const { return *(const dword *)domain == 'VRSG' ? domain : ""; }

	HRESULT cache_set_compare(c_cache *cache, long (__stdcall *compare)(const void *, const void *));
	c_cache_task *cache_get_open_task(c_cache *cache);
	HRESULT cache_delete(dword kind);
	HRESULT cache_close(c_cache *cache);
	void cache_task_free(c_cache_task *task);
	HRESULT cache_save(c_cache *cache, c_cache_task *task);
	HRESULT cache_find(c_cache *cache, s_query *query);
	HRESULT cache_find_next(c_cache *cache, s_query *query);
	HRESULT cache_remove(c_cache *cache, s_query *query);
	HRESULT cache_save_and_close(c_cache *cache, c_cache_task *task);
	HRESULT cache_read(c_cache *cache, c_cache_task *task, s_query *query);
	HRESULT cache_write_latest(c_cache *cache, c_cache_task *task, void *key, void *data);
	HRESULT cache_write_key(c_cache *cache, c_cache_task *task, void *key);
	HRESULT cache_task_run(c_cache_task *task);
	HRESULT cache_write_data(c_cache *cache, c_cache_task *task, void *data);
	HRESULT cache_open(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, long pooled, c_cache **out, c_cache_task **task);
	HRESULT cache_store(c_cache *cache, c_cache_task *task, void *key, void *data, long save);

	void task_init(void *task);
	HRESULT task_continue(void *task);
	void *memory_allocate(dword size, dword tag);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	void *heap_allocate(dword size, dword tag);
	void *heap_allocate_cleared(dword size, dword tag);
	void heap_free(void *);
	HRESULT file_transfer_start(s_transfer *transfer, long read);
	void file_transfer_init(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, byte **data);
	HRESULT file_set_size(void *file, dword size);
	__forceinline HRESULT write(s_transfer *transfer);
};

void __stdcall function_2d61cb(void *event);
void __stdcall XcHMAC_2d6f96(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *digest);
int __cdecl online_print(char *out, dword size, const char *format, ...);
extern const s_cache_kind g_online_cache_kinds[13];

inline s_large at_position(dword low)
{
	s_large position;
	position.value = low;
	return position;
}

// a record with data starts on a block of its own
__forceinline dword whole_blocks(dword size)
{
	if (size % CONTENT != 0)
		size = (size / CONTENT + 1) * CONTENT;
	return size;
}

__forceinline dword contents_size(dword kind)
{
	return whole_blocks(g_online_cache_kinds[kind].data_size + 2);
}

__forceinline long is_signed(const byte *data, dword index)
{
	byte digest[20];
	XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), data + index * BLOCK, CONTENT, 0, 0, digest);
	return memcmp(digest, data + index * BLOCK + CONTENT, BLOCK - CONTENT) == 0;
}

// Sets the function that compares keys; an error if a task uses the file.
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

// The task that opened the file.
// @retail 0x3beca2
c_cache_task *c_client::cache_get_open_task(c_cache *cache)
{
	return cache->open_task;
}

c_range::c_range(const c_range &other)
{
	first_block = other.first_block;
	first_offset = other.first_offset;
	last_block = other.last_block;
	last_offset = other.last_offset;
	index = other.index;
	size = other.size;
}

c_range &c_range::operator=(const c_range &other)
{
	if (&other != this)
	{
		first_block = other.first_block;
		first_offset = other.first_offset;
		last_block = other.last_block;
		last_offset = other.last_offset;
		index = other.index;
		size = other.size;
	}
	return *this;
}

// Takes bytes away at the front.
// @retail 0x3bed09
void c_range::skip_front(dword count)
{
	first_offset += count;
	while (first_offset >= CONTENT)
	{
		first_offset -= CONTENT;
		first_block++;
	}
	size -= count;
}

// Takes bytes away at the end.
// @retail 0x3bed39
void c_range::drop_back(dword count)
{
	if (count > last_offset)
	{
		last_offset += CONTENT;
		last_block--;
	}
	last_offset -= count;
	size -= count;
}

// Leaves out the first blocks and counts from there: the place of the rest in a buffer of its own.
// @retail 0x3bed58
void c_range::skip_blocks(dword blocks)
{
	last_block -= first_block;
	first_block = 0;
	last_block -= blocks;
	first_offset = 0;
	size = last_block * CONTENT + last_offset + 1;
}

// Keeps only the first blocks and counts from the first one: their place in a buffer of its own.
// @retail 0x3bed83
void c_range::keep_blocks(dword blocks)
{
	last_block -= first_block;
	first_block = 0;
	size += (blocks - last_block) * CONTENT - last_offset - 1;
	last_block = blocks - 1;
	last_offset = CONTENT - 1;
}

// Sets what the task has to do.
// @retail 0x3bedb1
void c_cache_task::prepare(dword kind, void *key, void *data, s_query *query, long save)
{
	this->kind = kind;
	this->key = key;
	this->data = data;
	this->query = query;
	this->save = save;
	result = 0;
	state = 0;
	transfer = 0;
}

// The result of the transfer; an error if it moved fewer bytes than it should.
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
	if (file != (void *)-1)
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

// Sets the range to the entry that is kept as the latest; it holds key and data.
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

// Sets the range to an entry of the table. An entry never goes over the end of a block.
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

// Sets the range to the data of the present entry.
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

// Puts a signature with the key of the console behind the content of each block.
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

// How many blocks hold so many bytes. One block too few if a single byte is left over.
// @retail 0x3bf115
dword c_cache::count_blocks(dword size)
{
	size--;
	dword count = size / CONTENT;
	if (size % CONTENT != 0)
		count++;
	return count;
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

// The next piece of the range that fits into the buffer, at most four blocks.
// @retail 0x3bf1c1
void c_cache::get_part(c_range *part)
{
	*part = range;
	if (part->last_block - part->first_block >= BUFFER_BLOCKS)
	{
		part->last_block = part->first_block + 3;
		part->last_offset = CONTENT - 1;
	}
	part->size = (part->last_block - part->first_block) * CONTENT - part->first_offset + part->last_offset + 1;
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

// How many bytes a read of the data brings: the whole blocks for the memory of the caller, or the rest for the buffer.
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

// Takes the data that were read out of their blocks. The marks in front and behind must be the one of the table, else the data
// are not whole.
// @retail 0x3bf31b
HRESULT c_cache::unpack_data(s_query *query)
{
	c_range place(range);
	byte *out = query->data;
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

// Checks the signatures of the blocks that were read. It leaves out the last block of each read.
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
			data = query->data;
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

// True if the key of an entry is the wanted one: by the function of the caller, or by the first bytes.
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

// Deletes the cache file of a kind; closes it first if it is open.
// @retail 0x3bf5de
HRESULT c_client::cache_delete(dword kind)
{
	HRESULT result = 0;
	c_cache **cache = &caches[kind];
	if (*cache != 0)
	{
		(*cache)->close();
		*cache = 0;
	}
	char path[100];
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	online_print(path, sizeof(path), "\\Device\\Harddisk0\\partition1\\CACHE%.4s\\LocalCache%02d.bin", suffix(), kind);
	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, 0, 0);
	NTSTATUS status = NtDeleteFile(&attributes);
	if (status < 0)
		result = HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
	return result;
}

// Closes a cache file without writing; an error if a task uses it.
// @retail 0x3bf685
HRESULT c_client::cache_close(c_cache *cache)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
		cache->close();
	return result;
}

// Clean-up of a task: waits for its end and frees it.
// @retail 0x3bf6a3
void c_client::cache_task_free(c_cache_task *task)
{
	task->wait_for_end();
	if (task->pooled != 0)
		heap_free(task);
	else
		memory_free(task, TAG_TASK);
}

__forceinline HRESULT c_client::write(s_transfer *transfer)
{
	return file_transfer_start(transfer, 0);
}

// signs the first blocks and writes them
__forceinline HRESULT c_cache::write_blocks(dword count, s_transfer *transfer)
{
	s_large position;
	position.low = 0;
	position.high = 0;
	sign_blocks(blocks, 0, count - 1);
	client->file_transfer_init(file, blocks, count * BLOCK, position, event, transfer);
	return client->write(transfer);
}

__forceinline HRESULT c_cache::read_head(s_transfer *transfer)
{
	client->file_transfer_init(file, blocks, block_count * BLOCK, at_position(0), event, transfer);
	return client->file_transfer_start(transfer, 1);
}

// Signs and writes head and table.
// @retail 0x3bf6d2
HRESULT c_cache_task::start_save()
{
	transfer = &cache->transfer;
	HRESULT result = cache->write_blocks(cache->block_count, transfer);
	if (FAILED(result))
	{
		transfer = 0;
		state = STATE_DONE;
		this->result = result;
	}
	else
		state = STATE_WRITING;
	return result;
}

// Waits until head and table are written.
// @retail 0x3bf751
HRESULT c_cache_task::run_save()
{
	if (state != STATE_DONE)
	{
		result = client->task_continue(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = check_size(cache->block_count * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			release_cache();
	}
	return result;
}

// Signs and writes head and table; if that cannot begin, the file is closed at once.
// @retail 0x3bf79f
HRESULT c_cache_task::start_save_and_close()
{
	transfer = &cache->transfer;
	HRESULT result = cache->write_blocks(cache->block_count, transfer);
	if (FAILED(result))
	{
		cache->close();
		cache = 0;
		state = STATE_DONE;
		this->result = result;
		transfer = 0;
	}
	else
		state = STATE_WRITING;
	return result;
}

// Waits until head and table are written, then closes the file.
// @retail 0x3bf82d
HRESULT c_cache_task::run_save_and_close()
{
	if (state != STATE_DONE)
	{
		result = client->task_continue(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = check_size(cache->block_count * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
		{
			release_cache();
			cache->close();
			cache = 0;
		}
	}
	return result;
}

// Waits until the latest entry is written.
// @retail 0x3bf887
HRESULT c_cache_task::run_write_latest()
{
	if (state != STATE_DONE)
	{
		result = client->task_continue(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = check_size(cache->count_blocks(cache->table) * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			transfer = 0;
	}
	return result;
}

// Waits until the block of the table is written.
// @retail 0x3bf8d7
HRESULT c_cache_task::run_write_key()
{
	if (state != STATE_DONE)
	{
		result = client->task_continue(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = check_size(BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			transfer = 0;
	}
	return result;
}

// Checks size and signatures of what was read.
// @retail 0x3bf91d
HRESULT c_cache_task::check_read(long rest)
{
	HRESULT result = check_size(cache->read_size(query, rest));
	if (SUCCEEDED(result))
		result = cache->check_signatures(query, rest);
	return result;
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

// Opens or creates the file; makes its folder if there is none. ERROR_ALREADY_EXISTS as the last error says that the file was
// there.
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
		if (file == (void *)-1)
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

// Looks whether size, head and signatures are right. Sets a wrong size right, but the file then counts as bad.
// @retail 0x3bfbf0
HRESULT c_cache::check_file(long *bad)
{
	*bad = 1;
	dword present = GetFileSize(file, 0);
	dword size = count_all_blocks() * BLOCK;
	if (present != size)
		return client->file_set_size(file, size);
	if (head->entries == g_online_cache_kinds[kind].entries && head->latest == g_online_cache_kinds[kind].latest
		&& head->key_size == g_online_cache_kinds[kind].key_size && head->compared == g_online_cache_kinds[kind].compared
		&& head->data_size == g_online_cache_kinds[kind].data_size)
	{
		for (dword i = 0; i < block_count; i++)
		{
			if (!is_signed(blocks, i))
				return 0;
		}
		*bad = 0;
	}
	return 0;
}

// Looks for a key in the entry that is kept as the latest. Its data are at hand at once.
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

// Looks for a key in the table, from the start or behind the last find. If there is none it chooses the place for a new entry:
// an empty one, else the oldest.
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
				else if (age >= head->next_age)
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

// Reads the blocks of a piece into the buffer.
// @retail 0x3c002a
HRESULT c_cache::read_part(c_range *part, s_transfer *transfer)
{
	client->file_transfer_init(file, buffer, (part->last_block - part->first_block + 1) * BLOCK, at_position(part->first_block * BLOCK), event, transfer);
	return client->file_transfer_start(transfer, 1);
}

// Puts the next data into the blocks of the buffer, with the marks around the record and zeros behind its end.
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
			place->size = g_online_cache_kinds[kind].data_size % (4u * CONTENT);
		}
		else
		{
			memset(out, 0, place->size);
			place->size = (g_online_cache_kinds[kind].data_size + 1) % (4u * CONTENT);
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

// Enters the key and writes its block of the table.
// @retail 0x3c018c
HRESULT c_cache::write_key(const void *key, s_transfer *transfer)
{
	enter_key(key);
	sign_blocks(blocks, range.first_block, range.last_block);
	client->file_transfer_init(file, blocks + range.first_block * BLOCK, BLOCK, at_position(range.first_block * BLOCK), event, transfer);
	return client->file_transfer_start(transfer, 0);
}

// Reads the data of the entry that was found: into the memory of the caller if they are longer than the buffer.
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
	if (count >= 4)
	{
		data = query->data;
		count = query->data_size / BLOCK;
	}
	else
		count++;
	client->file_transfer_init(file, data, count * BLOCK, at_position(position), event, transfer);
	return client->file_transfer_start(transfer, 1);
}

// Reads what did not fit into the memory of the caller into the buffer.
// @retail 0x3c02af
HRESULT c_cache::read_rest(s_query *query, s_transfer *transfer)
{
	client->file_transfer_init(file, buffer, (range.last_block - range.first_block - query->data_size / BLOCK + 1) * BLOCK,
		at_position((range.first_block + query->data_size / BLOCK) * BLOCK), event, transfer);
	return client->file_transfer_start(transfer, 1);
}

// Makes a record the latest one, in memory.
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

// Starts to write head and table.
// @retail 0x3c0452
HRESULT c_client::cache_save(c_cache *cache, c_cache_task *task)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->prepare(TASK_SAVE, 0, 0, 0, 1);
	HRESULT result = task->start_save();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

// Looks for a record. If its data need not be read it is complete then, and becomes the latest one.
// @retail 0x3c048b
HRESULT c_client::cache_find(c_cache *cache, s_query *query)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
	{
		cache->busy = 1;
		if (!cache->find_latest(1, query))
			cache->find_key(1, query, 1);
		if (query->found != 0 && query->pending == 0)
			cache->set_latest(query->key, query->data);
		cache->busy = 0;
	}
	return result;
}

// Looks for the next record behind the last one that was found.
// @retail 0x3c04ed
HRESULT c_client::cache_find_next(c_cache *cache, s_query *query)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
	{
		cache->busy = 1;
		cache->find_key(1, query, 0);
		if (query->found != 0 && query->pending == 0)
			cache->set_latest(query->key, query->data);
		cache->busy = 0;
	}
	return result;
}

// Removes a record, in memory only.
// @retail 0x3c0540
HRESULT c_client::cache_remove(c_cache *cache, s_query *query)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
	{
		cache->busy = 1;
		long found = cache->find_latest(0, query);
		if (found == 0)
			found = cache->find_key(0, query, 1);
		if (found != 0)
			cache->remove_entry();
		cache->busy = 0;
	}
	return result;
}

// Waits for the task if it still runs, then starts to write head and table and to close the file.
// @retail 0x3c0596
HRESULT c_client::cache_save_and_close(c_cache *cache, c_cache_task *task)
{
	if (cache->busy != 0)
	{
		while (task_continue(task) == 0)
			;
	}
	task->prepare(TASK_SAVE_AND_CLOSE, 0, 0, 0, 1);
	HRESULT result = task->start_save_and_close();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

// @retail 0x3c05d9
HRESULT c_cache_task::start_read()
{
	transfer = &cache->transfer;
	HRESULT result = cache->read_data(query, transfer);
	if (FAILED(result))
	{
		transfer = 0;
		this->result = result;
		state = STATE_DONE;
	}
	else
		state = STATE_READING;
	return result;
}

// Waits for the data, in two parts if they are longer than the buffer, and checks them. A damaged record is removed, a good one
// becomes the latest.
// @retail 0x3c060e
HRESULT c_cache_task::run_read()
{
	HRESULT error = 0;
	if (state != STATE_DONE)
	{
		result = client->task_continue(transfer);
		if (result != 0)
		{
			if (FAILED(result))
				state = STATE_DONE;
			else
			{
				if (state == STATE_READING_REST)
					state = STATE_DONE;
				if (state == STATE_READING)
				{
					if (cache->range.last_block - cache->range.first_block >= BUFFER_BLOCKS)
					{
						error = check_read(0);
						if (FAILED(error))
							goto bad;
						transfer = &cache->transfer;
						error = cache->read_rest(query, transfer);
						if (FAILED(error))
							goto bad;
						result = 0;
						state = STATE_READING_REST;
					}
					else
						state = STATE_DONE;
				}
				if (state == STATE_DONE)
				{
					error = check_read(1);
					if (FAILED(error))
						goto bad;
					error = cache->unpack_data(query);
					if (FAILED(error))
					{
bad:
						cache->remove_entry();
					}
					else
						cache->set_latest(query->key, query->data);
				}
				if (FAILED(error))
				{
					result = error;
					state = STATE_DONE;
				}
			}
		}
		if (state == STATE_DONE)
			release_cache();
	}
	return result;
}

// Makes the file empty and writes head and table.
// @retail 0x3c06f6
HRESULT c_cache_task::start_format()
{
	cache->format();
	transfer = &cache->transfer;
	HRESULT result = cache->write_blocks(cache->block_count, transfer);
	if (FAILED(result))
	{
		transfer = 0;
		state = STATE_DONE;
		this->result = result;
	}
	else
		state = STATE_WRITING;
	return result;
}

// Makes the record the latest and writes the blocks in front of the table.
// @retail 0x3c077d
HRESULT c_cache_task::start_write_latest()
{
	cache->set_latest(key, data);
	transfer = &cache->transfer;
	HRESULT result = cache->write_blocks(cache->count_blocks(cache->table), transfer);
	if (FAILED(result))
	{
		transfer = 0;
		this->result = result;
		state = STATE_DONE;
	}
	else
		state = STATE_WRITING;
	return result;
}

// @retail 0x3c0813
HRESULT c_cache_task::start_write_key()
{
	transfer = &cache->transfer;
	HRESULT result = cache->write_key(key, transfer);
	if (FAILED(result))
	{
		transfer = 0;
		this->result = result;
		state = STATE_DONE;
	}
	else
		state = STATE_WRITING;
	return result;
}

// Gives the file its full size.
// @retail 0x3c0848
HRESULT c_cache::set_file_size()
{
	return client->file_set_size(file, count_all_blocks() * BLOCK);
}

// Packs, signs and writes one piece of the data. If it begins in the last block of the table, the copy of that block in memory
// is kept up to date.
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

// Starts to read the data of the record that cache_find has found.
// @retail 0x3c0936
HRESULT c_client::cache_read(c_cache *cache, c_cache_task *task, s_query *query)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->prepare(TASK_READ, 0, 0, query, 1);
	HRESULT result = task->start_read();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

// Starts to write a record as the latest one.
// @retail 0x3c0971
HRESULT c_client::cache_write_latest(c_cache *cache, c_cache_task *task, void *key, void *data)
{
	task->prepare(TASK_WRITE_LATEST, key, data, 0, 1);
	return task->start_write_latest();
}

// Starts to write the entry of the table.
// @retail 0x3c0990
HRESULT c_client::cache_write_key(c_cache *cache, c_cache_task *task, void *key)
{
	task->prepare(TASK_WRITE_KEY, key, 0, 0, 1);
	return task->start_write_key();
}

// Opens the file and starts to read its head. A new file gets its size and an empty head.
// @retail 0x3c09ad
HRESULT c_cache_task::start_open()
{
	HRESULT result = cache->open_file();
	if (FAILED(result))
		goto failed;
	if (GetLastError() == ERROR_ALREADY_EXISTS)
	{
		transfer = &cache->transfer;
		result = cache->read_head(transfer);
		if (SUCCEEDED(result))
		{
			state = STATE_READING;
			goto done;
		}
	}
	result = cache->set_file_size();
	if (FAILED(result))
		goto failed;
	prepare(TASK_FORMAT, 0, 0, 0, 1);
	result = start_format();
done:
	if (FAILED(result))
	{
failed:
		state = STATE_DONE;
		this->result = result;
	}
	if (state == STATE_DONE)
		transfer = 0;
	return result;
}

// Waits for the head and checks it; a bad file is made empty.
// @retail 0x3c0a56
HRESULT c_cache_task::run_open()
{
	if (state == STATE_DONE)
	{
		cache->busy = 0;
		return result;
	}
	result = client->task_continue(transfer);
	if (result != 0)
	{
		state = STATE_DONE;
		if (SUCCEEDED(result))
		{
			long bad = 0;
			if (FAILED(check_size(cache->block_count * BLOCK)) || FAILED(cache->check_file(&bad)) || bad != 0)
			{
				transfer = 0;
				prepare(TASK_FORMAT, 0, 0, 0, 1);
				start_format();
			}
		}
	}
	if (state == STATE_DONE)
	{
		release_cache();
		if (FAILED(result) && cache != 0)
		{
			cache->close();
			cache = 0;
		}
	}
	return result;
}

// Goes on with a record: after the data comes its entry in the table, then the latest entry.
// @retail 0x3c0af3
HRESULT c_cache_task::run_store()
{
	HRESULT error = 0;
	if (state == STATE_DONE)
	{
		cache->busy = 0;
		return result;
	}
	result = client->task_continue(transfer);
	if (result != 0 && SUCCEEDED(result))
	{
		transfer = 0;
		if (state == STATE_STORING_DATA)
		{
			if (save == 1)
			{
				transfer = (s_transfer *)&cache->task;
				error = client->cache_write_key(cache, &cache->task, key);
				if (SUCCEEDED(error))
				{
					result = 0;
					state = STATE_STORING_KEY;
				}
			}
			else
			{
				cache->enter_key(key);
				cache->set_latest(key, data);
				result = ONLINE_DONE;
				state = STATE_DONE;
			}
		}
		else if (state == STATE_STORING_KEY)
		{
			if (g_online_cache_kinds[cache->kind].latest != 0)
			{
				transfer = (s_transfer *)&cache->task;
				error = client->cache_write_latest(cache, &cache->task, key, data);
				if (SUCCEEDED(error))
				{
					result = 0;
					state = STATE_STORING_LATEST;
				}
			}
			else                      // twice only for the compiler: one condition for both gives other registers
				state = STATE_DONE;
		}
		else
			state = STATE_DONE;
		if (FAILED(error))
		{
			result = error;
			state = STATE_DONE;
		}
	}
	if (state == STATE_DONE)
		release_cache();
	return result;
}

// Writes a piece of the data. If it does not fill its blocks they are read first.
// @retail 0x3c0be2
HRESULT c_cache_task::start_part(c_range *part)
{
	HRESULT result;
	if (part->first_offset == 0 && part->last_offset == CONTENT - 1)
	{
		result = cache->write_part(part, (const byte **)&data, transfer);
		state = STATE_WRITING;
	}
	else
	{
		result = cache->read_part(part, transfer);
		state = STATE_READING;
	}
	return result;
}

// @retail 0x3c0c28
HRESULT c_cache_task::start_write_data()
{
	c_range part;
	cache->get_part(&part);
	cache->first_write = 1;
	transfer = &cache->transfer;
	HRESULT result = start_part(&part);
	if (FAILED(result))
	{
		this->result = result;
		state = STATE_DONE;
		transfer = 0;
	}
	return result;
}

// Writes the data piece by piece.
// @retail 0x3c0c8b
HRESULT c_cache_task::run_write_data()
{
	c_range part;
	if (state != STATE_DONE)
	{
		cache->get_part(&part);
		result = client->task_continue(transfer);
		if (result != 0)
		{
			if (FAILED(result))
				state = STATE_DONE;
			else
			{
				HRESULT error = check_size((part.last_block - part.first_block + 1) * BLOCK);
				if (SUCCEEDED(error))
				{
					transfer = 0;
					if (state == STATE_READING)
					{
						transfer = &cache->transfer;
						error = cache->write_part(&part, (const byte **)&data, transfer);
						if (SUCCEEDED(error))
						{
							result = 0;
							state = STATE_WRITING;
						}
					}
					else if (cache->next_part())
					{
						cache->get_part(&part);
						transfer = &cache->transfer;
						error = start_part(&part);
						if (SUCCEEDED(error))
							result = 0;
					}
					else
						state = STATE_DONE;
				}
				if (FAILED(error))
				{
					result = error;
					state = STATE_DONE;
				}
			}
		}
		if (state == STATE_DONE)
			transfer = 0;
	}
	return result;
}

// The linker folded this one with run_save.
HRESULT c_cache_task::run_format()
{
	if (state != STATE_DONE)
	{
		result = client->task_continue(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = check_size(cache->block_count * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			release_cache();
	}
	return result;
}

// Run of all tasks of the cache files.
// @retail 0x3c0d98
HRESULT c_client::cache_task_run(c_cache_task *task)
{
	HRESULT result = 0;
	switch (task->kind)
	{
	case TASK_OPEN: result = task->run_open(); break;
	case TASK_STORE: result = task->run_store(); break;
	case TASK_SAVE: result = task->run_save(); break;
	case TASK_READ: result = task->run_read(); break;
	case TASK_FORMAT: result = task->run_format(); break;
	case TASK_SAVE_AND_CLOSE: result = task->run_save_and_close(); break;
	case TASK_WRITE_DATA: result = task->run_write_data(); break;
	case TASK_WRITE_KEY: result = task->run_write_key(); break;
	case TASK_WRITE_LATEST: result = task->run_write_latest(); break;
	}
	return result;
}

// Starts to write the data of a record.
// @retail 0x3c0e11
HRESULT c_client::cache_write_data(c_cache *cache, c_cache_task *task, void *data)
{
	task->prepare(TASK_WRITE_DATA, 0, data, 0, 1);
	cache->find_data_place();
	return task->start_write_data();
}

// Fills in a task.
// @retail 0x3c0e3b
void c_cache_task::init_cache_task(c_cache *cache, void *event, c_client *client)
{
	memset(this, 0, sizeof(*this));
	this->cache = cache;
	this->client = client;
	client->task_init(this);
	run = &c_client::cache_task_run;
	cleanup = &c_client::cache_task_free;
	this->event = event;
}

// Looks for the place of the record and starts with its data, or with its entry in the table if there are none. If it need not
// be saved now it is done at once.
// @retail 0x3c0e75
HRESULT c_cache_task::start_store()
{
	HRESULT error = 0;
	s_query query;
	memset(&query, 0, sizeof(query));
	query.key = key;
	memset(&cache->range, 0, sizeof(cache->range));
	if (!cache->find_latest(0, &query))
		cache->find_key(0, &query, 1);
	transfer = (s_transfer *)&cache->task;
	if (g_online_cache_kinds[cache->kind].data_size != 0)
	{
		error = client->cache_write_data(cache, &cache->task, data);
		state = STATE_STORING_DATA;
	}
	else if (save == 1)
	{
		error = client->cache_write_key(cache, &cache->task, key);
		state = STATE_STORING_KEY;
	}
	else
	{
		cache->enter_key(key);
		cache->set_latest(key, data);
		result = ONLINE_DONE;
		state = STATE_DONE;
		if (cache->event != 0)
			function_2d61cb(cache->event);
	}
	if (FAILED(error))
	{
		result = error;
		state = STATE_DONE;
	}
	if (state == STATE_DONE)
		transfer = 0;
	return error;
}

// Sets up a cache and the memory for its head and table.
// @retail 0x3c0f67
HRESULT c_cache::init_cache(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, c_client *client)
{
	HRESULT result = 0;
	file = (void *)-1;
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

// Opens the cache file of a kind; the task that comes back has to run until the head is read.
// @retail 0x3c0ff8
HRESULT c_client::cache_open(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, long pooled, c_cache **out, c_cache_task **out_task)
{
	HRESULT result;
	c_cache_task *task = 0;
	*out = 0;
	*out_task = 0;
	c_cache *cache = (c_cache *)(pooled != 0 ? heap_allocate_cleared(sizeof(c_cache), TAG_CACHE) : memory_allocate_cleared(sizeof(c_cache), TAG_CACHE));
	caches[kind] = cache;
	if (cache == 0)
		result = E_OUTOFMEMORY;
	else
	{
		cache->pooled = pooled;
		result = cache->init_cache(kind, compare, event, this);
		if (FAILED(result))
			goto done;
		task = (c_cache_task *)(pooled != 0 ? heap_allocate(sizeof(c_cache_task), TAG_TASK) : memory_allocate(sizeof(c_cache_task), TAG_TASK));
		if (task == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		task->init_cache_task(cache, event, this);
		task->pooled = pooled;
		cache->open_task = task;
		result = task->start_open();
done:
		if (FAILED(result))
		{
			cache->close();
			if (task != 0)
			{
				if (pooled != 0)
					heap_free(task);
				else
					memory_free(task, TAG_TASK);
			}
		}
		else
		{
			cache->busy = 1;
			*out_task = task;
			*out = cache;
		}
	}
	return result;
}

// Starts to store a record. On wish the entry in the table stays in memory until cache_save.
// @retail 0x3c10f5
HRESULT c_client::cache_store(c_cache *cache, c_cache_task *task, void *key, void *data, long save)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->prepare(TASK_STORE, key, data, 0, save);
	HRESULT result = task->start_store();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}
