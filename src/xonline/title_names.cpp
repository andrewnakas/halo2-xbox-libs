// Online library: names of titles, as for a list of friends that says what each one plays. Begin with title_names_start: it makes a task, and
// with the first one the cache c_title_names. title_name_get then gives a name at once, or an empty text and notes that it is wanted. The
// task (run_names_task) looks for all that is wanted in the cache file, asks the service for texts for the rest, and returns k_online_news
// when there is a new name, so that the title asks again. Several tasks may wait; only one of them, `current`, does the work.
// At the end are two small questions about a title: is it the running one, and is it of the same publisher?
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_most_failures 2                      // then the server is not asked again
#define k_most_title_name 0x27                       // characters of a name in an answer; a longer one becomes an empty text
#define k_title_names_version 1                // of the request

// tags of the memory blocks
#define k_title_names_tag 0x802b
#define k_title_names_task_tag 0x802c

// c_title_names.state
#define k_title_names_open 0                   // opens the file
#define k_title_names_find 1                   // looks in the file for the next name that is missing
#define k_title_names_read 2
#define k_title_names_ask 3                    // asks the server for up to four names
#define k_title_names_wait_answer 4
#define k_title_names_take 5                   // takes one name after the other from the answer
#define k_title_names_close 6
#define k_title_names_idle 7                   // waits until a name is wanted

// Fills in a new cache without names. Returns the cache.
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
	state = k_title_names_idle;
	memset(items, 0, sizeof(items));
	memset(names, 0, sizeof(names));
	return this;
}

// Lets the first task do the work if none does, and sets the event of the one that works.
// @retail 0x3b3c31
void c_title_names::next_names_task()
{
	if (current == 0 && first != 0)
	{
		current = first;
		state = k_title_names_idle;
	}
	if (current != 0)
		SetEvent(current->event);
}

// Makes room: removes one entry with its name: the last one of the running title, or the first entry if there is none of it. Returns
// E_UNEXPECTED if there are no entries. As in the original the search begins one place after the last entry, which is behind the whole list if
// the cache is full. If the id of the running title stands there, as an entry that was removed before leaves it, that place is taken, and then
// the length of what is moved up becomes -1 entries, almost 4 GB, which the game does not survive.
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
		size = (wcslen(name) + 1) * sizeof(wchar);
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

// Gives up what the working task has open: the task of the file, the file and the request to the server.
__forceinline void close_file_and_request(c_title_names *names)
{
	if (names->file_task != 0)
	{
		names->client->task_close(names->file_task);
		names->file_task = 0;
	}
	if (names->file != 0)
	{
		names->client->cache_close((c_cache *)names->file);
		names->file = 0;
	}
	if (names->request != 0)
	{
		names->client->task_close(names->request);
		names->request = 0;
	}
}

// Takes a task out of the list. If it was at work its file and request are closed and the next one takes over. Returns 1 when no task is left,
// else 0; E_UNEXPECTED if the task is not in the list.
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
		close_file_and_request(this);
		current = 0;
		next_names_task();
	}
	return first == 0;
}

// Puts an entry without a name in front; the task will look for the name. If the cache is full another entry goes.
// @retail 0x3b3db2
HRESULT c_title_names::ask_for_name(dword title_id, word language)
{
	if (count >= sizeof(items) / sizeof(items[0]))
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

// Stores the name of an entry. If the room for names is full, one entry goes first; as in the original it is not tested whether the name
// fits then. Returns 0, 1 if there is no entry for this name, or the error of drop_name.
// @retail 0x3b3dfc
HRESULT c_title_names::store_name(dword title_id, word language, const wchar *name)
{
	dword size = (wcslen(name) + 1) * sizeof(wchar);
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

// Takes a task for names out of the list and frees it; with the last one the cache is freed too (cleanup function of the task).
// @retail 0x3b3e92
void c_client::title_names_end(s_title_names_task *task)
{
	if (title_names->remove_names_task(task) == 1)
	{
		memory_free(title_names, k_title_names_tag);
		title_names = 0;
	}
	memory_free(task, k_title_names_task_tag);
}

// Copies the name of a title in a language; `size` is the room in characters, at least 1. If there is no entry for the name yet, the text is
// empty and the search begins; it is also empty while the search goes on, and when no name was found. Each question moves the entry one
// place forward, away from the end. Returns 0, or the error of ask_for_name.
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

// ---- the steps of run_names_task

// Writes the request for the service: the language of the first name that is missing, and up to four titles whose name is missing in it.
__forceinline void write_request(c_title_names *names)
{
	names->request_body = (s_title_name_request *)names->request_buffer;
	names->next_title_id = ((s_title_name_request *)names->request_buffer)->title_ids;
	names->request_size = sizeof(s_title_name_request) - sizeof(names->request_body->title_ids);
	names->request_body->version = k_title_names_version;
	names->request_body->count = 0;
	names->request_body->language = 0;
	for (dword i = 0; i < names->count; i++)
	{
		if (names->request_body->count >= k_most_requested)
			break;
		if (names->items[i].name == 0 && (names->request_body->count == 0 || names->request_body->language == names->items[i].language))
		{
			names->request_size += sizeof(dword);
			names->request_body->language = names->items[i].language;
			names->request_body->count++;
			*names->next_title_id = names->items[i].title_id;
			names->next_title_id++;
		}
	}
}

// Looks for the name of entry `i` in the file. If it is there, query.found is set. `record` is the question, and later gets the answer.
static __forceinline HRESULT find_name(c_title_names *names, dword i)
{
	memset(&names->record, 0, sizeof(names->record));
	names->record.title_id = names->items[i].title_id;
	names->record.language = names->items[i].language;
	memset(&names->query, 0, sizeof(names->query));
	names->query.key = &names->record;
	names->query.data = &names->record;
	names->query.data_size = sizeof(names->record);
	return names->client->cache_find((c_cache *)names->file, &names->query);
}

// Reads the next name of the answer, `length` bytes of UTF-8, into `record`, with the title that was asked for at this place, and moves past both.
static __forceinline void read_name(c_title_names *names, const word *length)
{
	memset(&names->record, 0, sizeof(names->record));
	names->record.title_id = *names->next_title_id;
	names->record.language = names->request_body->language;
	names->record.name[MultiByteToWideChar(CP_UTF8, 0, (char *)names->answer_buffer + names->answer_position, *length, names->record.name, k_most_title_name)] = 0;
	names->answer_position += *length;
	names->next_title_id++;
}

// True if there is an entry whose name is still wanted.
static __forceinline bool is_name_missing(const c_title_names *names)
{
	for (dword i = 0; i < names->count; i++)
	{
		if (names->items[i].name == 0)
			return true;
	}
	return false;
}

// ----

// Looks for the missing names in the file, asks the service for texts for the rest, four of one language at a time, and keeps those in the file
// (run function of the task). Returns k_online_news when a new name has come, else 0: the task never ends by itself, and an error is not
// returned, it only closes file and request, and the next call begins again. An answer that is too short or has another number of names starts
// the search in the file once more. After two failures in a row the names that are still missing become empty texts; an answer that ends right
// after a name sets the count of the failures back, even if names are missing in it. As in the original an answer whose status is not
// k_http_ok, but is no error either (below 400), stops the task for good: the state stays k_title_names_wait_answer, each further call finds the
// same answer, and no more names come.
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
	case k_title_names_open:
		// opens the file; the next state waits until that is done
		result = client->cache_open(k_cache_kind_title_names, 0, task->event, k_from_own_heap, (c_cache **)&file, (c_cache_task **)&file_task);
		if (FAILED(result))
			break;
		state = k_title_names_find;
		// falls through to the next case
	case k_title_names_find:
	{
		// goes through the names that are missing. One that is in the file is read, and then this state comes again; if none of them is, the
		// server is asked, or the file is closed
		long missing = 0;
		result = client->task_continue(file_task);
		if (result != k_online_done)
			break;
		for (i = 0; i < count; i++)
		{
			if (items[i].name == 0)
			{
				result = find_name(this, i);
				if (FAILED(result))
					goto failed;
				// a name that is found always has to be read: this file keeps no latest entry, so that `pending` is never 0 then
				if (query.found != 0 && query.pending != 0)
				{
					result = client->cache_read((c_cache *)file, (c_cache_task *)file_task, &query);
					if (FAILED(result))
						goto failed;
					state = k_title_names_read;
					break;                    // out of the loop, on to the next state
				}
				if (failures < k_most_failures)
					missing = 1;
				else
					store_name(record.title_id, record.language, (const wchar *)L"");
			}
		}
		if (i >= count)
		{
			if (missing && failures < k_most_failures)
				state = k_title_names_ask;
			else
			{
				result = client->cache_save_and_close((c_cache *)file, (c_cache_task *)file_task);
				file = 0;
				if (FAILED(result))
					goto failed;
				state = k_title_names_close;
			}
			SetEvent(task->event);
			break;
		}
	}
	// falls through to the next case
	case k_title_names_read:
		// waits until the name is read and takes it
		result = client->task_continue(file_task);
		if (result != k_online_done)
			break;
		result = store_name(record.title_id, record.language, record.name);
		if (FAILED(result))
			goto failed;
		if (record.name[0] != 0)
			found = 1;
		state = k_title_names_find;
		SetEvent(task->event);
		break;
	case k_title_names_ask:
	{
		// asks for the first names that are missing
		dword limit = sizeof(answer_buffer);
		write_request(this);
		if (request_body->count == 0)
		{
			state = k_title_names_find;
			SetEvent(task->event);
			break;
		}
		result = client->web_request_send(k_service_texts, k_texts_method, "/msgserver/msgserver.ashx", answer_buffer, &limit, 0, 0,
			request_buffer, request_size, k_long_timeout, task->event, k_from_own_heap, &request);
		if (FAILED(result))
		{
			failures++;
			break;
		}
		next_title_id = ((s_title_name_request *)request_buffer)->title_ids;
		state = k_title_names_wait_answer;
	}
	// falls through to the next case
	case k_title_names_wait_answer:
	{
		// waits for the answer and checks that it has as many names as were asked for
		byte *data = 0;
		dword status = 0;
		dword size = 0;
		qword done, total;
		result = client->task_continue(request);
		if (FAILED(result))
			failures++;
		if (result != k_online_done)
			break;
		result = client->web_request_get_results(request, &data, &size, &done, &total, &status, 0);
		if (FAILED(result) || data == 0 || status != k_http_ok)
		{
			failures++;
			goto done;
		}
		answer = data;
		answer_size = size;
		answer_position = 0;
		client->task_close(request);
		request = 0;
		// the answer: how many names, then for each one its length and the text
		if (answer_size < sizeof(word) || *(word *)answer != request_body->count)
		{
			failures++;
			state = k_title_names_find;
			SetEvent(task->event);
			break;
		}
		answer_position += sizeof(word);
		state = k_title_names_take;
	}
	// falls through to the next case
	case k_title_names_take:
		// one name of the answer: into the cache and into the file, whose task is waited for before the next one. The names come in the order
		// of the request
		result = client->task_continue(file_task);
		if (result != k_online_done)
			break;
		if (answer_size > answer_position && answer_size - answer_position >= sizeof(word))
		{
			word *length = (word *)(answer + answer_position);
			answer_position += sizeof(word);
			if (answer_size - answer_position >= *length && (byte *)next_title_id < (byte *)request_body + request_size)
			{
				read_name(this, length);
				result = store_name(record.title_id, record.language, record.name);
				if (FAILED(result))
					goto failed;
				if (record.name[0] != 0)
				{
					found = 1;
					result = client->cache_store((c_cache *)file, (c_cache_task *)file_task, &record, &record, k_save_now);
					if (FAILED(result))
						goto failed;
				}
				state = k_title_names_take;
				SetEvent(task->event);
				break;
			}
		}
		else if (answer_size != answer_position)
			failures++;
		else
			failures = 0;
		state = k_title_names_find;
		SetEvent(task->event);
		break;
	case k_title_names_close:
		// waits until the file is saved and closed
		result = client->task_continue(file_task);
		if (result != k_online_done)
			break;
		client->task_close(file_task);
		file_task = 0;
		state = k_title_names_idle;
		// falls through to the next case
	case k_title_names_idle:
		// starts over if a name is missing
		if (is_name_missing(this))
		{
			state = k_title_names_open;
			SetEvent(task->event);
		}
		break;
	default:
		return 0;
	}
done:
	if (FAILED(result))
		goto failed;
	if (found)
		return k_online_news;
	return 0;
failed:
	close_file_and_request(this);
	state = k_title_names_idle;
	return 0;
}

// Copies the name of a title, or an empty text as long as it is not known. `size` is the room in characters, at least 1. For the title id 0,
// and without a task for names, nothing is looked for. Returns 0, the error of get_name, or k_online_not_started without a client.
// @retail 0x3b45fc
HRESULT c_client::title_name_get(dword title_id, word language, dword size, wchar *out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = 0;
	if (title_id != 0 && title_names != 0)
		result = title_names->get_name(title_id, language, size, out);
	else if (size > 0)
		*out = 0;
	return result;
}

// Does the next step of the search for names, see run_names_task (run function of the task).
// @retail 0x3b4630
HRESULT c_client::title_names_run(s_title_names_task *task)
{
	return title_names->run_names_task(task);
}

// Starts a task that looks for the names of titles; the first one makes the cache. Returns E_OUTOFMEMORY without memory, and *out is 0 then.
// Without a client it returns k_online_not_started and leaves *out alone.
// @retail 0x3b463b
HRESULT c_client::title_names_start(void *event, s_title_names_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = 0;
	*out = 0;
	s_title_names_task *task = (s_title_names_task *)memory_allocate(sizeof(s_title_names_task), k_title_names_task_tag);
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
		title_names = (c_title_names *)memory_allocate(sizeof(c_title_names), k_title_names_tag);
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
		memory_free(task, k_title_names_task_tag);
	return result;
}

// Returns true if this is the running title.
// @retail 0x3b4740
long c_client::title_is_same(dword other)
{
	return other == title_id;
}

// Returns true if the upper half of the title id, the publisher, is that of the running title.
// @retail 0x3b474f
long c_client::title_is_same_publisher(dword other)
{
	return ((title_id ^ other) & 0xffff0000) == 0;
}
