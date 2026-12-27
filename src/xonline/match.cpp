// Online library: matchmaking: sessions of this console, searches, packing of attributes and reading of the results.
// @flags /O1 /Oi
#include "xonline_lib.h"

// s_match_task.kind, also the place in the table of paths at 465500
#define MATCH_SESSION 0                      // makes or changes a session
#define MATCH_SEARCH 1
#define MATCH_DELETE 2
#define MIN_ANSWER_SIZE 0x118

// tags of the memory blocks
#define MATCH_TASK_TAG 0x801b
#define MATCH_BODY_TAG 0x1c
#define MATCH_ANSWER_TAG 0x1d
#define MATCH_ROWS_TAG 0x1e

#pragma pack(push, 4)
struct s_match_row                // a session that was found: offsets of its attributes
{
	byte unknown_00[0x50];        // begins with the size of the row
	dword count;                  // 0x50
	dword offsets[1];             // 0x54
};

struct s_delete_request           // ends a session
{
	dword size;
	qword session;                // 0x4
	dword title_id;               // 0xc
};

struct s_session_request          // makes a session, or changes an old one
{
	dword size;
	qword session;                // 0x4
	dword title_id;               // 0xc
	s_network_address address;    // 0x10
	dword public_open;            // 0x34: places in the session
	dword private_open;
	dword public_filled;
	dword private_filled;
	dword count;                  // 0x44
	dword offsets[1];             // 0x48: the packed values follow
};

struct s_search_request           // looks for sessions
{
	dword size;
	dword title_id;               // 0x4
	dword query;                  // 0x8: number of the question; -1 asks for one session
	s_network_address address;    // 0xc
	word user_count;              // 0x30: users of this console
	word nat_type;                // 0x32
	dword count;                  // 0x34
	dword offsets[1];             // 0x38
};
#pragma pack(pop)

void __stdcall network_free_probe(void *);

extern const char *const g_online_match_paths[];

// Puts a session in front of the list of the last four of this console. If it is not in the list it is added, or an error if
// that is not wanted.
// @retail 0x3b303d
HRESULT c_client::match_touch_session(qword session, long add)
{
	for (dword i = 0; i < 4; i++)
	{
		if (own_sessions[i] != 0 && memcmp(&session, &own_sessions[i], sizeof(session)) == 0)
		{
			memmove(&own_sessions[1], own_sessions, i * sizeof(session));
			own_sessions[0] = session;
			return 0;
		}
	}
	if (!add)
		return MATCH_NO_SUCH_SESSION;
	memmove(&own_sessions[1], own_sessions, 3 * sizeof(session));
	own_sessions[0] = session;
	return 0;
}

// Takes a session out of the list; an error if it is not one of this console.
// @retail 0x3b30b6
HRESULT c_client::match_forget_session(qword session)
{
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (dword i = 0; i < 4; i++)
	{
		if (own_sessions[i] != 0 && memcmp(&session, &own_sessions[i], sizeof(session)) == 0)
		{
			memmove(&own_sessions[i], &own_sessions[i + 1], (3 - i) * sizeof(session));
			own_sessions[3] = *(qword *)none;
			return 0;
		}
	}
	return MATCH_NO_SUCH_SESSION;
}

// The id and the key of a session that was made.
// @retail 0x3b314c
HRESULT c_client::match_session_get_info(s_match_task *task, qword *session, xuid_t *key)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	((dword *)session)[0] = task->id_low;
	((dword *)session)[1] = task->id_high;
	struct s_four { dword a[4]; };
	*(s_four *)key = *(s_four *)task->key;
	return 0;
}

// Cuts the answer of a search into its rows and gives the list of them.
// @retail 0x3b317e
HRESULT c_client::match_search_get_results(s_match_task *task, byte ***rows, dword *count)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = 0;
	*count = 0;
	if (task->status != HTTP_OK)
		result = MATCH_FAILED;
	else
	{
		byte *data = task->answer;
		byte *row = data + 12;
		byte *end = (byte *)task->answer_size + (dword)data;
		for (dword i = 0; i < task->row_limit; i++)
		{
			if (row + 0x54 > end)
				break;
			byte *next = row + *(dword *)row;
			if (next <= end)
			{
				task->rows[i] = row;
				(*count)++;
			}
			row = next;
		}
		*rows = task->rows;
		task->row_count = *count;
	}
	return result;
}

// Copies the attributes of a session that was found into a record of the title, one behind the other in the order of the
// columns.
// @retail 0x3b31f8
HRESULT c_client::match_search_parse(s_match_row *row, long, const s_query_column *columns, byte *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	byte *to = out;
	for (dword i = 0; i < row->count; i++)
	{
		const byte *value = (byte *)row + row->offsets[i];
		switch (*(dword *)value)
		{
		case QUERY_NUMBER:
			((dword *)to)[0] = *(dword *)(value + 4);
			((dword *)to)[1] = *(dword *)(value + 8);
			to += 8;
			break;
		case QUERY_TEXT:
		{
			const char *text = (const char *)value + 6;
			MultiByteToWideChar(CP_UTF8, 0, text, *(word *)(value + 4), (wchar *)to, MultiByteToWideChar(CP_UTF8, 0, text, *(word *)(value + 4), 0, 0));
			to += columns[i].size;
			break;
		}
		case QUERY_BYTES:
			*(word *)to = *(word *)(value + 4);
			to += 2;
			memcpy(to, value + 6, *(word *)(value + 4));
			to += columns[i].size;
			break;
		case QUERY_NULL:
			if (columns[i].id == QUERY_BYTES)
			{
				*(word *)to = 0;
				to += 2;
			}
			to += columns[i].size;
			break;
		}
	}
	return 0;
}

// How large the answer to a search can get, for so many rows with these columns.
// @retail 0x3b32f9
HRESULT c_client::match_search_results_length(dword rows, dword count, const s_query_column *columns)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0x54;
	for (dword i = 0; i < count; i++)
	{
		size += 8;
		switch (columns[i].id)
		{
		case QUERY_NUMBER:
			size += 8;
			break;
		case QUERY_TEXT:
			size += columns[i].size * 2 + 2;
			break;
		case QUERY_BYTES:
			size += columns[i].size + 2;
			break;
		}
	}
	return size * rows + 0x5c;
}

// How many bytes the attributes take in a request; if wanted, only those that have changed.
// @retail 0x3b3356
dword c_client::match_packed_size(long changed_only, dword count, const s_query_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		if (changed_only && !attributes[i].changed)
			continue;
		size += 8;
		switch (attributes[i].id & QUERY_TYPE)
		{
		case QUERY_NUMBER:
			size += 8;
			break;
		case QUERY_TEXT:
			size += WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text) + 1, 0, 0, 0, 0) + 2;
			break;
		case QUERY_BYTES:
			size += attributes[i].size + 2;
			break;
		}
	}
	return size;
}

// Packs attributes into a request and notes the offset of each.
// @retail 0x3b33ce
void c_client::match_pack_attributes(long changed_only, const void *base, dword count, const s_query_attribute *attributes, dword *offsets, byte *out)
{
	for (dword i = 0; i < count; i++)
	{
		if (changed_only && !attributes[i].changed)
			continue;
		switch (attributes[i].id & QUERY_TYPE)
		{
		case QUERY_NULL:
			*offsets++ = out - (byte *)base;
			*(dword *)out = attributes[i].id;
			out += 4;
			break;
		case QUERY_BYTES:
			*offsets++ = out - (byte *)base;
			*(dword *)out = attributes[i].id;
			out += 4;
			*(word *)out = (word)attributes[i].size;
			out += 2;
			if (attributes[i].text != 0)
			{
				memcpy(out, attributes[i].text, attributes[i].size);
				out += attributes[i].size;
			}
			break;
		case QUERY_TEXT:
		{
			*offsets++ = out - (byte *)base;
			dword size = WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text) + 1, 0, 0, 0, 0);
			*(dword *)out = attributes[i].id;
			out += 4;
			*(word *)out = (word)size;
			out += 2;
			WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text) + 1, (char *)out, size, 0, 0);
			out += size;
			break;
		}
		case QUERY_NUMBER:
			*offsets++ = out - (byte *)base;
			*(dword *)out = attributes[i].id;
			out += 4;
			*(qword *)out = attributes[i].value;
			out += 8;
			break;
		}
	}
}

// Run: waits for the answer. For a session it takes the id and the key; for a search it notes how much has arrived.
// @retail 0x3b3525
HRESULT c_client::match_run(s_match_task *task)
{
	HRESULT result;
	byte *data = 0;
	dword status = 0;
	dword size = 0;
	qword done;
	qword total;
	if (task->request == 0)
	{
		result = ONLINE_DONE;
		goto done;
	}
	result = task_continue(task->request);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			result = web_request_get_results(task->request, &data, &size, &done, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				task->status = status;
				if (data != 0 && status == HTTP_OK)
				{
					if (task->kind == MATCH_SESSION)
					{
						if (size > 0)
						{
							task->id_low = ((dword *)data)[0];
							task->id_high = ((dword *)data)[1];
							memcpy(task->key, data + 8, 16);
							match_touch_session(*(qword *)&task->id_low, 1);
						}
					}
					else if (task->kind != MATCH_DELETE)
						task->answer_size = (dword)done;
				}
				else
					result = MATCH_FAILED;
			}
		}
		if (task->request != 0)
		{
			task_close(task->request);
			task->request = 0;
		}
	}
	if (SUCCEEDED(result) && result != ONLINE_DONE)
		result = 0;
done:
	return result;
}

// Sends a request to the page for its kind.
// @retail 0x3b361d
HRESULT c_client::match_send(void *body, dword size, s_match_task *task, dword kind)
{
	return web_request_send(SERVICE_MATCHES, kind, g_online_match_paths[kind], task->answer, &task->answer_limit, 0, 0, (const byte *)body, size, 30000, task->event, 0, &task->request);
}

// Clean-up of a request.
// @retail 0x3b3657
void c_client::match_end(s_match_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
	if (task->body != 0)
		memory_free(task->body, MATCH_BODY_TAG);
	if (task->answer != 0)
		memory_free(task->answer, MATCH_ANSWER_TAG);
	if (task->rows != 0)
		memory_free(task->rows, MATCH_ROWS_TAG);
	if (task->qos != 0)
		network_free_probe(task->qos);
	memory_free(task, MATCH_TASK_TAG);
}

// Makes the task of a request with memory for the request, the answer and the list of rows.
// @retail 0x3b36c2
HRESULT c_client::match_new_task(s_match_task **out, dword size, dword answer_limit, qword session, void *event, dword row_count, dword kind)
{
	HRESULT result = 0;
	*out = (s_match_task *)memory_allocate_cleared(sizeof(s_match_task), MATCH_TASK_TAG);
	if (*out == 0)
		goto failed;
	task_init(*out);
	(*out)->run = &c_client::match_run;
	(*out)->cleanup = &c_client::match_end;
	(*out)->event = event;
	(*out)->body = memory_allocate_cleared(size, MATCH_BODY_TAG);
	if ((*out)->body == 0)
		goto failed;
	if (answer_limit != 0)
	{
		if (answer_limit < MIN_ANSWER_SIZE)
			answer_limit = MIN_ANSWER_SIZE;
		(*out)->answer = (byte *)memory_allocate(answer_limit, MATCH_ANSWER_TAG);
		if ((*out)->answer == 0)
			goto failed;
		(*out)->answer_limit = answer_limit;
	}
	else
	{
		(*out)->answer = 0;
		(*out)->answer_limit = MIN_ANSWER_SIZE;
	}
	if (row_count != 0)
	{
		(*out)->rows = (byte **)((void **)memory_allocate(row_count * 4, MATCH_ROWS_TAG));
		if ((*out)->rows == 0)
			goto failed;
	}
	else
		(*out)->rows = 0;
	(*out)->kind = kind;
	(*out)->answer_size = 0;
	(*out)->request = 0;
	(*out)->status = 0;
	(*out)->row_limit = row_count;
	(*out)->qos = 0;
	*(qword *)&(*out)->id_low = session;
	goto done;
failed:
	result = E_OUTOFMEMORY;
	if (*out != 0)
	{
		if ((*out)->body != 0)
			memory_free((*out)->body, MATCH_BODY_TAG);
		if ((*out)->answer != 0)
			memory_free((*out)->answer, MATCH_ANSWER_TAG);
		if ((*out)->rows != 0)
			memory_free((*out)->rows, MATCH_ROWS_TAG);
		memory_free(*out, MATCH_TASK_TAG);
		*out = 0;
	}
done:
	return result;
}

// Tells the server that a session of this console is over.
// @retail 0x3b381f
HRESULT c_client::match_session_delete(qword session, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_match_task *task = 0;
	*out = 0;
	HRESULT result = match_forget_session(session);
	if (SUCCEEDED(result))
	{
		result = match_new_task(&task, sizeof(s_delete_request), 0, session, event, 0, MATCH_DELETE);
		if (SUCCEEDED(result))
		{
			s_delete_request *body = (s_delete_request *)task->body;
			body->size = sizeof(s_delete_request);
			body->title_id = title_id;
			body->session = session;
			result = match_send(task->body, sizeof(s_delete_request), task, MATCH_DELETE);
			*out = task;
		}
	}
	return result;
}

// Sends a session with its numbers of places and those attributes that have changed.
// @retail 0x3b38a3
HRESULT c_client::match_session_send(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	dword i;
	s_match_task *task = 0;
	dword changed_count = 0;
	*out = 0;
	for (i = 0; i < count; i++)
		if (attributes[i].changed == 1)
			changed_count++;
	dword size = match_packed_size(1, count, attributes) + 0x48;
	HRESULT result = match_new_task(&task, size, 0, session, event, 0, MATCH_SESSION);
	if (SUCCEEDED(result))
	{
		s_session_request *body = (s_session_request *)task->body;
		network_get_own_address(&body->address);
		body->size = size;
		body->title_id = title_id;
		body->public_open = public_open;
		body->private_open = private_open;
		body->public_filled = public_filled;
		body->private_filled = private_filled;
		body->session = session;
		body->count = changed_count;
		s_session_request *base = (s_session_request *)task->body;
		match_pack_attributes(1, base, count, attributes, base->offsets, (byte *)&base->offsets[changed_count]);
		for (i = 0; i < count; i++)
			attributes[i].changed = 0;
		result = match_send(task->body, body->size, task, MATCH_SESSION);
		*out = task;
	}
	return result;
}

// Sends a search with its parameters, the address and kind of NAT of the console and the number of its users.
// @retail 0x3b399f
HRESULT c_client::match_search_send(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit, void *event, s_match_task **out)
{
	s_match_task *task = 0;
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	*out = 0;
	dword size = match_packed_size(0, count, attributes) + 0x38;
	HRESULT result = match_new_task(&task, size, answer_limit, *(qword *)none, event, row_count, MATCH_SEARCH);
	if (SUCCEEDED(result))
	{
		s_search_request *body = (s_search_request *)task->body;
		body->size = size;
		body->title_id = title_id;
		body->query = query;
		network_get_own_address(&body->address);
		body->user_count = 0;
		s_user *users = logon_get_users();
		if (users != 0)
			for (dword i = 0; i < 4; i++)
				if (users[i].id != 0)
					body->user_count++;
		body->nat_type = (word)router_get_type();
		body->count = count;
		s_search_request *base = (s_search_request *)task->body;
		match_pack_attributes(0, base, count, attributes, base->offsets, (byte *)&base->offsets[count]);
		result = match_send(task->body, body->size, task, MATCH_SEARCH);
		*out = task;
	}
	return result;
}

// Makes a session: all attributes are sent. The first byte of the id tells the server the kind of NAT.
// @retail 0x3b3a94
HRESULT c_client::match_session_create(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	byte session[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	session[0] = (byte)(router_get_type() << 4); // the kind of NAT; the server gives the rest
	for (dword i = 0; i < count; i++)
		attributes[i].changed = 1;
	return match_session_send(*(qword *)session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Sends the new numbers and the changed attributes of a session of this console.
// @retail 0x3b3b0f
HRESULT c_client::match_session_update(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (FAILED(match_touch_session(session, 0)))
		return MATCH_NO_SUCH_SESSION;
	return match_session_send(session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Starts a search with one of the title's queries.
// @retail 0x3b3b64
HRESULT c_client::match_search_start(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	return match_search_send(query, row_count, count, attributes, answer_limit, event, out);
}

// Looks for a session by its id: a search with the number -1.
// @retail 0x3b3b7a
HRESULT c_client::match_session_find(qword session, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_query_attribute attribute;
	attribute.id = 0;
	attribute.value = session;
	return match_search_send(-1, 1, 1, &attribute, MIN_ANSWER_SIZE, event, out);
}
