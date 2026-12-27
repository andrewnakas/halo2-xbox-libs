// The cache files on the disk (cache_file.cpp, cache_tasks.cpp). A file holds the records of one kind: a head, up to one entry kept
// apart as the latest, a table of keys with their ages, and the data behind it. It is made of blocks of 512 bytes, 500 of them
// content and the rest a signature. A cache object reads and writes its file with asynchronous transfers; a task per operation
// drives them.
#pragma once
#include "xonline_lib.h"
// @symbol ??0c_range@@QAE@ABU0@@Z 0x3becaf
// @symbol ??4c_range@@QAEAAU0@ABU0@@Z 0x3becda
// @symbol ?run_format@c_cache_task@@QAEJXZ 0x3bf751

// Results
#define ERROR_ALREADY_EXISTS 0xb7

// The file
#define BLOCK 512
#define CONTENT 500                // of a block, the signature follows
#define BUFFER_BLOCKS 4            // as many go through the buffer of the cache at once

// States of a task
#define STATE_DONE 1
#define STATE_READING 2
#define STATE_WRITING 3
#define STATE_READING_REST 4       // what did not fit into the memory of the caller
#define STATE_STORING_LATEST 5
#define STATE_STORING_KEY 6
#define STATE_STORING_DATA 7

// Tags of memory
#define TAG_CACHE 0x8012

struct c_cache;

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
	long (__stdcall *compare)(const void *, const void *); // 0x20
	byte buffer[BUFFER_BLOCKS * BLOCK]; // 0x24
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

extern const s_cache_kind g_online_cache_kinds[13];

void __stdcall XcHMAC_2d6f96(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *digest);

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
