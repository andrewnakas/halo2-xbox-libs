// Online library: the reader for the file list of a cabinet: reads the list from the disk block by block, checks and decrypts it
// with the running hash, and gives out one entry with its name at a time.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

extern "C"
{
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int __stdcall CloseHandle(void *);
}

#pragma pack(push, 4)
union s_large { struct { dword low; long high; }; int64 value; };

struct s_digest { byte hash[20]; dword nonce[2]; };

struct s_hash                     // 0x1a0 bytes: a running hash over a part of a cabinet, which is decrypted at the same time
{
	dword size;                   // 0x0: -1 unknown
	dword done;                   // 0x4: bytes that were added
	dword flags;                  // 0x8: HASH_..
	const byte *key;              // 0xc
	dword key_size;               // 0x10
	byte digest[20];              // 0x14: what the hash has to be
	byte context[0x74];           // 0x28
	byte cipher[0x104];           // 0x9c
};

struct s_transfer                 // an asynchronous read or write, 0x34 bytes
{
	byte unknown_00[0x34];
};

struct s_cabinet_file             // an entry of the list; its name follows
{
	dword size;
	dword offset;                 // in the unpacked folder
	word folder;                  // 0x8
	word date;                    // 0xa: with time, the place in the target file
	word time;                    // 0xc
	word attributes;              // 0xe
};

struct s_file_list                // 0xa3c bytes
{
	void *file;
	dword unknown_04;
	s_large offset;               // 0x8: where the next block is in the file
	byte *buffer;                 // 0x10
	dword buffer_size;            // 0x14
	word index;                   // 0x18: of the next entry
	word count;                   // 0x1a: of the entries
	word start;                   // 0x1c: what is in the buffer and not handed out yet
	word end;                     // 0x1e
	word unknown_20;
	byte flags;                   // 0x22: LIST_..
	byte padding;                 // 0x23: so that the next entry begins at a multiple of 4
	byte own_buffer[0x840];       // 0x24
	s_hash hash;                  // 0x864
	s_transfer transfer;          // 0xa04
	void *event;                  // 0xa38
};
#pragma pack(pop)

struct c_client
{
	HRESULT cabinet_files_start(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, byte *buffer, dword buffer_size, const s_digest *digest, void *event, s_file_list *list);
	HRESULT cabinet_files_end(s_file_list *list);
	void file_close(void **file);
	HRESULT cabinet_files_next(s_file_list *list, dword *index, s_cabinet_file **entry, const char **name, dword *name_length);
	HRESULT cabinet_files_check(s_file_list *list);

	HRESULT task_continue(void *task);
	HRESULT file_transfer_start(s_transfer *transfer, long read);
	void file_transfer_init(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT file_transfer_get_result(s_transfer *transfer, dword *size, byte **data);
	HRESULT content_hash_start(const byte *key, dword key_size, dword size, dword plain, const s_digest *digest, s_hash *hash);
	HRESULT content_hash_add(s_hash *hash, byte *data, dword size);
	HRESULT content_hash_check(s_hash *hash);
	HRESULT content_hash_get_rest(const s_hash *hash, dword *left);
};

#define E_INVALID_DATA 0x8007000d
#define E_MORE_DATA 0x800700ea
#define ERROR_NO_MORE_ITEMS 0x103
#define ERROR_IO_PENDING 0x3e5           // also as the result: the next block is on its way
#define SECTOR_MASK 0x1ff

// s_file_list.flags
#define LIST_READING 1                   // a transfer is under way
#define LIST_FIRST_BLOCK 2               // begins in the middle of a sector
#define LIST_PLAIN 4                     // no encryption
#define HASH_PLAIN 1                     // s_hash.flags

void __stdcall function_2d6f8a(void *context, const void *data, dword size);       // XcSHAUpdate

// Prepares to read the list of files. The caller may give a larger buffer.
// @retail 0x3c9b5b
HRESULT c_client::cabinet_files_start(void *file, dword offset, word count, dword flags, const byte *key, dword key_size, dword size, byte *buffer, dword buffer_size, const s_digest *digest, void *event, s_file_list *list)
{
	list->file = file;
	list->offset.value = offset;
	list->count = count;
	list->flags = (byte)flags | LIST_FIRST_BLOCK;
	list->event = event;
	list->padding = 0;
	list->index = 0;
	list->start = 0;
	list->end = 0;
	if (buffer != 0)
	{
		list->buffer = buffer;
		list->buffer_size = buffer_size;
	}
	else
	{
		list->buffer = list->own_buffer;
		list->buffer_size = sizeof(list->own_buffer);
	}
	return content_hash_start(key, key_size, size, (flags >> 2) & 1 /* LIST_PLAIN */, digest, &list->hash);
}

// When all entries are read: checks the hash of the list. For a plain one the space behind it counts as zeros.
// @retail 0x3c9be7
HRESULT c_client::cabinet_files_end(s_file_list *list)
{
	if (list->index < list->count)
		return E_MORE_DATA;
	if ((list->hash.flags & HASH_PLAIN) && list->hash.size > list->hash.done)
	{
		byte zeros[0x100];
		dword left = list->hash.size - list->hash.done;
		memset(zeros, 0, sizeof(zeros));
		while (left != 0)
		{
			dword part = left > sizeof(zeros) ? sizeof(zeros) : left;
			function_2d6f8a(list->hash.context, zeros, part);
			left -= part;
		}
		list->hash.done = list->hash.size;
	}
	return content_hash_check(&list->hash);
}

// Closes a file if it is open.
// @retail 0x3c9c81
void c_client::file_close(void **file)
{
	if (*file != (void *)-1 && *file != 0)
	{
		CloseHandle(*file);
		*file = (void *)-1;
	}
}

// The next entry with its name. If the next block has to be read first the result says so.
// @retail 0x3c9c9e
HRESULT c_client::cabinet_files_next(s_file_list *list, dword *index, s_cabinet_file **entry, const char **name, dword *name_length)
{
	HRESULT result;
	if (list->index >= list->count)
		return ERROR_NO_MORE_ITEMS;
	if (list->flags & LIST_READING)
	{
		dword size;
		byte *data = 0;
		s_transfer *transfer = &list->transfer;
		result = task_continue(transfer);
		if (result == 0)
			return ERROR_IO_PENDING;
		list->flags &= ~LIST_READING;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(transfer, &size, &data);
		if (FAILED(result))
			return result;
		if (size == 0)
			return E_INVALID_DATA;
		list->offset.value += size;
		if (list->flags & LIST_FIRST_BLOCK)
		{
			size -= list->end;
			list->flags &= ~LIST_FIRST_BLOCK;
		}
		dword left;
		result = content_hash_get_rest(&list->hash, &left);
		if (FAILED(result))
			return result;
		if (size > left)
			size = left;
		result = content_hash_add(&list->hash, list->buffer + list->end, size);
		if (FAILED(result))
			return result;
		list->end += (word)size;
	}
	if (list->start < list->end)
	{
		byte *at = list->buffer + list->start;
		word left = list->end - list->start;
		if (left > sizeof(s_cabinet_file))
		{
			byte *text = at + sizeof(s_cabinet_file);
			byte *next = text;
			left -= sizeof(s_cabinet_file);
			while (left != 0)
			{
				left--;
				if (*next++ == 0)
				{
					*index = list->index;
					list->index++;
					*entry = (s_cabinet_file *)at;
					*name = (const char *)text;
					*name_length = next - text;
					list->start = next - list->buffer;
					return 0;
				}
			}
		}
	}
	dword kept = list->end - list->start;
	list->padding = -(byte)kept & 3;
	if (kept != 0)
		memmove(list->buffer + list->padding, list->buffer + list->start, kept);
	kept += list->padding;
	list->start = list->padding;
	list->end = (word)kept;
	dword wanted = (list->buffer_size - kept) & ~SECTOR_MASK;
	if (wanted == 0)
		return E_INVALID_DATA;
	if (list->flags & LIST_FIRST_BLOCK)
	{
		dword first = list->offset.low & ~SECTOR_MASK;
		list->start = (word)list->offset.low - (word)first;
		list->end = list->start;
		list->offset.low = first;
		kept = 0;
	}
	file_transfer_init(list->file, list->buffer + kept, wanted, list->offset, list->event, &list->transfer);
	result = file_transfer_start(&list->transfer, 1);
	if (FAILED(result))
		return result;
	list->flags |= LIST_READING;
	return ERROR_IO_PENDING;
}

// Reads the whole list only to check its hash.
// @retail 0x3c9ea1
HRESULT c_client::cabinet_files_check(s_file_list *list)
{
	HRESULT result;
	if (list->flags & LIST_READING)
	{
		dword size, left;
		byte *data = 0;
		result = task_continue(&list->transfer);
		if (result == 0)
			return ERROR_IO_PENDING;
		list->flags &= ~LIST_READING;
		if (FAILED(result))
			return result;
		result = file_transfer_get_result(&list->transfer, &size, &data);
		if (FAILED(result))
			return result;
		if (size == 0)
			return E_INVALID_DATA;
		list->offset.value += size;
		if (list->flags & LIST_FIRST_BLOCK)
		{
			size -= list->end;
			list->flags &= ~LIST_FIRST_BLOCK;
		}
		result = content_hash_get_rest(&list->hash, &left);
		if (FAILED(result))
			return result;
		if (size > left)
			size = left;
		result = content_hash_add(&list->hash, list->buffer + list->end, size);
		if (FAILED(result))
			return result;
		list->end += (word)size;
		left -= size;
		if (left == 0)
			return content_hash_check(&list->hash);
	}
	list->start = 0;
	list->end = 0;
	if (list->flags & LIST_FIRST_BLOCK)
	{
		dword first = list->offset.low & ~SECTOR_MASK;
		list->start = (word)list->offset.low - (word)first;
		list->end = list->start;
		list->offset.low = first;
	}
	file_transfer_init(list->file, list->buffer, list->buffer_size & ~SECTOR_MASK, list->offset, list->event, &list->transfer);
	result = file_transfer_start(&list->transfer, 1);
	if (FAILED(result))
		return result;
	list->flags |= LIST_READING;
	return ERROR_IO_PENDING;
}
