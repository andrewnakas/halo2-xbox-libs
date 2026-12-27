// Online library: the list of files of a cabinet, read from the disk block by block. cabinet_files_start prepares it; then either
// cabinet_files_next gives one entry after the other and cabinet_files_end checks the hash, or cabinet_files_check only reads and checks
// all of it. cabinet_files_next and cabinet_files_check do not wait for the disk: after ERROR_IO_PENDING they have to be called again. A
// package is installed with these functions (package.cpp and package_steps.cpp).
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_file_list.flags; LIST_PLAIN comes from the caller
#define LIST_READING 1                   // a transfer is under way
#define LIST_FIRST_BLOCK 2               // nothing is read yet: the list begins in the middle of a sector

// Prepares to read the list of files: `count` entries, `size` bytes from `offset` in the file on. `flags` is 0 or LIST_PLAIN; without it
// the list is decrypted with the key. `digest` is the hash that it has to have. The caller may give a larger buffer, else `buffer` is 0. The
// file stays open and belongs to the caller. Always returns 0.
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
	return content_hash_start(key, key_size, size, (flags >> 2) & HASH_PLAIN /* set by LIST_PLAIN */, digest, &list->hash);
}

// When all entries are read: checks the hash of the list. For a plain one the space behind it counts as zeros. Returns 0, E_MORE_DATA if
// there are more entries, or an error of content_hash_check.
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
			XcSHAUpdate_2d6f8a(list->hash.context, zeros, part);
			left -= part;
		}
		list->hash.done = list->hash.size;
	}
	return content_hash_check(&list->hash);
}

// Closes a file if it is open, and marks it as closed.
// @retail 0x3c9c81
void c_client::file_close(void **file)
{
	if (*file != INVALID_HANDLE && *file != 0)
	{
		CloseHandle(*file);
		*file = INVALID_HANDLE;
	}
}

// The next entry with its number, its name and the length of the name with its zero. They stay in the buffer until the next call. Returns 0,
// ERROR_IO_PENDING while the next block is read (call it again), ERROR_NO_MORE_ITEMS at the end (these two are no failures), or an error:
// E_INVALID_DATA also for an entry that does not fit into the buffer.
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
		result = file_transfer_get_result(transfer, &size, (void **)&data);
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
	// Only a part of the next entry is there, or nothing: moves it to the front and reads on behind it.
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
		kept = 0;                  // the whole sector is read; list->end says where the list begins in it
	}
	file_transfer_init(list->file, list->buffer + kept, wanted, list->offset, list->event, &list->transfer);
	result = file_transfer_start(&list->transfer, 1);
	if (FAILED(result))
		return result;
	list->flags |= LIST_READING;
	return ERROR_IO_PENDING;
}

// Reads the whole list only to check its hash. ERROR_IO_PENDING while it reads (call it again), then 0 or an error. For the entries
// themselves cabinet_files_start has to be called once more.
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
		result = file_transfer_get_result(&list->transfer, &size, (void **)&data);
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
