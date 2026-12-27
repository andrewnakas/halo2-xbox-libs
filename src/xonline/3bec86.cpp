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
	void function_3bed09(dword count);
	void function_3bed39(dword count);
	void function_3bed58(dword blocks);
	void function_3bed83(dword blocks);
};
// @symbol ??0c_range@@QAE@ABU0@@Z 0x3becaf
// @symbol ??4c_range@@QAEAAU0@ABU0@@Z 0x3becda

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

	void function_3bedb1(dword kind, void *key, void *data, s_query *query, long save);
	HRESULT function_3bede1(dword size);
	void function_3bee0f();
	void function_3bee1f();
	HRESULT function_3bf6d2();
	HRESULT run_save_3bf751();
	HRESULT run_format_3bf751();
	HRESULT function_3bf79f();
	HRESULT function_3bf82d();
	HRESULT function_3bf887();
	HRESULT function_3bf8d7();
	HRESULT function_3bf91d(long rest);
	HRESULT function_3c05d9();
	HRESULT function_3c060e();
	HRESULT function_3c06f6();
	HRESULT function_3c077d();
	HRESULT function_3c0813();
	HRESULT function_3c09ad();
	HRESULT function_3c0a56();
	HRESULT function_3c0af3();
	HRESULT function_3c0be2(c_range *part);
	HRESULT function_3c0c28();
	HRESULT function_3c0c8b();
	void function_3c0e3b(c_cache *cache, void *event, c_client *client);
	HRESULT function_3c0e75();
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

	void function_3bee68();
	long function_3beed3(dword index);
	long function_3bef50(dword index);
	long function_3bf00a();
	void function_3bf0bb(byte *data, dword first, dword last);
	dword function_3bf115(dword size);
	void function_3bf12b();
	void function_3bf1c1(c_range *part);
	void function_3bf20a(const byte *data, const c_range *place, dword size, void *out);
	const byte *function_3bf263(const byte *from, const c_range *place, byte *data);
	dword function_3bf2d9(s_query *query, long rest);
	HRESULT function_3bf31b(s_query *query);
	HRESULT function_3bf475(s_query *query, long rest);
	void function_3bf537(byte *data, c_range *place);
	void function_3bf57d(byte *data, c_range *place);
	long function_3bf5a5(const void *key, const void *entry_key);
	void function_3bf94e();
	HRESULT function_3bfa36();
	dword function_3bfba2();
	HRESULT function_3bfbf0(long *bad);
	long function_3bfcdd(long copy_key, s_query *query);
	long function_3bfe71(long copy_key, s_query *query, long from_start);
	HRESULT function_3c002a(c_range *part, s_transfer *transfer);
	const byte *function_3c007a(const byte *data, c_range *place, dword blocks, long last, byte *out);
	void function_3c012b(const void *key);
	HRESULT function_3c018c(const void *key, s_transfer *transfer);
	HRESULT function_3c01f3(s_query *query, s_transfer *transfer);
	HRESULT function_3c02af(s_query *query, s_transfer *transfer);
	void function_3c030e(const void *key, const void *data);
	void function_3c03e8();
	HRESULT function_3c0848();
	__forceinline long next_part()
	{
		if (range.last_block - range.first_block < BUFFER_BLOCKS)
			return 0;
		range.first_block += BUFFER_BLOCKS;
		range.first_offset = 0;
		return 1;
	}
	HRESULT function_3c0864(c_range *part, const byte **data, s_transfer *transfer);
	HRESULT function_3c0f67(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, c_client *client);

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

	HRESULT function_3bec86(c_cache *cache, long (__stdcall *compare)(const void *, const void *));
	c_cache_task *function_3beca2(c_cache *cache);
	HRESULT function_3bf5de(dword kind);
	HRESULT function_3bf685(c_cache *cache);
	void function_3bf6a3(c_cache_task *task);
	HRESULT function_3c0452(c_cache *cache, c_cache_task *task);
	HRESULT function_3c048b(c_cache *cache, s_query *query);
	HRESULT function_3c04ed(c_cache *cache, s_query *query);
	HRESULT function_3c0540(c_cache *cache, s_query *query);
	HRESULT function_3c0596(c_cache *cache, c_cache_task *task);
	HRESULT function_3c0936(c_cache *cache, c_cache_task *task, s_query *query);
	HRESULT function_3c0971(c_cache *cache, c_cache_task *task, void *key, void *data);
	HRESULT function_3c0990(c_cache *cache, c_cache_task *task, void *key);
	HRESULT function_3c0d98(c_cache_task *task);
	HRESULT function_3c0e11(c_cache *cache, c_cache_task *task, void *data);
	HRESULT function_3c0ff8(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, long pooled, c_cache **out, c_cache_task **task);
	HRESULT function_3c10f5(c_cache *cache, c_cache_task *task, void *key, void *data, long save);

	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void *function_3c20e5(dword size, dword tag);
	void *function_3c20f9(dword size, dword tag);
	void function_3c210d(void *);
	HRESULT function_3c2195(s_transfer *transfer, long read);
	void function_3c21f5(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT function_3c224d(s_transfer *transfer, dword *size, byte **data);
	HRESULT function_3c817c(void *file, dword size);
	__forceinline HRESULT write(s_transfer *transfer);
};

void __stdcall function_2d61cb(void *event);
void __stdcall XcHMAC_2d6f96(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *digest);
int __cdecl function_3c1133(char *out, dword size, const char *format, ...);
extern const s_cache_kind data_56bab0[13];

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
	return whole_blocks(data_56bab0[kind].data_size + 2);
}

__forceinline long is_signed(const byte *data, dword index)
{
	byte digest[20];
	XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), data + index * BLOCK, CONTENT, 0, 0, digest);
	return memcmp(digest, data + index * BLOCK + CONTENT, BLOCK - CONTENT) == 0;
}

HRESULT c_client::function_3bec86(c_cache *cache, long (__stdcall *compare)(const void *, const void *))
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
		cache->compare = compare;
	return result;
}

c_cache_task *c_client::function_3beca2(c_cache *cache)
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

void c_range::function_3bed09(dword count)
{
	first_offset += count;
	while (first_offset >= CONTENT)
	{
		first_offset -= CONTENT;
		first_block++;
	}
	size -= count;
}

void c_range::function_3bed39(dword count)
{
	if (count > last_offset)
	{
		last_offset += CONTENT;
		last_block--;
	}
	last_offset -= count;
	size -= count;
}

void c_range::function_3bed58(dword blocks)
{
	last_block -= first_block;
	first_block = 0;
	last_block -= blocks;
	first_offset = 0;
	size = last_block * CONTENT + last_offset + 1;
}

void c_range::function_3bed83(dword blocks)
{
	last_block -= first_block;
	first_block = 0;
	size += (blocks - last_block) * CONTENT - last_offset - 1;
	last_block = blocks - 1;
	last_offset = CONTENT - 1;
}

void c_cache_task::function_3bedb1(dword kind, void *key, void *data, s_query *query, long save)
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

HRESULT c_cache_task::function_3bede1(dword size)
{
	dword done = 0;
	HRESULT result = client->function_3c224d(transfer, &done, 0);
	if (SUCCEEDED(result) && done != size)
		result = E_FAIL;
	return result;
}

void c_cache_task::function_3bee0f()
{
	transfer = 0;
	if (cache != 0)
		cache->busy = 0;
}

void c_cache_task::function_3bee1f()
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
					result = client->function_3b065b(wait);
				while (result == 0);
			}
		}
		cache->busy = 0;
	}
}

void c_cache::function_3bee68()
{
	if (file != (void *)-1)
		CloseHandle(file);
	if (blocks != 0)
	{
		if (pooled != 0)
			client->function_3c210d(blocks);
		else
			client->function_3c20d2(blocks, TAG_BLOCKS);
	}
	client->caches[kind] = 0;
	if (pooled != 0)
		client->function_3c210d(this);
	else
		client->function_3c20d2(this, TAG_CACHE);
}

long c_cache::function_3beed3(dword index)
{
	if (index < head->latest)
	{
		range.set((data_56bab0[kind].key_size + data_56bab0[kind].data_size + LATEST_EXTRA) * index + sizeof(s_cache_head), data_56bab0[kind].key_size + data_56bab0[kind].data_size + LATEST_EXTRA, index);
		return 1;
	}
	return 0;
}

long c_cache::function_3bef50(dword index)
{
	if (index < head->entries)
	{
		dword size = data_56bab0[kind].key_size + KEY_AT;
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

long c_cache::function_3bf00a()
{
	if (entry < head->entries)
	{
		dword start = contents_size(kind) * entry + contents;
		range.set(start, contents_size(kind), entry);
		return 1;
	}
	return 0;
}

void c_cache::function_3bf0bb(byte *data, dword first, dword last)
{
	for (dword i = first; i <= last; i++)
	{
		byte digest[20];
		XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), data + i * BLOCK, CONTENT, 0, 0, digest);
		memcpy(data + i * BLOCK + CONTENT, digest, BLOCK - CONTENT);
	}
}

dword c_cache::function_3bf115(dword size)
{
	size--;
	dword count = size / CONTENT;
	if (size % CONTENT != 0)
		count++;
	return count;
}

void c_cache::function_3bf12b()
{
	dword size = data_56bab0[kind].key_size + KEY_AT;
	table = (data_56bab0[kind].data_size + data_56bab0[kind].key_size + LATEST_EXTRA) * data_56bab0[kind].latest + sizeof(s_cache_head);
	dword room = CONTENT - table % CONTENT;
	if (room < size)
	{
		table += room;
		room = CONTENT;
	}
	contents = table;
	dword left = data_56bab0[kind].entries * size;
	while (left > room)
	{
		contents += room;
		left -= room - room % size;
		room = CONTENT;
	}
	contents += room;
}

void c_cache::function_3bf1c1(c_range *part)
{
	*part = range;
	if (part->last_block - part->first_block >= BUFFER_BLOCKS)
	{
		part->last_block = part->first_block + 3;
		part->last_offset = CONTENT - 1;
	}
	part->size = (part->last_block - part->first_block) * CONTENT - part->first_offset + part->last_offset + 1;
}

void c_cache::function_3bf20a(const byte *data, const c_range *place, dword size, void *out)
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

const byte *c_cache::function_3bf263(const byte *from, const c_range *place, byte *data)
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

dword c_cache::function_3bf2d9(s_query *query, long rest)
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

HRESULT c_cache::function_3bf31b(s_query *query)
{
	c_range place(range);
	byte *out = query->data;
	HRESULT result = 0;
	byte first, last;
	if (range.last_block - range.first_block >= BUFFER_BLOCKS)
	{
		place.function_3bed83(query->data_size / BLOCK);
		function_3bf20a(out, &place, 1, &first);
		place.function_3bed09(1);
		function_3bf20a(out, &place, place.size, out);
		out += place.size;
		place = range;
		place.function_3bed58(query->data_size / BLOCK);
		function_3bf20a(buffer, &place, (query->data_size + 1) % CONTENT + place.last_block * CONTENT, out);
		place.function_3bed09(place.size - 1);
		function_3bf20a(buffer, &place, 1, &last);
	}
	else
	{
		place.last_block -= place.first_block;
		place.first_block = 0;
		function_3bf20a(buffer, &place, 1, &first);
		place.function_3bed09(1);
		function_3bf20a(buffer, &place, query->data_size, out);
		place.function_3bed09(place.size - 1);
		function_3bf20a(buffer, &place, 1, &last);
	}
	if (last != first || first != mark)
	{
		query->found = 0;
		result = E_FAIL;
	}
	return result;
}

HRESULT c_cache::function_3bf475(s_query *query, long rest)
{
	c_range place(range);
	byte *data = buffer;
	if (range.last_block - range.first_block >= BUFFER_BLOCKS)
	{
		if (rest == 0)
		{
			place.function_3bed83(query->data_size / BLOCK);
			data = query->data;
		}
		else
			place.function_3bed58(query->data_size / BLOCK);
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

void c_cache::function_3bf537(byte *data, c_range *place)
{
	mark = data[place->first_block * BLOCK + place->first_offset] + 1;
	if (mark == EMPTY)
		mark = EMPTY + 1;
	data[place->first_block * BLOCK + place->first_offset] = mark;
	place->function_3bed09(1);
}

void c_cache::function_3bf57d(byte *data, c_range *place)
{
	data[place->last_block * BLOCK + place->last_offset] = mark;
	place->function_3bed39(1);
}

long c_cache::function_3bf5a5(const void *key, const void *entry_key)
{
	if (compare == 0)
	{
		int difference = memcmp(key, entry_key, data_56bab0[kind].compared);
		return difference == 0;
	}
	return compare(key, entry_key);
}

HRESULT c_client::function_3bf5de(dword kind)
{
	HRESULT result = 0;
	c_cache **cache = &caches[kind];
	if (*cache != 0)
	{
		(*cache)->function_3bee68();
		*cache = 0;
	}
	char path[100];
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	function_3c1133(path, sizeof(path), "\\Device\\Harddisk0\\partition1\\CACHE%.4s\\LocalCache%02d.bin", suffix(), kind);
	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, 0, 0);
	NTSTATUS status = NtDeleteFile(&attributes);
	if (status < 0)
		result = HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
	return result;
}

HRESULT c_client::function_3bf685(c_cache *cache)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
		cache->function_3bee68();
	return result;
}

void c_client::function_3bf6a3(c_cache_task *task)
{
	task->function_3bee1f();
	if (task->pooled != 0)
		function_3c210d(task);
	else
		function_3c20d2(task, TAG_TASK);
}

__forceinline HRESULT c_client::write(s_transfer *transfer)
{
	return function_3c2195(transfer, 0);
}

// signs the first blocks and writes them
__forceinline HRESULT c_cache::write_blocks(dword count, s_transfer *transfer)
{
	s_large position;
	position.low = 0;
	position.high = 0;
	function_3bf0bb(blocks, 0, count - 1);
	client->function_3c21f5(file, blocks, count * BLOCK, position, event, transfer);
	return client->write(transfer);
}

__forceinline HRESULT c_cache::read_head(s_transfer *transfer)
{
	client->function_3c21f5(file, blocks, block_count * BLOCK, at_position(0), event, transfer);
	return client->function_3c2195(transfer, 1);
}

HRESULT c_cache_task::function_3bf6d2()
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

HRESULT c_cache_task::run_save_3bf751()
{
	if (state != STATE_DONE)
	{
		result = client->function_3b065b(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = function_3bede1(cache->block_count * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			function_3bee0f();
	}
	return result;
}

HRESULT c_cache_task::function_3bf79f()
{
	transfer = &cache->transfer;
	HRESULT result = cache->write_blocks(cache->block_count, transfer);
	if (FAILED(result))
	{
		cache->function_3bee68();
		cache = 0;
		state = STATE_DONE;
		this->result = result;
		transfer = 0;
	}
	else
		state = STATE_WRITING;
	return result;
}

HRESULT c_cache_task::function_3bf82d()
{
	if (state != STATE_DONE)
	{
		result = client->function_3b065b(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = function_3bede1(cache->block_count * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
		{
			function_3bee0f();
			cache->function_3bee68();
			cache = 0;
		}
	}
	return result;
}

HRESULT c_cache_task::function_3bf887()
{
	if (state != STATE_DONE)
	{
		result = client->function_3b065b(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = function_3bede1(cache->function_3bf115(cache->table) * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			transfer = 0;
	}
	return result;
}

HRESULT c_cache_task::function_3bf8d7()
{
	if (state != STATE_DONE)
	{
		result = client->function_3b065b(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = function_3bede1(BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			transfer = 0;
	}
	return result;
}

HRESULT c_cache_task::function_3bf91d(long rest)
{
	HRESULT result = function_3bede1(cache->function_3bf2d9(query, rest));
	if (SUCCEEDED(result))
		result = cache->function_3bf475(query, rest);
	return result;
}

void c_cache::function_3bf94e()
{
	memset(blocks, 0, block_count * BLOCK);
	head->entries = data_56bab0[kind].entries;
	head->latest = data_56bab0[kind].latest;
	head->key_size = data_56bab0[kind].key_size;
	head->compared = data_56bab0[kind].compared;
	head->data_size = data_56bab0[kind].data_size;
	head->next_age = 1;
	dword i;
	for (i = 0; i < head->latest; i++)
	{
		function_3beed3(i);
		blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	}
	for (i = 0; i < head->entries; i++)
	{
		function_3bef50(i);
		blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	}
}

HRESULT c_cache::function_3bfa36()
{
	HRESULT result = 0;
	NTSTATUS status;
	char path[100];
	IO_STATUS_BLOCK io;
	HANDLE directory;
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	function_3c1133(path, sizeof(path), "\\Device\\Harddisk0\\partition1\\CACHE%.4s\\LocalCache%02d.bin", client->suffix(), kind);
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
				function_3c1133(folder, sizeof(folder), "\\Device\\Harddisk0\\partition1\\CACHE%.4s\\", client->suffix());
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

dword c_cache::function_3bfba2()
{
	dword size = contents;
	if (data_56bab0[kind].data_size != 0)
		size += contents_size(kind) * data_56bab0[kind].entries;
	return function_3bf115(size);
}

HRESULT c_cache::function_3bfbf0(long *bad)
{
	*bad = 1;
	dword present = GetFileSize(file, 0);
	dword size = function_3bfba2() * BLOCK;
	if (present != size)
		return client->function_3c817c(file, size);
	if (head->entries == data_56bab0[kind].entries && head->latest == data_56bab0[kind].latest
		&& head->key_size == data_56bab0[kind].key_size && head->compared == data_56bab0[kind].compared
		&& head->data_size == data_56bab0[kind].data_size)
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

long c_cache::function_3bfcdd(long copy_key, s_query *query)
{
	void *key = query->key;
	byte *found = buffer;
	query->found = 0;
	if (data_56bab0[kind].latest == 0)
		return 0;
	function_3beed3(0);
	if ((blocks + range.first_block * BLOCK)[range.first_offset] != EMPTY)
	{
		function_3bf20a(blocks, &range, data_56bab0[kind].key_size + KEY_AT, found);
		found += KEY_AT;
		query->found = function_3bf5a5(key, found);
		if (query->found != 0)
		{
			byte first, last;
			if (copy_key != 0)
				memcpy(query->key, found, data_56bab0[kind].key_size);
			function_3bf20a(blocks, &range, 1, &first);
			range.function_3bed09(1);
			function_3bf20a(blocks, &range, 4, &entry);
			query->pending = 1;
			range.function_3bed09(data_56bab0[kind].key_size + 4);
			if (data_56bab0[kind].data_size > 0)
			{
				if (query->data != 0)
				{
					function_3bf20a(blocks, &range, query->data_size, query->data);
					query->pending = 0;
				}
			}
			else
				query->pending = 0;
			range.function_3bed09(data_56bab0[kind].data_size);
			function_3bf20a(blocks, &range, 1, &last);
			if (first != last)
			{
				query->found = 0;
				function_3beed3(0);
				blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
			}
		}
	}
	is_latest = query->found;
	return query->found;
}

long c_cache::function_3bfe71(long copy_key, s_query *query, long from_start)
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
	for (dword i = entry; i < data_56bab0[kind].entries && query->found == 0; i++)
	{
		function_3bef50(i);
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
			function_3bf20a(blocks, &range, data_56bab0[kind].key_size + KEY_AT, here);
			byte *here_key = here + KEY_AT;
			query->found = function_3bf5a5(key, here_key);
			if (query->found != 0)
			{
				entry = range.index;
				if (copy_key != 0)
					memcpy(query->key, here_key, data_56bab0[kind].key_size);
				query->pending = data_56bab0[kind].data_size > 0;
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

HRESULT c_cache::function_3c002a(c_range *part, s_transfer *transfer)
{
	client->function_3c21f5(file, buffer, (part->last_block - part->first_block + 1) * BLOCK, at_position(part->first_block * BLOCK), event, transfer);
	return client->function_3c2195(transfer, 1);
}

const byte *c_cache::function_3c007a(const byte *data, c_range *place, dword blocks, long last, byte *out)
{
	long first = 0;
	if (first_write != 0)
	{
		function_3bf537(out, place);
		first_write = 0;
		first = 1;
	}
	if (last != 0 && range.last_block - range.first_block < blocks)
	{
		function_3bf57d(out, place);
		if (first != 0)
		{
			memset(out + 1, 0, place->size);
			place->size = data_56bab0[kind].data_size % (4u * CONTENT);
		}
		else
		{
			memset(out, 0, place->size);
			place->size = (data_56bab0[kind].data_size + 1) % (4u * CONTENT);
		}
	}
	return function_3bf263(data, place, out);
}

void c_cache::function_3c012b(const void *key)
{
	function_3bef50(entry);
	byte *to = blocks + range.first_block * BLOCK + range.first_offset;
	to[0] = mark;
	memcpy(to + KEY_AT, key, data_56bab0[kind].key_size);
	dword age = head->next_age++;
	*(dword *)(to + 1) = age;
}

HRESULT c_cache::function_3c018c(const void *key, s_transfer *transfer)
{
	function_3c012b(key);
	function_3bf0bb(blocks, range.first_block, range.last_block);
	client->function_3c21f5(file, blocks + range.first_block * BLOCK, BLOCK, at_position(range.first_block * BLOCK), event, transfer);
	return client->function_3c2195(transfer, 0);
}

HRESULT c_cache::function_3c01f3(s_query *query, s_transfer *transfer)
{
	byte *data = buffer;
	function_3bef50(entry);
	function_3bf20a(blocks, &range, data_56bab0[kind].key_size + KEY_AT, data);
	if (!function_3bf5a5(query->key, data + KEY_AT))
		return E_FAIL;
	mark = data[0];
	function_3bf00a();
	dword position = range.first_block * BLOCK;
	dword count = range.last_block - range.first_block;
	if (count >= 4)
	{
		data = query->data;
		count = query->data_size / BLOCK;
	}
	else
		count++;
	client->function_3c21f5(file, data, count * BLOCK, at_position(position), event, transfer);
	return client->function_3c2195(transfer, 1);
}

HRESULT c_cache::function_3c02af(s_query *query, s_transfer *transfer)
{
	client->function_3c21f5(file, buffer, (range.last_block - range.first_block - query->data_size / BLOCK + 1) * BLOCK,
		at_position((range.first_block + query->data_size / BLOCK) * BLOCK), event, transfer);
	return client->function_3c2195(transfer, 1);
}

void c_cache::function_3c030e(const void *key, const void *data)
{
	if (data_56bab0[kind].latest == 0)
		return;
	function_3beed3(0);
	c_range *place = &range;
	byte *to = blocks + place->first_block * BLOCK + place->first_offset;
	function_3bf537(blocks, &range);
	*(dword *)(to + 1) = entry;
	range.function_3bed09(4);
	range.size = data_56bab0[kind].key_size;
	function_3bf263((const byte *)key, &range, blocks);
	if (data != 0)
	{
		range.function_3bed09(data_56bab0[kind].key_size);
		range.size = data_56bab0[kind].data_size + 1;
		function_3bf57d(blocks, &range);
		function_3bf263((const byte *)data, &range, blocks);
	}
	else
	{
		range.function_3bed09(data_56bab0[kind].data_size);
		function_3bf57d(blocks, &range);
	}
}

void c_cache::function_3c03e8()
{
	function_3bef50(entry);
	blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	if (data_56bab0[kind].latest != 0 && is_latest != 0)
	{
		function_3beed3(0);
		blocks[range.first_block * BLOCK + range.first_offset] = EMPTY;
	}
	entry = data_56bab0[kind].entries;
}

HRESULT c_client::function_3c0452(c_cache *cache, c_cache_task *task)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->function_3bedb1(TASK_SAVE, 0, 0, 0, 1);
	HRESULT result = task->function_3bf6d2();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

HRESULT c_client::function_3c048b(c_cache *cache, s_query *query)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
	{
		cache->busy = 1;
		if (!cache->function_3bfcdd(1, query))
			cache->function_3bfe71(1, query, 1);
		if (query->found != 0 && query->pending == 0)
			cache->function_3c030e(query->key, query->data);
		cache->busy = 0;
	}
	return result;
}

HRESULT c_client::function_3c04ed(c_cache *cache, s_query *query)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
	{
		cache->busy = 1;
		cache->function_3bfe71(1, query, 0);
		if (query->found != 0 && query->pending == 0)
			cache->function_3c030e(query->key, query->data);
		cache->busy = 0;
	}
	return result;
}

HRESULT c_client::function_3c0540(c_cache *cache, s_query *query)
{
	HRESULT result = 0;
	if (cache->busy != 0)
		result = E_FAIL;
	else
	{
		cache->busy = 1;
		long found = cache->function_3bfcdd(0, query);
		if (found == 0)
			found = cache->function_3bfe71(0, query, 1);
		if (found != 0)
			cache->function_3c03e8();
		cache->busy = 0;
	}
	return result;
}

HRESULT c_client::function_3c0596(c_cache *cache, c_cache_task *task)
{
	if (cache->busy != 0)
	{
		while (function_3b065b(task) == 0)
			;
	}
	task->function_3bedb1(TASK_SAVE_AND_CLOSE, 0, 0, 0, 1);
	HRESULT result = task->function_3bf79f();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

HRESULT c_cache_task::function_3c05d9()
{
	transfer = &cache->transfer;
	HRESULT result = cache->function_3c01f3(query, transfer);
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

HRESULT c_cache_task::function_3c060e()
{
	HRESULT error = 0;
	if (state != STATE_DONE)
	{
		result = client->function_3b065b(transfer);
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
						error = function_3bf91d(0);
						if (FAILED(error))
							goto bad;
						transfer = &cache->transfer;
						error = cache->function_3c02af(query, transfer);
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
					error = function_3bf91d(1);
					if (FAILED(error))
						goto bad;
					error = cache->function_3bf31b(query);
					if (FAILED(error))
					{
bad:
						cache->function_3c03e8();
					}
					else
						cache->function_3c030e(query->key, query->data);
				}
				if (FAILED(error))
				{
					result = error;
					state = STATE_DONE;
				}
			}
		}
		if (state == STATE_DONE)
			function_3bee0f();
	}
	return result;
}

HRESULT c_cache_task::function_3c06f6()
{
	cache->function_3bf94e();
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

HRESULT c_cache_task::function_3c077d()
{
	cache->function_3c030e(key, data);
	transfer = &cache->transfer;
	HRESULT result = cache->write_blocks(cache->function_3bf115(cache->table), transfer);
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

HRESULT c_cache_task::function_3c0813()
{
	transfer = &cache->transfer;
	HRESULT result = cache->function_3c018c(key, transfer);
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

HRESULT c_cache::function_3c0848()
{
	return client->function_3c817c(file, function_3bfba2() * BLOCK);
}

HRESULT c_cache::function_3c0864(c_range *part, const byte **data, s_transfer *transfer)
{
	s_large position;
	position.low = part->first_block * BLOCK;
	position.high = 0;
	dword count = part->last_block - part->first_block + 1;
	c_range place(*part);
	place.last_block -= place.first_block;
	place.first_block = 0;
	*data = function_3c007a(*data, &place, BUFFER_BLOCKS, 1, buffer);
	if (part->first_block == block_count - 1)
		memcpy(blocks + part->first_block * BLOCK + part->first_offset, buffer + part->first_offset, CONTENT - part->first_offset);
	function_3bf0bb(buffer, 0, count - 1);
	client->function_3c21f5(file, buffer, count * BLOCK, position, event, transfer);
	return client->write(transfer);
}

HRESULT c_client::function_3c0936(c_cache *cache, c_cache_task *task, s_query *query)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->function_3bedb1(TASK_READ, 0, 0, query, 1);
	HRESULT result = task->function_3c05d9();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

HRESULT c_client::function_3c0971(c_cache *cache, c_cache_task *task, void *key, void *data)
{
	task->function_3bedb1(TASK_WRITE_LATEST, key, data, 0, 1);
	return task->function_3c077d();
}

HRESULT c_client::function_3c0990(c_cache *cache, c_cache_task *task, void *key)
{
	task->function_3bedb1(TASK_WRITE_KEY, key, 0, 0, 1);
	return task->function_3c0813();
}

HRESULT c_cache_task::function_3c09ad()
{
	HRESULT result = cache->function_3bfa36();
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
	result = cache->function_3c0848();
	if (FAILED(result))
		goto failed;
	function_3bedb1(TASK_FORMAT, 0, 0, 0, 1);
	result = function_3c06f6();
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

HRESULT c_cache_task::function_3c0a56()
{
	if (state == STATE_DONE)
	{
		cache->busy = 0;
		return result;
	}
	result = client->function_3b065b(transfer);
	if (result != 0)
	{
		state = STATE_DONE;
		if (SUCCEEDED(result))
		{
			long bad = 0;
			if (FAILED(function_3bede1(cache->block_count * BLOCK)) || FAILED(cache->function_3bfbf0(&bad)) || bad != 0)
			{
				transfer = 0;
				function_3bedb1(TASK_FORMAT, 0, 0, 0, 1);
				function_3c06f6();
			}
		}
	}
	if (state == STATE_DONE)
	{
		function_3bee0f();
		if (FAILED(result) && cache != 0)
		{
			cache->function_3bee68();
			cache = 0;
		}
	}
	return result;
}

HRESULT c_cache_task::function_3c0af3()
{
	HRESULT error = 0;
	if (state == STATE_DONE)
	{
		cache->busy = 0;
		return result;
	}
	result = client->function_3b065b(transfer);
	if (result != 0 && SUCCEEDED(result))
	{
		transfer = 0;
		if (state == STATE_STORING_DATA)
		{
			if (save == 1)
			{
				transfer = (s_transfer *)&cache->task;
				error = client->function_3c0990(cache, &cache->task, key);
				if (SUCCEEDED(error))
				{
					result = 0;
					state = STATE_STORING_KEY;
				}
			}
			else
			{
				cache->function_3c012b(key);
				cache->function_3c030e(key, data);
				result = ONLINE_DONE;
				state = STATE_DONE;
			}
		}
		else if (state == STATE_STORING_KEY)
		{
			if (data_56bab0[cache->kind].latest != 0)
			{
				transfer = (s_transfer *)&cache->task;
				error = client->function_3c0971(cache, &cache->task, key, data);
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
		function_3bee0f();
	return result;
}

HRESULT c_cache_task::function_3c0be2(c_range *part)
{
	HRESULT result;
	if (part->first_offset == 0 && part->last_offset == CONTENT - 1)
	{
		result = cache->function_3c0864(part, (const byte **)&data, transfer);
		state = STATE_WRITING;
	}
	else
	{
		result = cache->function_3c002a(part, transfer);
		state = STATE_READING;
	}
	return result;
}

HRESULT c_cache_task::function_3c0c28()
{
	c_range part;
	cache->function_3bf1c1(&part);
	cache->first_write = 1;
	transfer = &cache->transfer;
	HRESULT result = function_3c0be2(&part);
	if (FAILED(result))
	{
		this->result = result;
		state = STATE_DONE;
		transfer = 0;
	}
	return result;
}

HRESULT c_cache_task::function_3c0c8b()
{
	c_range part;
	if (state != STATE_DONE)
	{
		cache->function_3bf1c1(&part);
		result = client->function_3b065b(transfer);
		if (result != 0)
		{
			if (FAILED(result))
				state = STATE_DONE;
			else
			{
				HRESULT error = function_3bede1((part.last_block - part.first_block + 1) * BLOCK);
				if (SUCCEEDED(error))
				{
					transfer = 0;
					if (state == STATE_READING)
					{
						transfer = &cache->transfer;
						error = cache->function_3c0864(&part, (const byte **)&data, transfer);
						if (SUCCEEDED(error))
						{
							result = 0;
							state = STATE_WRITING;
						}
					}
					else if (cache->next_part())
					{
						cache->function_3bf1c1(&part);
						transfer = &cache->transfer;
						error = function_3c0be2(&part);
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

// the linker folded this one with run_save_3bf751
HRESULT c_cache_task::run_format_3bf751()
{
	if (state != STATE_DONE)
	{
		result = client->function_3b065b(transfer);
		if (result != 0)
		{
			state = STATE_DONE;
			if (SUCCEEDED(result))
			{
				HRESULT error = function_3bede1(cache->block_count * BLOCK);
				if (FAILED(error))
					result = error;
			}
		}
		if (state == STATE_DONE)
			function_3bee0f();
	}
	return result;
}

HRESULT c_client::function_3c0d98(c_cache_task *task)
{
	HRESULT result = 0;
	switch (task->kind)
	{
	case TASK_OPEN: result = task->function_3c0a56(); break;
	case TASK_STORE: result = task->function_3c0af3(); break;
	case TASK_SAVE: result = task->run_save_3bf751(); break;
	case TASK_READ: result = task->function_3c060e(); break;
	case TASK_FORMAT: result = task->run_format_3bf751(); break;
	case TASK_SAVE_AND_CLOSE: result = task->function_3bf82d(); break;
	case TASK_WRITE_DATA: result = task->function_3c0c8b(); break;
	case TASK_WRITE_KEY: result = task->function_3bf8d7(); break;
	case TASK_WRITE_LATEST: result = task->function_3bf887(); break;
	}
	return result;
}

HRESULT c_client::function_3c0e11(c_cache *cache, c_cache_task *task, void *data)
{
	task->function_3bedb1(TASK_WRITE_DATA, 0, data, 0, 1);
	cache->function_3bf00a();
	return task->function_3c0c28();
}

void c_cache_task::function_3c0e3b(c_cache *cache, void *event, c_client *client)
{
	memset(this, 0, sizeof(*this));
	this->cache = cache;
	this->client = client;
	client->function_3b064a(this);
	run = &c_client::function_3c0d98;
	cleanup = &c_client::function_3bf6a3;
	this->event = event;
}

HRESULT c_cache_task::function_3c0e75()
{
	HRESULT error = 0;
	s_query query;
	memset(&query, 0, sizeof(query));
	query.key = key;
	memset(&cache->range, 0, sizeof(cache->range));
	if (!cache->function_3bfcdd(0, &query))
		cache->function_3bfe71(0, &query, 1);
	transfer = (s_transfer *)&cache->task;
	if (data_56bab0[cache->kind].data_size != 0)
	{
		error = client->function_3c0e11(cache, &cache->task, data);
		state = STATE_STORING_DATA;
	}
	else if (save == 1)
	{
		error = client->function_3c0990(cache, &cache->task, key);
		state = STATE_STORING_KEY;
	}
	else
	{
		cache->function_3c012b(key);
		cache->function_3c030e(key, data);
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

HRESULT c_cache::function_3c0f67(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, c_client *client)
{
	HRESULT result = 0;
	file = (void *)-1;
	this->kind = kind;
	this->compare = compare;
	this->event = event;
	this->client = client;
	task.function_3c0e3b(this, event, client);
	entry = 0;
	function_3bf12b();
	dword count = function_3bf115(contents);
	blocks = (byte *)(pooled != 0 ? client->function_3c20e5(count * BLOCK, TAG_BLOCKS) : client->function_3c209b(count * BLOCK, TAG_BLOCKS));
	if (blocks == 0)
		result = E_OUTOFMEMORY;
	else
	{
		block_count = count;
		head = (s_cache_head *)blocks;
	}
	return result;
}

HRESULT c_client::function_3c0ff8(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, long pooled, c_cache **out, c_cache_task **out_task)
{
	HRESULT result;
	c_cache_task *task = 0;
	*out = 0;
	*out_task = 0;
	c_cache *cache = (c_cache *)(pooled != 0 ? function_3c20f9(sizeof(c_cache), TAG_CACHE) : function_3c20a0(sizeof(c_cache), TAG_CACHE));
	caches[kind] = cache;
	if (cache == 0)
		result = E_OUTOFMEMORY;
	else
	{
		cache->pooled = pooled;
		result = cache->function_3c0f67(kind, compare, event, this);
		if (FAILED(result))
			goto done;
		task = (c_cache_task *)(pooled != 0 ? function_3c20e5(sizeof(c_cache_task), TAG_TASK) : function_3c209b(sizeof(c_cache_task), TAG_TASK));
		if (task == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		task->function_3c0e3b(cache, event, this);
		task->pooled = pooled;
		cache->open_task = task;
		result = task->function_3c09ad();
done:
		if (FAILED(result))
		{
			cache->function_3bee68();
			if (task != 0)
			{
				if (pooled != 0)
					function_3c210d(task);
				else
					function_3c20d2(task, TAG_TASK);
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

HRESULT c_client::function_3c10f5(c_cache *cache, c_cache_task *task, void *key, void *data, long save)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->function_3bedb1(TASK_STORE, key, data, 0, save);
	HRESULT result = task->function_3c0e75();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}
