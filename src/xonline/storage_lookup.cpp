// Online library: which server has a stored file. The host in the file's name, such as title.4d530064, stands for a server; the answer
// comes from a cache file with earlier answers (records s_name_record), or from the service for names.
// Begin with storage_lookup_start; storage_lookup_run then goes from state to state, and storage_get_server (storage_names.cpp) takes the
// result.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	wchar *__cdecl wcschr(const wchar *, wchar);
	wchar __cdecl towlower(wchar);
}

#define k_lookup_method 0                  // of k_service_file_names
#define k_lookup_found 0x1500f1            // the end of a look-up that found a server
#define k_tag_lookup 0x50

// s_lookup_task.state
#define k_lookup_open_cache 0              // waits until the file is open
#define k_lookup_search_cache 1
#define k_lookup_ask 2                     // sends the name to the server
#define k_lookup_wait_answer 3
#define k_lookup_store 4                   // puts the answer into the file
#define k_lookup_wait_store 5
#define k_lookup_save_cache 6              // writes the file and closes it
#define k_lookup_wait_save 7
#define k_lookup_failed 8
#define k_lookup_done 9                    // the server is known: record.server

extern const char *g_online_storage_lookup_headers;    // more lines for the head of the request: none
extern dword g_online_storage_lookup_headers_size;

// Ends a look-up with its request, closes the cache file and frees it all (cleanup function of the task).
// @retail 0x3c8489
void c_client::storage_lookup_close(s_lookup_task *task)
{
	close_task(this, (void **)&task->cache_task);
	void **cache = (void **)&task->cache;
	if (*cache != 0)
	{
		cache_close((c_cache *)(*cache));
		*cache = 0;
	}
	if (task->request != 0)
	{
		web_request_shut_down(task->request);
		if (task->request_pooled)
			heap_free(task->request);
		else
			memory_free(task->request, k_tag_lookup);
		task->request = 0;
	}
	if (task->pooled)
		heap_free(task);
	else
		memory_free(task, k_tag_lookup);
}

// Copies the address of the server that was found; the result is k_lookup_found then. Else nothing is copied, and the result is the error, or
// E_FAIL if there has been none yet.
// @retail 0x3c850a
HRESULT c_client::storage_lookup_get_result(s_lookup_task *task, s_server_address *out)
{
	if (this == 0)
		return k_online_not_started;
	if (task->state == k_lookup_done)
		*out = task->record.server;
	return task->result;
}

// Compares two names for the cache file. True if the stored name `b` is the beginning of the wanted name `a`, up to its end or a point; upper
// and lower case are the same.
// @retail 0x3c8536
long __stdcall online_storage_lookup_fits(const void *a, const void *b)
{
	const wchar *name = (const wchar *)a;
	const wchar *prefix = (const wchar *)b;
	if (wcslen(prefix) > wcslen(name))
		return 0;
	while (*prefix != 0)
	{
		if (towlower(*name++) != towlower(*prefix++))
			return 0;
	}
	if (*name != 0 && *name != '.')
		return 0;
	return 1;
}

// Copies the server part of a name: between the second and the third slash. `out` gets no zero after it and must be cleared before; its
// size is not checked.
// @retail 0x3c85a0
void __stdcall online_storage_lookup_get_host(const wchar *name, wchar *out)
{
	const wchar *start = wcschr(name + 1, '/') + 1;
	const wchar *end = wcschr(start, '/');
	wcsncpy(out, start, end - start);
}

// The look-up ends well: the server is known, also when its answer could not be stored.
#define SERVER_IS_FOUND \
	result = k_lookup_found; \
	task->result = result; \
	task->state = k_lookup_done

// Looks up the server for a name. It takes the longest matching name in the cache that is still valid. If none fits, it asks the server
// and stores the answer. This is the run function of the task.
// Returns 0 while waiting and k_lookup_found when the server is known, even if storing the answer fails. If the name in the answer
// cannot be converted, this call returns 0. The task already holds k_lookup_found and returns it on the next call.
// An error opening or searching the cache, or a failure to get an answer from the server, ends the task. Each later call returns the error.
// Three errors leave the task running. After E_OUTOFMEMORY for the request, the next call searches the cache again. If the request
// cannot start, the next call waits for its answer anyway. If the search for expired records fails, the next call takes the next step. All
// callers here stop at the first error.
// @retail 0x3c85d2
HRESULT c_client::storage_lookup_run(s_lookup_task *task)
{
	HRESULT result = 0;
	// Resume the cache operation or the server request left by the previous call.
	switch (task->state)
	{
	case k_lookup_open_cache:
		result = task_continue(task->cache_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			task->result = result;
			task->state = k_lookup_failed;
			goto done;
		}
		task->state = k_lookup_search_cache;
		result = 0;
		SetEvent(task->event);
		goto done;
	case k_lookup_search_cache:
		{
			s_name_record best;
			s_time now;
			long expired;
			memset(&best, 0, sizeof(best));
			GetSystemTimeAsFileTime(&now);
			expired = 0;
			cache_set_compare(task->cache, online_storage_lookup_fits);
			task->query.key = task->record.name;
			wcscpy(task->record.name, task->name);          // each search overwrites the key with the record it has found
			result = cache_find(task->cache, &task->query);
			if (FAILED(result))
			{
				task->result = result;
				task->state = k_lookup_failed;
				goto done;
			}
			// of all names that fit, the longest one that is still valid
			while (task->query.found)
			{
				if (CompareFileTime(&task->record.expires, &now) > 0)
				{
					if (wcslen(best.name) < wcslen(task->record.name))
						best = task->record;
				}
				else
					expired = 1;
				wcscpy(task->record.name, task->name);
				result = cache_find_next(task->cache, &task->query);
				if (FAILED(result))
				{
					task->result = result;
					task->state = k_lookup_failed;
					goto done;
				}
			}
			if (wcslen(best.name) > 0)
			{
				task->state = k_lookup_save_cache;
				result = 0;
				SetEvent(task->event);
				// as in the original too much is copied: the size is that of the whole record, not of what follows `server`. What is
				// in memory behind `best` gets into task->name, so that the search for old records below looks for another name
				// and may leave them in the file
				memcpy(&task->record.server, &best.server, sizeof(best));
			}
			else
			{
				task->request = (s_request *)heap_allocate_cleared(sizeof(s_request), k_tag_lookup);
				if (task->request == 0)
				{
					result = E_OUTOFMEMORY;
					task->result = result;
					break;
				}
				task->state = k_lookup_ask;
				result = 0;
				SetEvent(task->event);
			}
			if (expired)                            // to remove the records whose time has run out it searches once more
			{
				memset(&best, 0, sizeof(best));
				cache_set_compare(task->cache, online_storage_lookup_fits);
				task->query.key = best.name;
				wcscpy(best.name, task->name);
				result = cache_find(task->cache, &task->query);
				while (SUCCEEDED(result) && task->query.found)
				{
					// as in the original this looks at the record of the search before, not at the one just found, which is in
					// `best`. So one time decides about all: if the name has a valid record nothing is removed, else the last record of
					// that search counts for each
					if (CompareFileTime(&task->record.expires, &now) < 0)
						cache_remove(task->cache, &task->query);
					wcscpy(best.name, task->name);
					result = cache_find_next(task->cache, &task->query);
				}
			}
		}
		break;
	// With no usable record, ask the server for the full name in UTF-8.
	case k_lookup_ask:
		text_to_utf8(&task->length, (byte *)task->text, task->name);
		result = web_request_init(k_service_file_names, k_lookup_method, "/stfd/resolvename.ashx", (byte *)&task->answer, sizeof(task->answer),
			g_online_storage_lookup_headers, g_online_storage_lookup_headers_size, (const byte *)&task->length,
			task->length + sizeof(task->length), k_long_timeout, task->event, task->request, 0, 0);
		if (FAILED(result))
		{
			task->result = result;
			task->state = k_lookup_failed;         // as in the original without effect: the next line sets another state
		}
		task->state = k_lookup_wait_answer;
		break;
	case k_lookup_wait_answer:
		result = task_continue(task->request);
		if (result == 0)
			break;
		if (result != k_online_done)
		{
			task->state = k_lookup_failed;
			task->result = result;
			break;
		}
		{
			// Keep the answer even if the cache cannot save it.
			memset(&task->record, 0, sizeof(task->record));
			task->record.server = task->answer.server;
			task->record.expires = task->answer.expires;
			if (task->cache != 0)
			{
				task->state = k_lookup_store;
				result = 0;
				SetEvent(task->event);
				goto done;
			}
			else
			{
				SERVER_IS_FOUND;
			}
		}
		break;
	case k_lookup_store:
		{
			// the name in the answer may be shorter than what was asked for; it then stands for all names that go on with a point after it
			if (MultiByteToWideChar(CP_UTF8, 0, task->answer.name, task->answer.name_length, task->record.name,
				sizeof(task->record.name) / 2 - 1) == 0 && task->answer.name_length != 0)
			{
				task->result = k_lookup_found;
				task->state = k_lookup_done;
				break;
			}
			// Restore the usual cache comparison before storing the name from the reply.
			cache_set_compare(task->cache, 0);
			result = cache_store(task->cache, task->cache_task, task->record.name, 0, k_save_now);
			if (FAILED(result))
			{
				SERVER_IS_FOUND;
				break;
			}
			task->state = k_lookup_wait_store;
		}
		break;
	case k_lookup_wait_store:
		result = task_continue(task->cache_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			SERVER_IS_FOUND;
			break;
		}
		task->state = k_lookup_save_cache;
		result = 0;
		SetEvent(task->event);
		goto done;
	case k_lookup_save_cache:
		if (FAILED(cache_save_and_close(task->cache, task->cache_task)))
		{
			SERVER_IS_FOUND;
			break;
		}
		task->state = k_lookup_wait_save;
		// falls through to the next case
	case k_lookup_wait_save:
		result = task_continue(task->cache_task);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			SERVER_IS_FOUND;
			task->cache = 0;
		}
		else
		{
			SERVER_IS_FOUND;
		}
		break;
	case k_lookup_failed:
	case k_lookup_done:
		result = task->result;
		break;
	}
done:               // An error or a request for another call can skip the rest of the switch.
	return result;
}

// Turns the address of a server into one that the network can use for the storage service, and keeps it. If it is another one than
// before, the connection to the earlier one is closed. Returns the error of the network if the address cannot be used.
// @retail 0x3c8a68
HRESULT c_client::storage_open_server(dword address, dword *out)
{
	HRESULT result = network_address_for_server(address, k_service_storage, &address);
	if (result == 0)
	{
		if (memcmp(&address, &server_address, sizeof(address)) != 0)
		{
			if (server_address != 0)
				XNetUnregisterInAddr(server_address);
			server_address = address;
		}
		*out = address;
	}
	return result;
}

// Starts to look for the server of a stored file, with or without the cache file; if the opening of that cannot begin the server is asked at
// once, but an error that comes while it is opened ends the look-up (storage_lookup_run). `pooled`: the memory is from the heap of the
// library itself. Returns E_OUTOFMEMORY if there is none. As in the original a task that is not pooled is not freed if there is no memory for
// its request; all callers here ask for a pooled one.
// @retail 0x3c8ab3
HRESULT c_client::storage_lookup_start(const wchar *name, long no_cache, long pooled, void *event, s_lookup_task **out)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_lookup_task *task = (s_lookup_task *)allocate(pooled, sizeof(s_lookup_task), k_tag_lookup);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->pooled = pooled;
	online_storage_lookup_get_host(name, task->name);
	task_init(task);
	task->result = E_FAIL;
	task->run = &c_client::storage_lookup_run;
	task->cleanup = &c_client::storage_lookup_close;
	task->event = event;
	if (no_cache == 0)
	{
		task->state = k_lookup_open_cache;
		task->request_pooled = 1;
		result = cache_open(k_cache_kind_server_names, 0, event, pooled, &task->cache, &task->cache_task);
		if (SUCCEEDED(result))
			goto started;
		task->cache = 0;
		task->cache_task = 0;
	}
	task->request_pooled = pooled;
	task->request = (s_request *)allocate(pooled, sizeof(s_request), k_tag_lookup);
	if (task->request == 0)
	{
		result = E_OUTOFMEMORY;
		if (task->pooled)
			heap_free(task);
		goto done;
	}
	result = 0;
	task->state = k_lookup_ask;
started:
	*out = task;
done:
	return result;
}
