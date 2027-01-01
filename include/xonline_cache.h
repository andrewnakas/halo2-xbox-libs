// The cache files on the disk (cache_file.cpp, cache_tasks.cpp): the library keeps old tickets, lists of friends and answers of servers in
// them. Begin with the methods cache_... of the client in cache_tasks.cpp: cache_open, then cache_find and cache_read, or cache_store, at
// the end cache_save_and_close.
//
// There is one file for each kind of record (g_online_cache_kinds; the kinds are named at c_client::caches). It holds a head, up to one
// entry that is kept apart as the latest, a table of keys with their ages, and the data after it. An entry is
//   in the table        a mark (1 byte), the age (4), the key
//   the latest          a mark, the number of the entry in the table (4), the key, the data, the mark again
//   in the data         a mark, the data, zeros (mostly, see c_cache::pack_data), the mark again; a record has blocks of its own, and the last
//                       mark is the last byte of them
// A mark is a number of one byte, but never '*', which marks an entry that is not used. The latest entry's goes up by one with each writing.
// For the data it is one more than the first byte that the buffer held before, so that by chance it can be the old mark again. The table gets
// the mark that the data has; a record without data goes into the table without a new one. Both marks of the data must be the one in the table;
// the latest entry has a mark of its own, twice. If they differ the record counts as damaged: that is so after a writing that was interrupted.
//
// The file is made of blocks of 512 bytes: 500 of content and 12 of a signature. "Content" in the comments counts without the
// signatures.
//
// Head, latest entry and table are always in memory (c_cache::blocks), the data is not. Only one task at a time may use a file: while
// c_cache::busy is set the methods cache_... return E_FAIL. Only cache_save_and_close and cache_task_free wait instead, and cache_delete
// closes the file anyway. These do not check it: cache_open, which makes a new c_cache, cache_get_open_task, and the parts of cache_store,
// that is cache_write_data, cache_write_key and cache_write_latest.
#pragma once
#include "xonline_lib.h"
#include "layout_checks.h"
// @symbol ??0c_range@@QAE@ABU0@@Z 0x3becaf
// @symbol ??4c_range@@QAEAAU0@ABU0@@Z 0x3becda
// @symbol ?run_format@c_cache_task@@QAEJXZ 0x3bf751
// The linker of the original has made one function of run_format and run_save, because their code is the same.

// The file
#define k_cache_folder_format "\\Device\\Harddisk0\\partition1\\CACHE%.4s\\"      // with c_client::suffix
#define k_cache_path_format k_cache_folder_format "LocalCache%02d.bin"       // and the number of the kind
#define k_cache_path_size 100
#define k_block 512
#define k_content 500                // of a block, the signature follows
#define k_buffer_blocks 4            // as many go through the buffer of the cache at once

// The mark of an entry, and what is around key and data
#define k_empty '*'                 // the mark of an entry that is not used
#define k_key_at 5                  // in an entry: before the key are the mark and the age (for the latest: the number of the entry)
#define k_latest_extra 6            // the same, and the second mark at the end

// c_cache_task.state. 0 = not begun; what the other tasks wait for is a transfer, what k_task_store waits for is another task
#define k_state_done 1
#define k_state_reading 2
#define k_state_writing 3
#define k_state_reading_rest 4       // what did not fit into the memory of the caller
#define k_state_storing_latest 5
#define k_state_storing_key 6
#define k_state_storing_data 7

// Tags of memory
#define k_cache_tag 0x8012

struct c_cache;

struct s_cache_kind               // what the files of one kind look like
{
	word entries;                 // number of places in the table, including empty ones
	word latest;                  // 0x2: 1 when the latest entry is kept in the first blocks, too
	word key_size;                // 0x4: bytes per key, without mark or age
	word compared;                // 0x6: bytes of the key that must agree, if the cache has no function to compare
	word data_size;               // 0x8: bytes per record, 0 = the records have no data
};
CHECK_SIZE(s_cache_kind, 0xa);

struct s_cache_head               // at the start of the first block; must agree with the kind
{
	dword entries;
	dword latest;
	dword key_size;               // 0x8
	dword compared;               // 0xc
	dword data_size;              // 0x10
	dword next_age;               // 0x14: age to assign next. A low age normally goes first, but find_key also checks for a stale head
};
CHECK_SIZE(s_cache_head, 0x18);

struct c_range                    // 0x18 bytes: a piece of the content of a file
{
	dword index;                  // of the entry that it belongs to
	dword size;                   // 0x4: bytes of content
	dword first_block;            // 0x8
	dword first_offset;           // 0xc: byte within the first block's content, counted from 0
	dword last_block;             // 0x10
	dword last_offset;            // 0x14: of the last byte that belongs to it

	c_range() : index(0), size(0), first_block(0), first_offset(0), last_block(0), last_offset(0) {}
	c_range(const c_range &other);
	__forceinline void set(dword start, dword size, dword index)     // start: in the content of the file
	{
		dword end = start + size - 1;
		first_block = start / k_content;
		first_offset = start % k_content;
		last_block = end / k_content;
		last_offset = end % k_content;
		this->size = end - start + 1;
		this->index = index;
	}
	c_range &operator=(const c_range &other);
	void skip_front(dword count);
	void drop_back(dword count);
	void skip_blocks(dword blocks);
	void keep_blocks(dword blocks);
};
CHECK_SIZE(c_range, 0x18);

struct c_cache_task               // 0x38 bytes: an operation on a cache file. A method start_... begins it; `run` is always
                                  // c_client::cache_task_run, which calls the method run_... for the kind of the operation
{
	HRESULT (c_client::*run)(c_cache_task *);
	void (c_client::*cleanup)(c_cache_task *);
	void *event;                  // 0x8
	dword kind;                   // 0xc: k_task_ values in cache_tasks.cpp
	struct c_cache *cache;        // 0x10
	long state;                   // 0x14: 0 not begun, else k_state_...
	s_transfer *transfer;         // 0x18: what the task waits for; of k_task_store the task for the part, 0 = nothing
	s_query *query;               // 0x1c: of k_task_read
	void *key;                    // 0x20
	void *data;                   // 0x24: while they are written: what comes next
	long save;                    // 0x28: k_save_now or k_save_later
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
CHECK_SIZE(c_cache_task, 0x38);

struct c_cache                    // 0x8c8 bytes
{
	dword kind;                   // index in g_online_cache_kinds
	void *file;                   // 0x4
	long busy;                    // 0x8: a task uses the file
	byte *blocks;                 // 0xc: the head and the table in memory
	dword block_count;            // 0x10: blocks in memory for the head, table and any latest entry
	s_cache_head *head;           // 0x14: is the same address as blocks
	dword table;                  // 0x18: where the table of keys starts, in the content
	dword contents;               // 0x1c: where the data starts, in the content
	long (__stdcall *compare)(const void *, const void *); // 0x20: not 0 if two keys are the same; without it the first bytes have to agree
	byte buffer[k_buffer_blocks * k_block]; // 0x24
	c_range range;                // 0x824: of the entry or its data; what is still to be written begins at first_block
	byte mark;                    // 0x83c: goes before and after a record, see put_first_mark
	long first_write;             // 0x840: the first mark has still to be put in front of the data
	dword entry;                  // 0x844: table index found or chosen for a new record. After removal it equals head->entries
	long is_latest;               // 0x848: the last find_latest found its key there; cache_find_next, which skips it, leaves this as it was
	s_transfer transfer;          // 0x84c
	c_cache_task task;            // 0x880: for the parts of k_task_store
	void *event;                  // 0x8b8: is set when a transfer ends
	c_client *client;             // 0x8bc
	long pooled;                  // 0x8c0: from the heap of the client
	c_cache_task *open_task;      // 0x8c4: the caller can reuse this task after opening the file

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
	__forceinline long next_part()     // goes on to the next blocks of the data; 0 if the last ones were at work
	{
		if (range.last_block - range.first_block < k_buffer_blocks)
			return 0;
		range.first_block += k_buffer_blocks;
		range.first_offset = 0;
		return 1;
	}
	HRESULT write_part(c_range *part, const byte **data, s_transfer *transfer);
	HRESULT init_cache(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, c_client *client);

	__forceinline HRESULT write_blocks(dword count, s_transfer *transfer);
	__forceinline HRESULT read_head(s_transfer *transfer);
};
CHECK_SIZE(c_cache, 0x8c8);

extern const s_cache_kind g_online_cache_kinds[k_cache_kind_count];

// Returns 1 if the signature of a block is right: the first 12 bytes of an HMAC with the key of this console, so that no other can write the
// file. (kernel_functions.h explains the number in the name of the kernel's function.)
__forceinline long is_signed(const byte *data, dword index)
{
	byte digest[k_digest_size];
	XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), data + index * k_block, k_content, 0, 0, digest);
	return memcmp(digest, data + index * k_block + k_content, k_block - k_content) == 0;
}

// Starts to write. Returns the result of the start.
__forceinline HRESULT c_client::write(s_transfer *transfer)
{
	return file_transfer_start(transfer, k_file_write);
}

// Signs the first blocks in memory and starts to write them. Returns the result of the start.
__forceinline HRESULT c_cache::write_blocks(dword count, s_transfer *transfer)
{
	s_large position;
	position.value = 0;
	sign_blocks(blocks, 0, count - 1);
	client->file_transfer_init(file, blocks, count * k_block, position, event, transfer);
	return client->write(transfer);
}

// Starts to read head, latest entry and table. Returns the result of the start.
__forceinline HRESULT c_cache::read_head(s_transfer *transfer)
{
	client->file_transfer_init(file, blocks, block_count * k_block, at_position(0), event, transfer);
	return client->file_transfer_start(transfer, k_file_read);
}
