// Online library: names of titles: a small cache, filled from a file or by the message server. At the end small questions about
// messages and titles.
// @flags /O1 /Oi
#include "xonline_lib.h"

// tags of the memory blocks
#define TITLE_NAMES_TAG 0x802b
#define TITLE_NAMES_TASK_TAG 0x802c

// c_title_names.state
#define TITLE_NAMES_OPEN 0                   // opens the file
#define TITLE_NAMES_FIND 1                   // looks in the file for the next name that is missing
#define TITLE_NAMES_READ 2
#define TITLE_NAMES_ASK 3                    // asks the server for up to four names
#define TITLE_NAMES_WAIT_ANSWER 4
#define TITLE_NAMES_TAKE 5                   // takes one name after the other from the answer
#define TITLE_NAMES_CLOSE 6
#define TITLE_NAMES_IDLE 7
#define TITLE_NAMES_FILE 7                   // number of the file with the names

// Empties the cache of names.
// @retail 0x3b3bb9
c_title_names *c_title_names::init_names(c_client *client_, dword title_id_)
{
	first = 0;
	client = client_;
	title_id = title_id_;
	current = 0;
	count = 0;
	used = 0;
	file = 0;
	file_task = 0;
	failures = 0;
	request = 0;
	request_size = 0;
	request_body = 0;
	next_title_id = 0;
	answer_size = 0;
	answer_position = 0;
	state = TITLE_NAMES_IDLE;
	memset(items, 0, sizeof(items));
	memset(names, 0, sizeof(names));
	return this;
}

// Lets the first task do the work if none does, and wakes it.
// @retail 0x3b3c31
void c_title_names::next_names_task()
{
	if (current == 0 && first != 0)
	{
		current = first;
		state = TITLE_NAMES_IDLE;
	}
	if (current != 0)
		function_2d61cb(current->event);
}

// Makes room: removes one entry with its name. It looks for the entry of the running title from the end, and takes the newest
// if there is none.
// @retail 0x3b3c57
HRESULT c_title_names::drop_name()
{
	dword i = count;
	if (i == 0)
		return E_UNEXPECTED;
	for (; i > 0; i--)
		if (items[i].title_id == title_id)
			break;
	dword size = 0;
	wchar *name = items[i].name;
	if (name != 0)
	{
		size = (wcslen(name) + 1) * 2;
		memmove(name, size + (byte *)name, names + used - (byte *)name - size);
		for (dword j = 0; j < count; j++)
			if (items[j].name > name)
				items[j].name = (wchar *)((byte *)items[j].name - size);
	}
	else
		size = 0;
	memmove(&items[i], &items[i + 1], (count - i - 1) * sizeof(s_title_name));
	used -= size;
	count--;
	return 0;
}

// Takes a task out of the list. If it was at work its file and request are closed and the next one takes over. Returns 1 when
// no task is left.
// @retail 0x3b3d12
HRESULT c_title_names::remove_names_task(s_title_names_task *task)
{
	s_title_names_task *before = 0;
	s_title_names_task *place = first;
	while (place != 0 && place != task)
	{
		before = place;
		place = place->next;
	}
	if (place == 0)
		return E_UNEXPECTED;
	if (before != 0)
		before->next = place->next;
	else
		first = place->next;
	place->next = 0;
	if (task == current)
	{
		if (file_task != 0)
		{
			client->task_close(file_task);
			file_task = 0;
		}
		if (file != 0)
		{
			client->cache_close((c_cache *)file);
			file = 0;
		}
		if (request != 0)
		{
			client->task_close(request);
			request = 0;
		}
		current = 0;
		next_names_task();
	}
	return first == 0;
}

// Puts an entry without a name in front; the task will look for the name.
// @retail 0x3b3db2
HRESULT c_title_names::ask_for_name(dword title_id, word language)
{
	if (count >= 100)
	{
		HRESULT result = drop_name();
		if (FAILED(result))
			return result;
	}
	memmove(&items[1], items, count * sizeof(s_title_name));
	items[0].title_id = title_id;
	items[0].language = language;
	items[0].name = 0;
	count++;
	return 0;
}

// Stores the name of an entry. Returns 1 if there is no such entry.
// @retail 0x3b3dfc
HRESULT c_title_names::store_name(dword title_id, word language, const wchar *name)
{
	dword size = (wcslen(name) + 1) * 2;
	if (used + size > sizeof(names))
	{
		HRESULT result = drop_name();
		if (FAILED(result))
			return result;
	}
	for (dword i = 0; i < count; i++)
	{
		if (items[i].title_id == title_id && items[i].language == language)
		{
			memcpy(names + used, name, size);
			items[i].name = (wchar *)(names + used);
			used += size;
			return 0;
		}
	}
	return 1;
}

// Clean-up of a task; the last one frees the cache.
// @retail 0x3b3e92
void c_client::title_names_end(s_title_names_task *task)
{
	if (title_names->remove_names_task(task) == 1)
	{
		memory_free(title_names, TITLE_NAMES_TAG);
		title_names = 0;
	}
	memory_free(task, TITLE_NAMES_TASK_TAG);
}

// Copies the name of a title in a language. If it is not known the text is empty and the search for it begins; a name that is
// asked for moves one place forward.
// @retail 0x3b3ed6
HRESULT c_title_names::get_name(dword title_id, word language, dword size, wchar *out)
{
	for (dword i = 0; i < count; i++)
	{
		if (items[i].title_id == title_id && items[i].language == language)
		{
			if (items[i].name != 0)
			{
				wcsncpy(out, items[i].name, size);
				out[size - 1] = 0;
			}
			else
				*out = 0;
			if (i > 0)
			{
				s_title_name saved = items[i - 1];
				items[i - 1] = items[i];
				items[i] = saved;
			}
			return 0;
		}
	}
	*out = 0;
	HRESULT result = ask_for_name(title_id, language);
	if (SUCCEEDED(result))
		next_names_task();
	return result;
}

// Run: looks for the missing names in the file, asks the message server for the rest, four at a time, and keeps those in the
// file. Tells when a new name has come.
// @retail 0x3b3f83
HRESULT c_title_names::run_names_task(s_title_names_task *task)
{
	HRESULT result = 0;
	long found = 0;
	dword i;
	if (task != current)
		return 0;
	switch (state)
	{
	case TITLE_NAMES_OPEN:
		result = client->cache_open(TITLE_NAMES_FILE, 0, task->event, 1, (c_cache **)&file, (c_cache_task **)&file_task);
		if (FAILED(result))
			break;
		state = TITLE_NAMES_FIND;
	case TITLE_NAMES_FIND:
	{
		long missing = 0;
		result = client->task_continue(file_task);
		if (result != ONLINE_DONE)
			break;
		for (i = 0; i < count; i++)
		{
			if (items[i].name == 0)
			{
				memset(&record, 0, sizeof(record));
				record.title_id = items[i].title_id;
				record.language = items[i].language;
				memset(&query, 0, sizeof(query));
				query.key = &record;
				query.data = &record;
				query.data_size = sizeof(record);
				result = client->cache_find((c_cache *)file, &query);
				if (FAILED(result))
					goto failed;
				if (query.found != 0 && query.pending != 0)
				{
					result = client->cache_read((c_cache *)file, (c_cache_task *)file_task, &query);
					if (FAILED(result))
						goto failed;
					state = TITLE_NAMES_READ;
					break;
				}
				if (failures < 2)
					missing = 1;
				else
					store_name(record.title_id, record.language, (const wchar *)L"");
			}
		}
		if (i >= count)
		{
			if (missing && failures < 2)
				state = TITLE_NAMES_ASK;
			else
			{
				result = client->cache_save_and_close((c_cache *)file, (c_cache_task *)file_task);
				file = 0;
				if (FAILED(result))
					goto failed;
				state = TITLE_NAMES_CLOSE;
			}
			function_2d61cb(task->event);
			break;
		}
	}
	case TITLE_NAMES_READ:
		result = client->task_continue(file_task);
		if (result != ONLINE_DONE)
			break;
		result = store_name(record.title_id, record.language, record.name);
		if (FAILED(result))
			goto failed;
		if (record.name[0] != 0)
			found = 1;
		state = TITLE_NAMES_FIND;
		function_2d61cb(task->event);
		break;
	case TITLE_NAMES_ASK:
	{
		dword limit = sizeof(answer_buffer);
		request_body = (s_title_name_request *)request_buffer;
		next_title_id = ((s_title_name_request *)request_buffer)->title_ids;
		request_size = 6;
		request_body->version = 1;
		request_body->count = 0;
		request_body->language = 0;
		for (dword i = 0; i < count; i++)
		{
			if (request_body->count >= 4)
				break;
			if (items[i].name == 0 && (request_body->count == 0 || request_body->language == items[i].language))
			{
				request_size += 4;
				request_body->language = items[i].language;
				request_body->count++;
				*next_title_id = items[i].title_id;
				next_title_id++;
			}
		}
		if (request_body->count == 0)
		{
			state = TITLE_NAMES_FIND;
			function_2d61cb(task->event);
			break;
		}
		result = client->web_request_send(SERVICE_TEXTS, 0, "/msgserver/msgserver.ashx", answer_buffer, &limit, 0, 0, request_buffer, request_size, 60000, task->event, 1, &request);
		if (FAILED(result))
		{
			failures++;
			break;
		}
		next_title_id = ((s_title_name_request *)request_buffer)->title_ids;
		state = TITLE_NAMES_WAIT_ANSWER;
	}
	case TITLE_NAMES_WAIT_ANSWER:
	{
		byte *data = 0;
		dword status = 0;
		dword size = 0;
		qword done, total;
		result = client->task_continue(request);
		if (FAILED(result))
			failures++;
		if (result != ONLINE_DONE)
			break;
		result = client->web_request_get_results(request, &data, &size, &done, &total, &status, 0);
		if (FAILED(result) || data == 0 || status != HTTP_OK)
		{
			failures++;
			goto done;
		}
		answer = data;
		answer_size = size;
		answer_position = 0;
		client->task_close(request);
		request = 0;
		if (answer_size < 2 || *(word *)answer != request_body->count)
		{
			failures++;
			state = TITLE_NAMES_FIND;
			function_2d61cb(task->event);
			break;
		}
		answer_position += 2;
		state = TITLE_NAMES_TAKE;
	}
	case TITLE_NAMES_TAKE:
		result = client->task_continue(file_task);
		if (result != ONLINE_DONE)
			break;
		if (answer_size > answer_position && answer_size - answer_position >= 2)
		{
			word *length = (word *)(answer + answer_position);
			answer_position += 2;
			if (answer_size - answer_position >= *length && (byte *)next_title_id < (byte *)request_body + request_size)
			{
				memset(&record, 0, sizeof(record));
				record.title_id = *next_title_id;
				record.language = request_body->language;
				record.name[MultiByteToWideChar(CP_UTF8, 0, (char *)answer_buffer + answer_position, *length, record.name, 0x27)] = 0;
				answer_position += *length;
				next_title_id++;
				result = store_name(record.title_id, record.language, record.name);
				if (FAILED(result))
					goto failed;
				if (record.name[0] != 0)
				{
					found = 1;
					result = client->cache_store((c_cache *)file, (c_cache_task *)file_task, &record, &record, 1);
					if (FAILED(result))
						goto failed;
				}
				state = TITLE_NAMES_TAKE;
				function_2d61cb(task->event);
				break;
			}
		}
		else if (answer_size != answer_position)
			failures++;
		else
			failures = 0;
		state = TITLE_NAMES_FIND;
		function_2d61cb(task->event);
		break;
	case TITLE_NAMES_CLOSE:
		result = client->task_continue(file_task);
		if (result != ONLINE_DONE)
			break;
		client->task_close(file_task);
		file_task = 0;
		state = TITLE_NAMES_IDLE;
	case TITLE_NAMES_IDLE:
		for (i = 0; i < count; i++)
		{
			if (items[i].name == 0)
			{
				state = TITLE_NAMES_OPEN;
				function_2d61cb(task->event);
				break;
			}
		}
		break;
	default:
		return 0;
	}
done:
	if (FAILED(result))
		goto failed;
	if (found)
		return ONLINE_NEWS;
	return 0;
failed:
	if (file_task != 0)
	{
		client->task_close(file_task);
		file_task = 0;
	}
	if (file != 0)
	{
		client->cache_close((c_cache *)file);
		file = 0;
	}
	if (request != 0)
	{
		client->task_close(request);
		request = 0;
	}
	state = TITLE_NAMES_IDLE;
	return 0;
}

// The name of a title, or an empty text as long as it is not known.
// @retail 0x3b45fc
HRESULT c_client::title_name_get(dword title_id, word language, dword size, wchar *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = 0;
	if (title_id != 0 && title_names != 0)
		result = title_names->get_name(title_id, language, size, out);
	else if (size > 0)
		*out = 0;
	return result;
}

// Run of a task that looks for names.
// @retail 0x3b4630
HRESULT c_client::title_names_run(s_title_names_task *task)
{
	return title_names->run_names_task(task);
}

// Starts a task that looks for the names of titles; the first one makes the cache.
// @retail 0x3b463b
HRESULT c_client::title_names_start(void *event, s_title_names_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = 0;
	*out = 0;
	s_title_names_task *task = (s_title_names_task *)memory_allocate(sizeof(s_title_names_task), TITLE_NAMES_TASK_TAG);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task_init(task);
	task->next = 0;
	task->run = &c_client::title_names_run;
	task->cleanup = &c_client::title_names_end;
	task->event = event;
	if (title_names == 0)
	{
		title_names = (c_title_names *)memory_allocate(sizeof(c_title_names), TITLE_NAMES_TAG);
		if (title_names == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		title_names->init_names(this, title_id);
	}
	title_names->add(task);
	*out = task;
	task = 0;
done:
	if (task != 0)
		memory_free(task, TITLE_NAMES_TASK_TAG);
	return result;
}

// The same for messages to the notification server: always 2.
// @retail 0x3b4722
dword __stdcall online_notification_method(dword)
{
	return 2;
}

// The same for a message to one of the two servers.
// @retail 0x3b4728
dword __stdcall online_friends_method(dword server, dword message)
{
	return server == 0 ? online_presence_method(message) : 2;
}

// True if this is the running title.
// @retail 0x3b4740
long c_client::title_is_same(dword other)
{
	return other == title_id;
}

// True if the upper half of the title id, the publisher, is that of the running title.
// @retail 0x3b474f
long c_client::title_is_same_publisher(dword other)
{
	return ((title_id ^ other) & 0xffff0000) == 0;
}
