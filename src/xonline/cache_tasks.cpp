// Online library: cache files: the tasks that open, read, store, save and close, and the methods for the rest of the library:
//   cache_open             gives a cache and its task. Run cache_task_run until it reads the head and table, writes empty ones or fails.
//   cache_find, _next      look in the table in memory, at once; if query->found and query->pending are set then, cache_read brings the data
//   cache_store            writes a record
//   cache_save             writes head and table, for records that were stored without that or removed
//   cache_close, cache_save_and_close
// The task is used for one operation after the other; cache_task_run is the run of all of them, by task->kind. xonline_cache.h says what
// a file looks like, and cache_file.cpp has the single steps.
// @flags /O1 /Oi
#include "xonline_cache.h"
#include <xboxkrnl/xboxkrnl.h>
#include "cache_range.cpp"

// c_cache_task.kind
#define k_task_open 0
#define k_task_store 1               // a record: data, key, latest
#define k_task_save 2                // head and table
#define k_task_read 3
#define k_task_format 4
#define k_task_save_and_close 5
#define k_task_write_data 6          // this one and the next two are the parts of k_task_store
#define k_task_write_key 7
#define k_task_write_latest 8

// Tag of the memory of a task
#define k_tag_task 0x8011

// Goes on with the transfer of a task that writes. When it has ended the task is done, with an error if other than `size` bytes were moved.
#define CONTINUE_WRITING(size) \
	result = client->task_continue(transfer); \
	if (result != 0) \
	{ \
		state = k_state_done; \
		if (SUCCEEDED(result)) \
		{ \
			HRESULT error = check_size(size); \
			if (FAILED(error)) \
				result = error; \
		} \
	}

// Sets the next cache operation and its inputs, clearing the previous result, state and transfer without starting work.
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

// Returns how many blocks a number of bytes of content takes. As in the original the result is one block too few if a single byte is
// left over, because one is taken off `size` first; none of the 13 kinds of cache files has such a size.
// @retail 0x3bf115
dword c_cache::count_blocks(dword size)
{
	size--;
	dword count = size / k_content;
	if (size % k_content != 0)
		count++;
	return count;
}

// Gives the next piece of the range that fits into the buffer, at most four blocks.
// @retail 0x3bf1c1
void c_cache::get_part(c_range *part)
{
	*part = range;
	if (part->last_block - part->first_block >= k_buffer_blocks)
	{
		part->last_block = part->first_block + k_buffer_blocks - 1;
		part->last_offset = k_content - 1;
	}
	part->size = (part->last_block - part->first_block) * k_content - part->first_offset + part->last_offset + 1;
}

// Deletes the cache file of a kind; closes it first if it is open, also while a task uses it. Returns 0 or the error of the system.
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
	char path[k_cache_path_size];
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	online_print(path, sizeof(path), k_cache_path_format, suffix(), kind);
	RtlInitAnsiString(&name, path);
	InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, 0, 0);
	NTSTATUS status = NtDeleteFile(&attributes);
	if (status < 0)
		result = HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
	return result;
}

// Closes a cache file without writing and frees the cache. Returns E_FAIL if a task uses it.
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

// Waits for the transfer that runs, gives up the steps after it, and frees the task (cleanup function of a task). The cache must still be
// open, unless the task itself has closed it.
// @retail 0x3bf6a3
void c_client::cache_task_free(c_cache_task *task)
{
	task->wait_for_end();
	if (task->pooled != 0)
		heap_free(task);
	else
		memory_free(task, k_tag_task);
}

// Signs head and table and starts to write them: the work of start_save and start_format.
__forceinline HRESULT start_writing_table(c_cache_task *task)
{
	task->transfer = &task->cache->transfer;
	HRESULT result = task->cache->write_blocks(task->cache->block_count, task->transfer);
	if (FAILED(result))
	{
		task->transfer = 0;
		task->state = k_state_done;
		task->result = result;
	}
	else
		task->state = k_state_writing;
	return result;
}

// Signs head and table and starts to write them. The start_ functions return 0 once the work is under way. An error is also the result of
// the task, which is done at once then; only start_part leaves that to its callers.
// @retail 0x3bf6d2
HRESULT c_cache_task::start_save()
{
	return start_writing_table(this);
}

// Waits until head and table are written. The run_ functions return 0 while they wait, then k_online_done or an error.
// @retail 0x3bf751
HRESULT c_cache_task::run_save()
{
	if (state != k_state_done)
	{
		CONTINUE_WRITING(cache->block_count * k_block);
		if (state == k_state_done)
			release_cache();
	}
	return result;
}

// Waits until the new head and table of start_format are written, just as run_save does.
HRESULT c_cache_task::run_format()
{
	if (state != k_state_done)
	{
		CONTINUE_WRITING(cache->block_count * k_block);
		if (state == k_state_done)
			release_cache();
	}
	return result;
}

// Signs and writes head and table; if that cannot begin, the file is closed and the cache freed at once.
// @retail 0x3bf79f
HRESULT c_cache_task::start_save_and_close()
{
	transfer = &cache->transfer;
	HRESULT result = cache->write_blocks(cache->block_count, transfer);
	if (FAILED(result))
	{
		cache->close();
		cache = 0;
		state = k_state_done;
		this->result = result;
		transfer = 0;
	}
	else
		state = k_state_writing;
	return result;
}

// Waits until head and table are written, then closes the file.
// @retail 0x3bf82d
HRESULT c_cache_task::run_save_and_close()
{
	if (state != k_state_done)
	{
		CONTINUE_WRITING(cache->block_count * k_block);
		if (state == k_state_done)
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
	if (state != k_state_done)
	{
		CONTINUE_WRITING(cache->count_blocks(cache->table) * k_block);
		if (state == k_state_done)
			transfer = 0;
	}
	return result;
}

// Waits until the block of the table is written.
// @retail 0x3bf8d7
HRESULT c_cache_task::run_write_key()
{
	if (state != k_state_done)
	{
		CONTINUE_WRITING(k_block);
		if (state == k_state_done)
			transfer = 0;
	}
	return result;
}

// Checks size and signatures of what was read: the first of two reads, or with `rest` the last or only one.
// @retail 0x3bf91d
HRESULT c_cache_task::check_read(long rest)
{
	HRESULT result = check_size(cache->read_size(query, rest));
	if (SUCCEEDED(result))
		result = cache->check_signatures(query, rest);
	return result;
}

// Looks whether size, head and signatures are right, and sets *bad if not. Sets a wrong size right, but the file then counts as bad.
// Returns 0 or an error of file_set_size.
// @retail 0x3bfbf0
HRESULT c_cache::check_file(long *bad)
{
	*bad = 1;
	dword present = GetFileSize(file, 0);
	dword size = count_all_blocks() * k_block;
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

// Starts to write head and table. Returns E_FAIL if a task uses the file, as for cache_find, cache_find_next, cache_remove, cache_read and
// cache_store.
// @retail 0x3c0452
HRESULT c_client::cache_save(c_cache *cache, c_cache_task *task)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->prepare(k_task_save, 0, 0, 0, k_save_now);
	HRESULT result = task->start_save();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

// Ends a search: a record that is complete without a read becomes the latest one, and the file is free again.
__forceinline void finish_find(c_cache *cache, s_query *query)
{
	if (query->found != 0 && query->pending == 0)
		cache->set_latest(query->key, query->data);
	cache->busy = 0;
}

// Looks for a record with the key query->key; no task is needed. The answer is query->found, not the result. If there is one, query->key gets
// its whole key. If its data need not be read it is complete then, and becomes the latest one; else query->pending is set.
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
		finish_find(cache, query);
	}
	return result;
}

// Looks for the next record after the last one that was found; after cache_remove none follows. If only a part of the key is compared, query->key
// has to be set again first: the last find has put a whole key there.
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
		finish_find(cache, query);
	}
	return result;
}

// Removes a record, in memory only: cache_save or cache_save_and_close has to follow. No error if there is none.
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

// Waits for the task if it still runs, then starts to write head and table and to close the file. The cache is freed also if that cannot
// begin. As in the original some callers do not know that the cache is gone if the writing could not begin: the functions of
// friends_files.cpp for invitations, the two that release a file there, and storage_lookup_close then close it once more, so that its
// memory is freed twice.
// @retail 0x3c0596
HRESULT c_client::cache_save_and_close(c_cache *cache, c_cache_task *task)
{
	if (cache->busy != 0)
	{
		while (task_continue(task) == 0)
			;
	}
	task->prepare(k_task_save_and_close, 0, 0, 0, k_save_now);
	HRESULT result = task->start_save_and_close();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

// Starts reading the selected cache record and marks the task finished if the transfer cannot start.
// @retail 0x3c05d9
HRESULT c_cache_task::start_read()
{
	transfer = &cache->transfer;
	HRESULT result = cache->read_data(query, transfer);
	if (FAILED(result))
	{
		transfer = 0;
		this->result = result;
		state = k_state_done;
	}
	else
		state = k_state_reading;
	return result;
}

// Waits for the data, in two parts if it is longer than the buffer, and checks it. A good record becomes the latest. A failed check
// or failure to start the second read removes the record in memory. A transfer that reports an error leaves it in place.
// @retail 0x3c060e
HRESULT c_cache_task::run_read()
{
	HRESULT error = 0;
	if (state != k_state_done)
	{
		result = client->task_continue(transfer);
		if (result != 0)
		{
			if (FAILED(result))
				state = k_state_done;
			else
			{
				if (state == k_state_reading_rest)
					state = k_state_done;
				if (state == k_state_reading)
				{
					if (cache->range.last_block - cache->range.first_block >= k_buffer_blocks)
					{
						// the first part is there: checks it, then reads the rest
						error = check_read(0);
						if (FAILED(error))
							goto bad;
						transfer = &cache->transfer;
						error = cache->read_rest(query, transfer);
						if (FAILED(error))
							goto bad;
						result = 0;
						state = k_state_reading_rest;
					}
					else
						state = k_state_done;
				}
				if (state == k_state_done)
				{
					// everything is there: checks it and gives it to the query
					error = check_read(1);
					if (FAILED(error))
						goto bad;
					error = cache->unpack_data(query);
					if (FAILED(error))
						goto bad;
					cache->set_latest(query->key, query->data);
				}
				goto noted;
bad:
				cache->remove_entry();
noted:
				if (FAILED(error))
				{
					result = error;
					state = k_state_done;
				}
			}
		}
		if (state == k_state_done)
			release_cache();
	}
	return result;
}

// Makes head and table empty and starts to write them. The data after the table stays in the file, but nothing leads to it anymore.
// @retail 0x3c06f6
HRESULT c_cache_task::start_format()
{
	cache->format();
	return start_writing_table(this);
}

// Notes in a task whether its write could be started. After an error the task is done, with this error. Returns `result`.
__forceinline HRESULT note_write_started(c_cache_task *task, HRESULT result)
{
	if (FAILED(result))
	{
		task->transfer = 0;
		task->result = result;
		task->state = k_state_done;
	}
	else
		task->state = k_state_writing;
	return result;
}

// Makes the record the latest and starts to write the blocks from the head up to the start of the table.
// @retail 0x3c077d
HRESULT c_cache_task::start_write_latest()
{
	cache->set_latest(key, data);
	transfer = &cache->transfer;
	return note_write_started(this, cache->write_blocks(cache->count_blocks(cache->table), transfer));
}

// Enters the key into the table and starts to write its block.
// @retail 0x3c0813
HRESULT c_cache_task::start_write_key()
{
	transfer = &cache->transfer;
	return note_write_started(this, cache->write_key(key, transfer));
}

// Starts to read the data of the record that the last cache_find or cache_find_next in this file has found, into query->data. The query with
// its key has to stay until the task is done.
// @retail 0x3c0936
HRESULT c_client::cache_read(c_cache *cache, c_cache_task *task, s_query *query)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->prepare(k_task_read, 0, 0, query, k_save_now);
	HRESULT result = task->start_read();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}

// Starts to write a record as the latest one. This one, cache_write_key and cache_write_data are the parts of cache_store: they do not
// check whether the file is in use.
// @retail 0x3c0971
HRESULT c_client::cache_write_latest(c_cache *, c_cache_task *task, void *key, void *data)
{
	task->prepare(k_task_write_latest, key, data, 0, k_save_now);
	return task->start_write_latest();
}

// Starts writing the cache index entry for a key without writing the record's data.
// @retail 0x3c0990
HRESULT c_client::cache_write_key(c_cache *, c_cache_task *task, void *key)
{
	task->prepare(k_task_write_key, key, 0, 0, k_save_now);
	return task->start_write_key();
}

// Opens the file. If GetLastError gives ERROR_ALREADY_EXISTS it starts to read the head and table. Otherwise, or if the read cannot
// start, it sets the file size and starts to write an empty head and table. See run_open for a later read failure.
// @retail 0x3c09ad
HRESULT c_cache_task::start_open()
{
	HRESULT result = cache->open_file();
	if (FAILED(result))
		goto done;
	if (GetLastError() == ERROR_ALREADY_EXISTS)
	{
		transfer = &cache->transfer;
		result = cache->read_head(transfer);
		if (SUCCEEDED(result))
		{
			state = k_state_reading;
			goto done;
		}
	}
	result = cache->set_file_size();
	if (FAILED(result))
		goto done;
	prepare(k_task_format, 0, 0, 0, k_save_now);
	result = start_format();
done:
	if (FAILED(result))
	{
		state = k_state_done;
		this->result = result;
	}
	if (state == k_state_done)
		transfer = 0;
	return result;
}

// Waits for the head and checks it; a bad file is made empty, and the run is then that of k_task_format. As in the original the file is
// closed and the cache freed here if the head cannot be read, though the callers still have its address: each of them then closes the cache
// once more, after its memory was freed, and those of the files with friends and blocked users even read through the pointer 0.
// @retail 0x3c0a56
HRESULT c_cache_task::run_open()
{
	if (state == k_state_done)
	{
		cache->busy = 0;
		return result;
	}
	result = client->task_continue(transfer);
	if (result != 0)
	{
		state = k_state_done;
		if (SUCCEEDED(result))
		{
			long bad = 0;
			if (FAILED(check_size(cache->block_count * k_block)) || FAILED(cache->check_file(&bad)) || bad != 0)
			{
				transfer = 0;
				prepare(k_task_format, 0, 0, 0, k_save_now);
				start_format();
			}
		}
	}
	if (state == k_state_done)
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

// Goes on with a record: after the data comes its entry in the table, then the latest entry. If `save` is 0 the last two are only changed in
// memory. An error in starting the next part ends the task. As in the original an error that comes while a part is written is returned but
// does not end the task: the file still counts as in use, so that cache_find, cache_store and the like fail until the task is closed or
// cache_save_and_close comes.
// @retail 0x3c0af3
HRESULT c_cache_task::run_store()
{
	HRESULT error = 0;
	if (state == k_state_done)
	{
		cache->busy = 0;
		return result;
	}
	result = client->task_continue(transfer);
	if (result != 0 && SUCCEEDED(result))
	{
		transfer = 0;
		if (state == k_state_storing_data)
		{
			// the data is written; now the entry in the table
			if (save == k_save_now)
			{
				transfer = (s_transfer *)&cache->task;
				error = client->cache_write_key(cache, &cache->task, key);
				if (SUCCEEDED(error))
				{
					result = 0;
					state = k_state_storing_key;
				}
			}
			else
			{
				cache->enter_key(key);
				cache->set_latest(key, data);
				result = k_online_done;
				state = k_state_done;
			}
		}
		else if (state == k_state_storing_key)
		{
			// that is written, too; now the latest entry, if files of this kind have one
			if (g_online_cache_kinds[cache->kind].latest != 0)
			{
				transfer = (s_transfer *)&cache->task;
				error = client->cache_write_latest(cache, &cache->task, key, data);
				if (SUCCEEDED(error))
				{
					result = 0;
					state = k_state_storing_latest;
				}
			}
			else                      // they have none, so this was the end
				state = k_state_done;
		}
		else                          // the latest entry is written: the end
			state = k_state_done;
		if (FAILED(error))
		{
			result = error;
			state = k_state_done;
		}
	}
	if (state == k_state_done)
		release_cache();
	return result;
}

// Starts to write a piece of the data. If it does not fill its blocks they are read first.
// @retail 0x3c0be2
HRESULT c_cache_task::start_part(c_range *part)
{
	HRESULT result;
	if (part->first_offset == 0 && part->last_offset == k_content - 1)
	{
		result = cache->write_part(part, (const byte **)&data, transfer);
		state = k_state_writing;
	}
	else
	{
		result = cache->read_part(part, transfer);
		state = k_state_reading;
	}
	return result;
}

// Starts the first part of a cache write and ends the task immediately if that transfer cannot start.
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
		state = k_state_done;
		transfer = 0;
	}
	return result;
}

// Writes the data in parts after any required read. Returns 0 while waiting, then the last result or an error.
// @retail 0x3c0c8b
HRESULT c_cache_task::run_write_data()
{
	c_range part;
	if (state != k_state_done)
	{
		cache->get_part(&part);
		result = client->task_continue(transfer);
		if (result != 0)
		{
			if (FAILED(result))
				state = k_state_done;
			else
			{
				HRESULT error = check_size((part.last_block - part.first_block + 1) * k_block);
				if (SUCCEEDED(error))
				{
					transfer = 0;
					if (state == k_state_reading)
					{
						// the blocks of this piece were read, because it does not fill them: now it can be written
						transfer = &cache->transfer;
						error = cache->write_part(&part, (const byte **)&data, transfer);
						if (SUCCEEDED(error))
						{
							result = 0;
							state = k_state_writing;
						}
					}
					else if (cache->next_part())
					{
						// it is written, and there is another one
						cache->get_part(&part);
						transfer = &cache->transfer;
						error = start_part(&part);
						if (SUCCEEDED(error))
							result = 0;
					}
					else
						state = k_state_done;
				}
				if (FAILED(error))
				{
					result = error;
					state = k_state_done;
				}
			}
		}
		if (state == k_state_done)
			transfer = 0;
	}
	return result;
}

// Does the next step of a task of the cache files (run function of all of them). Returns 0 while the task goes on, then k_online_done or an
// error.
// @retail 0x3c0d98
HRESULT c_client::cache_task_run(c_cache_task *task)
{
	HRESULT result = 0;
	switch (task->kind)
	{
	case k_task_open: result = task->run_open(); break;
	case k_task_store: result = task->run_store(); break;
	case k_task_save: result = task->run_save(); break;
	case k_task_read: result = task->run_read(); break;
	case k_task_format: result = task->run_format(); break;
	case k_task_save_and_close: result = task->run_save_and_close(); break;
	case k_task_write_data: result = task->run_write_data(); break;
	case k_task_write_key: result = task->run_write_key(); break;
	case k_task_write_latest: result = task->run_write_latest(); break;
	}
	return result;
}

// Locates the current record's data blocks and starts writing them separately from the index entry.
// @retail 0x3c0e11
HRESULT c_client::cache_write_data(c_cache *cache, c_cache_task *task, void *data)
{
	task->prepare(k_task_write_data, 0, data, 0, k_save_now);
	cache->find_data_place();
	return task->start_write_data();
}

// Prepares an idle cache task with its client, event and callbacks for running and closing it.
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

// Looks for the place of the record (an older one with the same key is replaced) and starts with its data, or with its entry in the table
// if there are none. If it has no data and need not be saved now it is done at once, and the event is set; the task has to run once all the same,
// because that gives the file free for others.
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
		state = k_state_storing_data;
	}
	else if (save == k_save_now)
	{
		error = client->cache_write_key(cache, &cache->task, key);
		state = k_state_storing_key;
	}
	else
	{
		cache->enter_key(key);
		cache->set_latest(key, data);
		result = k_online_done;
		state = k_state_done;
		if (cache->event != 0)
			SetEvent(cache->event);
	}
	if (FAILED(error))
	{
		result = error;
		state = k_state_done;
	}
	if (state == k_state_done)
		transfer = 0;
	return error;
}

// Starts to open the cache file of the given kind. Run the returned task until it has read the head and table, has written empty ones to a
// new or damaged file, or reports an error. The caller can reuse the task for later operations. `compare` may be 0 (see c_cache).
// Close the task with task_close before calling cache_close because the task uses the cache during cleanup. Skip cache_close if
// run_open has freed the cache after an error or cache_save_and_close has closed it. The caller's pointer still holds the old address.
// If cache_open itself fails, usually with E_OUTOFMEMORY, both output pointers are 0.
// @retail 0x3c0ff8
HRESULT c_client::cache_open(dword kind, long (__stdcall *compare)(const void *, const void *), void *event, long pooled, c_cache **out,
	c_cache_task **out_task)
{
	HRESULT result;
	c_cache_task *task = 0;
	*out = 0;
	*out_task = 0;
	c_cache *cache = (c_cache *)(pooled != 0 ? heap_allocate_cleared(sizeof(c_cache), k_cache_tag) : memory_allocate_cleared(sizeof(c_cache), k_cache_tag));
	caches[kind] = cache;
	if (cache == 0)
		result = E_OUTOFMEMORY;
	else
	{
		// the cache, then its task, which begins at once
		cache->pooled = pooled;
		result = cache->init_cache(kind, compare, event, this);
		if (FAILED(result))
			goto done;
		task = (c_cache_task *)(pooled != 0 ? heap_allocate(sizeof(c_cache_task), k_tag_task) : memory_allocate(sizeof(c_cache_task), k_tag_task));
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
					memory_free(task, k_tag_task);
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

// Starts to store a record; key and data have to stay until the task is done. If `save` is 0 its entry in the table stays in memory until
// the table is written.
// @retail 0x3c10f5
HRESULT c_client::cache_store(c_cache *cache, c_cache_task *task, void *key, void *data, long save)
{
	if (cache->busy != 0)
		return E_FAIL;
	task->prepare(k_task_store, key, data, 0, save);
	HRESULT result = task->start_store();
	if (SUCCEEDED(result))
		cache->busy = 1;
	return result;
}
