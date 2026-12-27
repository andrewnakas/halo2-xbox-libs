// Online library: the server that a name stands for: from a file with earlier answers, or from the server for names.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	wchar *__cdecl wcschr(const wchar *, wchar);
	wchar __cdecl towlower(wchar);
}

#define LOOKUP_FOUND 0x1500f1            // the end of a look-up that found a server
#define TAG_LOOKUP 0x50

// s_lookup_task.state
#define LOOKUP_OPEN_CACHE 0
#define LOOKUP_SEARCH_CACHE 1
#define LOOKUP_ASK 2
#define LOOKUP_WAIT_ANSWER 3
#define LOOKUP_STORE 4
#define LOOKUP_WAIT_STORE 5
#define LOOKUP_SAVE_CACHE 6
#define LOOKUP_WAIT_SAVE 7
#define LOOKUP_FAILED 8
#define LOOKUP_DONE 9

#define CACHE_SERVER_NAMES 10            // kind of cache file

extern const char *g_online_storage_lookup_headers;
extern dword g_online_storage_lookup_headers_size;

void __stdcall network_close_channel(dword address);

// Ends a look-up and frees it.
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
			memory_free(task->request, TAG_LOOKUP);
		task->request = 0;
	}
	if (task->pooled)
		heap_free(task);
	else
		memory_free(task, TAG_LOOKUP);
}

// The server that was found.
// @retail 0x3c850a
HRESULT c_client::storage_lookup_get_result(s_lookup_task *task, s_server_address *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (task->state == LOOKUP_DONE)
		*out = task->record.server;
	return task->result;
}

// is the first name the beginning of the second one, up to a point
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

// the server part of a name: between the second and the third slash
// @retail 0x3c85a0
void __stdcall online_storage_lookup_get_host(const wchar *name, wchar *out)
{
	const wchar *start = wcschr(name + 1, '/') + 1;
	const wchar *end = wcschr(start, '/');
	wcsncpy(out, start, end - start);
}

// Looks for the name in the file with earlier answers and takes the longest one that fits and is still valid; else asks the
// server and stores the answer.
// @retail 0x3c85d2
HRESULT c_client::storage_lookup_run(s_lookup_task *task)
{
	HRESULT result = 0;
	switch (task->state)
	{
	case LOOKUP_OPEN_CACHE:
		result = task_continue(task->cache_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			task->result = result;
			task->state = LOOKUP_FAILED;
			goto done;
		}
		task->state = LOOKUP_SEARCH_CACHE;
		result = 0;
		function_2d61cb(task->event);
		goto done;
	case LOOKUP_SEARCH_CACHE:
		{
			s_name_record best;
			s_time now;
			long expired;
			memset(&best, 0, sizeof(best));
			function_3303f3(&now);
			expired = 0;
			cache_set_compare(task->cache, online_storage_lookup_fits);
			task->query.key = task->record.name;
			wcscpy(task->record.name, task->name);
			result = cache_find(task->cache, &task->query);
			if (FAILED(result))
			{
				task->result = result;
				task->state = LOOKUP_FAILED;
				goto done;
			}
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
					task->state = LOOKUP_FAILED;
					goto done;
				}
			}
			if (wcslen(best.name) > 0)
			{
				task->state = LOOKUP_SAVE_CACHE;
				result = 0;
				function_2d61cb(task->event);
				memcpy(&task->record.server, &best.server, sizeof(best));     // too much: it runs over task->name up to its end
			}
			else
			{
				task->request = (s_request *)heap_allocate_cleared(sizeof(s_request), TAG_LOOKUP);
				if (task->request == 0)
				{
					result = E_OUTOFMEMORY;
					task->result = result;
					break;
				}
				task->state = LOOKUP_ASK;
				result = 0;
				function_2d61cb(task->event);
			}
			if (expired)
			{
				memset(&best, 0, sizeof(best));
				cache_set_compare(task->cache, online_storage_lookup_fits);
				task->query.key = best.name;
				wcscpy(best.name, task->name);
				result = cache_find(task->cache, &task->query);
				while (SUCCEEDED(result) && task->query.found)
				{
					if (CompareFileTime(&task->record.expires, &now) < 0)
						cache_remove(task->cache, &task->query);
					wcscpy(best.name, task->name);
					result = cache_find_next(task->cache, &task->query);
				}
			}
		}
		break;
	case LOOKUP_ASK:
		text_to_utf8(&task->length, (byte *)task->text, task->name);
		result = web_request_init(SERVICE_FILE_NAMES, 0, "/stfd/resolvename.ashx", (byte *)&task->answer, sizeof(task->answer), g_online_storage_lookup_headers, g_online_storage_lookup_headers_size, (const byte *)&task->length, task->length + 2, 60000, task->event, task->request, 0, 0);
		if (FAILED(result))
		{
			task->result = result;
			task->state = LOOKUP_FAILED;
		}
		task->state = LOOKUP_WAIT_ANSWER;
		break;
	case LOOKUP_WAIT_ANSWER:
		result = task_continue(task->request);
		if (result == 0)
			break;
		if (result != ONLINE_DONE)
		{
			task->state = LOOKUP_FAILED;
			task->result = result;
			break;
		}
		{
			memset(&task->record, 0, sizeof(task->record));
			task->record.server = task->answer.server;
			task->record.expires = task->answer.expires;
			if (task->cache != 0)
			{
				task->state = LOOKUP_STORE;
				result = 0;
				function_2d61cb(task->event);
				goto done;
			}
			else
			{
				result = LOOKUP_FOUND;
				task->result = result;
				task->state = LOOKUP_DONE;
			}
		}
		break;
	case LOOKUP_STORE:
		{
			if (MultiByteToWideChar(CP_UTF8, 0, task->answer.name, task->answer.name_length, task->record.name, 63) == 0 && task->answer.name_length != 0)
			{
				task->result = LOOKUP_FOUND;
				task->state = LOOKUP_DONE;
				break;
			}
			cache_set_compare(task->cache, 0);
			result = cache_store(task->cache, task->cache_task, task->record.name, 0, 1);
			if (FAILED(result))
			{
				result = LOOKUP_FOUND;
				task->result = result;
				task->state = LOOKUP_DONE;
				break;
			}
			task->state = LOOKUP_WAIT_STORE;
		}
		break;
	case LOOKUP_WAIT_STORE:
		result = task_continue(task->cache_task);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			result = LOOKUP_FOUND;
			task->result = result;
			task->state = LOOKUP_DONE;
			break;
		}
		task->state = LOOKUP_SAVE_CACHE;
		result = 0;
		function_2d61cb(task->event);
		goto done;
	case LOOKUP_SAVE_CACHE:
		if (FAILED(cache_save_and_close(task->cache, task->cache_task)))
		{
			result = LOOKUP_FOUND;
			task->result = result;
			task->state = LOOKUP_DONE;
			break;
		}
		task->state = LOOKUP_WAIT_SAVE;
	case LOOKUP_WAIT_SAVE:
		result = task_continue(task->cache_task);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			task->state = LOOKUP_DONE;
			result = LOOKUP_FOUND;
			task->result = result;
			task->cache = 0;
		}
		else
		{
			task->state = LOOKUP_DONE;
			result = LOOKUP_FOUND;
			task->result = result;
		}
		break;
	case LOOKUP_FAILED:
	case LOOKUP_DONE:
		result = task->result;
		break;
	}
done:
	return result;
}

// Turns the address of a server into one that the network can use for the storage service, and keeps it. An earlier one is
// given up.
// @retail 0x3c8a68
HRESULT c_client::storage_open_server(dword address, dword *out)
{
	HRESULT result = network_address_for_server(address, SERVICE_STORAGE, &address);
	if (result == 0)
	{
		if (memcmp(&address, &server_address, sizeof(address)) != 0)
		{
			if (server_address != 0)
				network_close_channel(server_address);
			server_address = address;
		}
		*out = address;
	}
	return result;
}

// Starts to look for the server of a path, with or without the file of earlier answers.
// @retail 0x3c8ab3
HRESULT c_client::storage_lookup_start(const wchar *name, long no_cache, long pooled, void *event, s_lookup_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_lookup_task *task = (s_lookup_task *)allocate(pooled, sizeof(s_lookup_task), TAG_LOOKUP);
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
		task->state = LOOKUP_OPEN_CACHE;
		task->request_pooled = 1;
		result = cache_open(CACHE_SERVER_NAMES, 0, event, pooled, &task->cache, &task->cache_task);
		if (SUCCEEDED(result))
			goto started;
		task->cache = 0;
		task->cache_task = 0;
	}
	task->request_pooled = pooled;
	task->request = (s_request *)allocate(pooled, 0x150, TAG_LOOKUP);
	if (task->request == 0)
	{
		result = E_OUTOFMEMORY;
		if (task->pooled)
			heap_free(task);
		goto done;
	}
	result = 0;
	task->state = LOOKUP_ASK;
started:
	*out = task;
done:
	return result;
}
