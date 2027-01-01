// Online library: matchmaking. A console that lets others join its game makes a session at the server (match_session_create), tells it about
// changes (match_session_update) and ends it (match_session_delete). A console that looks for a game sends a search
// (match_search_start, or match_session_find for one session) and reads the sessions that were found (match_search_get_results, then
// match_search_parse for each). All go through match_new_task and match_send; match_run waits for the answer. The entries for the title
// are in api.cpp.
//
// A session has attributes of the types k_query_number, k_query_text, k_query_bytes and k_query_null. In a message each begins with a dword, its
// number with the type in it; then come 8 bytes, or a word for the size and the bytes, or nothing. A table of offsets is in front of them. The
// columns that the title gives for the results have only the type as their id.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

// s_match_task.kind, also the method of the service and the place in g_online_match_paths
#define k_match_session 0                      // makes or changes a session
#define k_match_search 1
#define k_match_delete 2

#define k_min_answer_size 0x118                // bytes
#define k_answer_head 12                       // bytes of the answer to a search in front of the rows
#define k_answer_spare 0x5c                    // what the title is asked to give for them; more than k_answer_head needs
#define k_session_key_size 16                  // bytes: more than an xuid_t, which is only the name of the type
#define k_find_by_id -1                        // s_search_request.query: asks for one session

// tags of the memory blocks
#define k_match_task_tag 0x801b
#define k_match_body_tag 0x1c
#define k_match_answer_tag 0x1d
#define k_match_rows_tag 0x1e

#pragma pack(push, 4)
struct s_match_row                // a session that was found
{
	dword size;                   // bytes, with the attributes
	byte session_details[0x50 - 4];  // the title reads the session ID, host address and player counts here
	dword count;                  // 0x50
	dword offsets[1];             // 0x54: of its attributes, from the start of the row; these follow
};
CHECK_SIZE(s_match_row, 0x58);

struct s_packed_attribute         // in a message; how much follows the number depends on the type
{
	dword id;
	union
	{
		dword value[2];           // 0x4: of a number, the low half first
		struct { word size; byte data[2]; };   // of a text or bytes
	};
};
CHECK_SIZE(s_packed_attribute, 0xc);

// The requests. size: of the whole request in bytes; offsets: of the attributes, from the start of the request
struct s_delete_request           // ends a session
{
	dword size;
	qword session;                // 0x4
	dword title_id;               // 0xc
};
CHECK_SIZE(s_delete_request, 0x10);

struct s_session_request          // makes a session, or changes an old one
{
	dword size;
	qword session;                // 0x4
	dword title_id;               // 0xc
	s_console_address address;    // 0x10
	dword public_open;            // 0x34: free and taken places in the session
	dword private_open;
	dword public_filled;
	dword private_filled;
	dword count;                  // 0x44
	dword offsets[1];             // 0x48: the packed values follow
};
CHECK_SIZE(s_session_request, 0x4c);

struct s_search_request           // looks for sessions
{
	dword size;
	dword title_id;               // 0x4
	dword query;                  // 0x8: number of one of the title's questions, or k_find_by_id
	s_console_address address;    // 0xc
	word user_count;              // 0x30: users of this console
	word nat_type;                // 0x32: see router_get_type
	dword count;                  // 0x34
	dword offsets[1];             // 0x38
};
CHECK_SIZE(s_search_request, 0x3c);
#pragma pack(pop)

extern const char *const g_online_match_paths[3];      // the pages of the matchmaking service, by the kind of the request

// How many bytes a text takes as UTF-8, with its zero.
#define TEXT_SIZE(text) WideCharToMultiByte(CP_UTF8, 0, text, lstrlenW(text) + 1, 0, 0, 0, 0)

// Puts a session in front of the list of the last four of this console. If it is not in the list it is added and the oldest falls out, or
// k_match_no_such_session if `add` is 0.
// @retail 0x3b303d
HRESULT c_client::match_touch_session(qword session, long add)
{
	for (dword i = 0; i < k_known_sessions; i++)
	{
		if (own_sessions[i] != 0 && memcmp(&session, &own_sessions[i], sizeof(session)) == 0)
		{
			memmove(&own_sessions[1], own_sessions, i * sizeof(session));
			own_sessions[0] = session;
			return 0;
		}
	}
	if (!add)
		return k_match_no_such_session;
	memmove(&own_sessions[1], own_sessions, (k_known_sessions - 1) * sizeof(session));
	own_sessions[0] = session;
	return 0;
}

// Takes a session out of the list. Returns k_match_no_such_session if it is not one of this console.
// @retail 0x3b30b6
HRESULT c_client::match_forget_session(qword session)
{
	byte none[k_session_size] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (dword i = 0; i < k_known_sessions; i++)
	{
		if (own_sessions[i] != 0 && memcmp(&session, &own_sessions[i], sizeof(session)) == 0)
		{
			memmove(&own_sessions[i], &own_sessions[i + 1], (k_known_sessions - 1 - i) * sizeof(session));
			own_sessions[k_known_sessions - 1] = *(qword *)none;
			return 0;
		}
	}
	return k_match_no_such_session;
}

// Copies the id and the key of a session that was made; to be called when the task is done, which is not checked. `key` needs room for 16 bytes,
// more than an xuid_t has. k_online_not_started is the only error.
// @retail 0x3b314c
HRESULT c_client::match_session_get_info(s_match_task *task, qword *session, xuid_t *key)
{
	if (this == 0)
		return k_online_not_started;
	((dword *)session)[0] = task->id_low;
	((dword *)session)[1] = task->id_high;
	struct s_key { byte bytes[k_session_key_size]; };
	*(s_key *)key = *(s_key *)task->key;
	return 0;
}

// Cuts the answer of a search into its rows and gives the list of them and their number; the rows stay in the memory of the task. A row that is
// not complete ends the list; that a row is at least as large as its head is not checked. Returns k_match_failed if the server did not answer
// with status 200, or has not answered yet.
// @retail 0x3b317e
HRESULT c_client::match_search_get_results(s_match_task *task, byte ***rows, dword *count)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = 0;
	*count = 0;
	if (task->status != k_http_ok)
		result = k_match_failed;
	else
	{
		byte *data = task->answer;
		byte *row = data + k_answer_head;
		byte *end = data + task->answer_size;
		for (dword i = 0; i < task->row_limit; i++)
		{
			if (row + offsetof(s_match_row, offsets) > end)
				break;
			byte *next = row + ((s_match_row *)row)->size;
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

// Copies the attributes of a session that was found into a record of the title, one after the other in the order of the columns: a number
// takes 8 bytes, a text or bytes the size of their column, bytes with a word for their length in front. For an empty value the record keeps what
// it had there, only the length of bytes becomes 0; the size of the column is passed over, for a number too. The size of a text column counts in
// bytes here, in match_search_results_length in characters. Whether a value is larger than its column is not checked. Returns 0, or
// k_online_not_started.
// @retail 0x3b31f8
HRESULT c_client::match_search_parse(s_match_row *row, long unused_size, const s_query_column *columns, byte *out)
{
	if (this == 0)
		return k_online_not_started;
	byte *to = out;
	for (dword i = 0; i < row->count; i++)
	{
		const s_packed_attribute *from = (s_packed_attribute *)((byte *)row + row->offsets[i]);
		switch (from->id)
		{
		case k_query_number:
			((dword *)to)[0] = from->value[0];
			((dword *)to)[1] = from->value[1];
			to += 8;
			break;
		case k_query_text:
		{
			const char *text = (const char *)from->data;
			MultiByteToWideChar(CP_UTF8, 0, text, from->size, (wchar *)to, MultiByteToWideChar(CP_UTF8, 0, text, from->size, 0, 0));
			to += columns[i].size;
			break;
		}
		case k_query_bytes:
			*(word *)to = from->size;
			to += 2;
			memcpy(to, from->data, from->size);
			to += columns[i].size;
			break;
		case k_query_null:
			if (columns[i].id == k_query_bytes)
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

// Calculates how many bytes to reserve for a search answer with these rows and columns. As in the original it counts two bytes for
// each character of a text column, though one can take three in UTF-8: an answer with such texts can be larger than this. Returns
// k_online_not_started without a client.
// @retail 0x3b32f9
HRESULT c_client::match_search_results_length(dword rows, dword count, const s_query_column *columns)
{
	if (this == 0)
		return k_online_not_started;
	dword size = offsetof(s_match_row, offsets);
	for (dword i = 0; i < count; i++)
	{
		size += 2 * sizeof(dword);            // the offset, the number
		switch (columns[i].id)
		{
		case k_query_number:
			size += 8;
			break;
		case k_query_text:
			size += columns[i].size * 2 + sizeof(word);
			break;
		case k_query_bytes:
			size += columns[i].size + sizeof(word);
			break;
		}
	}
	return size * rows + k_answer_spare;
}

// Counts the bytes reserved for attributes and their offsets, optionally only for changes. A byte array counts even without a data pointer.
// @retail 0x3b3356
dword c_client::match_packed_size(long changed_only, dword count, const s_query_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		if (changed_only && !attributes[i].changed)
			continue;
		size += 2 * sizeof(dword);            // the offset, the number
		switch (attributes[i].id & k_query_type)
		{
		case k_query_number:
			size += 8;
			break;
		case k_query_text:
			size += TEXT_SIZE(attributes[i].text) + sizeof(word);
			break;
		case k_query_bytes:
			size += attributes[i].size + sizeof(word);
			break;
		}
	}
	return size;
}

// Packs attributes at `out` and notes the offset of each from `base`; if wanted, only those that have changed. Each is its id and then its value,
// which k_query_null does not have. Texts include their UTF-8 zero. Texts and byte arrays have a size word. A null data pointer omits the array.
// @retail 0x3b33ce
void c_client::match_pack_attributes(long changed_only, const void *base, dword count, const s_query_attribute *attributes, dword *offsets, byte *out)
{
	for (dword i = 0; i < count; i++)
	{
		if (changed_only && !attributes[i].changed)
			continue;
		switch (attributes[i].id & k_query_type)
		{
		case k_query_null:
			*offsets++ = out - (byte *)base;
			*(dword *)out = attributes[i].id;
			out += 4;
			break;
		case k_query_bytes:
			*offsets++ = out - (byte *)base;
			*(dword *)out = attributes[i].id;
			out += 4;
			*(word *)out = (word)attributes[i].size;
			out += 2;
			if (attributes[i].data != 0)
			{
				memcpy(out, attributes[i].data, attributes[i].size);
				out += attributes[i].size;
			}
			break;
		case k_query_text:
		{
			*offsets++ = out - (byte *)base;
			dword size = TEXT_SIZE(attributes[i].text);
			*(dword *)out = attributes[i].id;
			out += 4;
			*(word *)out = (word)size;
			out += 2;
			WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text) + 1, (char *)out, size, 0, 0);
			out += size;
			break;
		}
		case k_query_number:
			*offsets++ = out - (byte *)base;
			*(dword *)out = attributes[i].id;
			out += 4;
			*(qword *)out = attributes[i].value;
			out += 8;
			break;
		}
	}
}

// Waits for the answer: the run of these tasks. For a session it takes the id and the key, and keeps the id as one of this console; an
// empty answer changes neither. For a search it notes how much has arrived.
//
// Returns 0 while it runs, then k_online_done or the error of the request, or if it has none k_match_failed if there is no answer or its
// status is not 200. An error is returned only once: the request is gone then, and a further call says k_online_done.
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
		result = k_online_done;
		goto done;
	}
	result = task_continue(task->request);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			// the answer is there: the session, or how many bytes of rows
			result = web_request_get_results(task->request, &data, &size, &done, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				task->status = status;
				if (data != 0 && status == k_http_ok)
				{
					if (task->kind == k_match_session)
					{
						if (size > 0)
						{
							task->id_low = ((dword *)data)[0];
							task->id_high = ((dword *)data)[1];
							memcpy(task->key, data + sizeof(qword), k_session_key_size);
							match_touch_session(*(qword *)&task->id_low, 1);
						}
					}
					else if (task->kind != k_match_delete)
						task->answer_size = (dword)done;
				}
				else
					result = k_match_failed;
			}
		}
		if (task->request != 0)
		{
			task_close(task->request);
			task->request = 0;
		}
	}
	if (SUCCEEDED(result) && result != k_online_done)
		result = 0;
done:
	return result;
}

// Sends a request to the page for its kind. `size` in bytes. Returns the error of web_request_send if it cannot start.
// @retail 0x3b361d
HRESULT c_client::match_send(void *body, dword size, s_match_task *task, dword kind)
{
	return web_request_send(k_service_matches, kind, g_online_match_paths[kind], task->answer, &task->answer_limit, 0, 0, (const byte *)body,
		size, k_request_timeout, task->event, k_from_title, &task->request);
}

// Ends the request and frees the task and its memory. This is the cleanup function of the task.
// It also frees any network probes, although nothing in this library sets the task's probes to a nonzero address.
// @retail 0x3b3657
void c_client::match_end(s_match_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
	if (task->body != 0)
		memory_free(task->body, k_match_body_tag);
	if (task->answer != 0)
		memory_free(task->answer, k_match_answer_tag);
	if (task->rows != 0)
		memory_free(task->rows, k_match_rows_tag);
	if (task->probes != 0)
		XNetQosRelease(task->probes);
	memory_free(task, k_match_task_tag);
}

// Makes the task of a request, with memory for `size` bytes of the request, for the answer and for a list of `row_count` rows. With a
// `row_count` of 0 there is no list. If `answer_limit` is above 0, the task has that many bytes for the answer, but at least
// k_min_answer_size. If it is 0, the web request keeps the answer, up to k_min_answer_size bytes, and it is gone with the request.
// Returns E_OUTOFMEMORY without memory, and *out is 0 then.
// @retail 0x3b36c2
HRESULT c_client::match_new_task(s_match_task **out, dword size, dword answer_limit, qword session, void *event, dword row_count, dword kind)
{
	HRESULT result = 0;
	*out = (s_match_task *)memory_allocate_cleared(sizeof(s_match_task), k_match_task_tag);
	if (*out == 0)
		goto failed;
	task_init(*out);
	(*out)->run = &c_client::match_run;
	(*out)->cleanup = &c_client::match_end;
	(*out)->event = event;
	// memory for the request, the answer and the list of rows
	(*out)->body = memory_allocate_cleared(size, k_match_body_tag);
	if ((*out)->body == 0)
		goto failed;
	if (answer_limit != 0)
	{
		if (answer_limit < k_min_answer_size)
			answer_limit = k_min_answer_size;
		(*out)->answer = (byte *)memory_allocate(answer_limit, k_match_answer_tag);
		if ((*out)->answer == 0)
			goto failed;
		(*out)->answer_limit = answer_limit;
	}
	else
	{
		(*out)->answer = 0;
		(*out)->answer_limit = k_min_answer_size;
	}
	if (row_count != 0)
	{
		(*out)->rows = (byte **)((void **)memory_allocate(row_count * sizeof(byte *), k_match_rows_tag));
		if ((*out)->rows == 0)
			goto failed;
	}
	else
		(*out)->rows = 0;
	// nothing is sent yet
	(*out)->kind = kind;
	(*out)->answer_size = 0;
	(*out)->request = 0;
	(*out)->status = 0;
	(*out)->row_limit = row_count;
	(*out)->probes = 0;
	*(qword *)&(*out)->id_low = session;
	goto done;
failed:
	result = E_OUTOFMEMORY;
	if (*out != 0)
	{
		if ((*out)->body != 0)
			memory_free((*out)->body, k_match_body_tag);
		if ((*out)->answer != 0)
			memory_free((*out)->answer, k_match_answer_tag);
		if ((*out)->rows != 0)
			memory_free((*out)->rows, k_match_rows_tag);
		memory_free(*out, k_match_task_tag);
		*out = 0;
	}
done:
	return result;
}

// Tells the server that a session of this console has ended. Returns k_match_no_such_session if it is none of the last four, E_OUTOFMEMORY without
// memory for the task. If the request cannot start, its error; but then *out is set anyway, here and with the other requests, and the
// caller has to end the task. The session is forgotten before the task is made, so after either of these errors a second try gives
// k_match_no_such_session.
// @retail 0x3b381f
HRESULT c_client::match_session_delete(qword session, void *event, s_match_task **out)
{
	if (this == 0)
		return k_online_not_started;
	s_match_task *task = 0;
	*out = 0;
	HRESULT result = match_forget_session(session);
	if (SUCCEEDED(result))
	{
		result = match_new_task(&task, sizeof(s_delete_request), 0, session, event, 0, k_match_delete);
		if (SUCCEEDED(result))
		{
			s_delete_request *body = (s_delete_request *)task->body;
			body->size = sizeof(s_delete_request);
			body->title_id = title_id;
			body->session = session;
			result = match_send(task->body, sizeof(s_delete_request), task, k_match_delete);
			*out = task;
		}
	}
	return result;
}

// Sends a session with its numbers of places and those attributes that have changed (`changed` must be 0 or 1). These are not marked as
// changed anymore then, even if the request cannot start; only without memory for the task the marks stay.
// @retail 0x3b38a3
HRESULT c_client::match_session_send(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open,
	dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	dword i;
	s_match_task *task = 0;
	dword changed_count = 0;
	*out = 0;
	for (i = 0; i < count; i++)
		if (attributes[i].changed == 1)
			changed_count++;
	dword size = match_packed_size(1, count, attributes) + offsetof(s_session_request, offsets);
	HRESULT result = match_new_task(&task, size, 0, session, event, 0, k_match_session);
	if (SUCCEEDED(result))
	{
		s_session_request *body = (s_session_request *)task->body;
		XNetGetTitleXnAddr(&body->address);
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
		result = match_send(task->body, body->size, task, k_match_session);
		*out = task;
	}
	return result;
}

// Sends a search with its parameters, the console's address, its router type and its number of users. The caller can read at most
// `row_count` sessions from the answer. `answer_limit`, the room for it in bytes, must be above 0: with 0 the answer goes with the web
// request (see match_new_task), and match_search_get_results has nothing to read.
// Returns E_OUTOFMEMORY with `*out` set to 0 if the task cannot be allocated. If the request cannot start, returns its error.
// The caller must close the task in `*out` even in that case.
// @retail 0x3b399f
HRESULT c_client::match_search_send(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit,
	void *event, s_match_task **out)
{
	s_match_task *task = 0;
	byte none[k_session_size] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	*out = 0;
	dword size = match_packed_size(0, count, attributes) + offsetof(s_search_request, offsets);
	HRESULT result = match_new_task(&task, size, answer_limit, *(qword *)none, event, row_count, k_match_search);
	if (SUCCEEDED(result))
	{
		s_search_request *body = (s_search_request *)task->body;
		body->size = size;
		body->title_id = title_id;
		body->query = query;
		XNetGetTitleXnAddr(&body->address);
		body->user_count = 0;
		s_user *users = logon_get_users();
		if (users != 0)
			for (dword i = 0; i < k_most_users; i++)
				if (users[i].id != 0)
					body->user_count++;
		body->nat_type = (word)router_get_type();
		body->count = count;
		s_search_request *base = (s_search_request *)task->body;
		match_pack_attributes(0, base, count, attributes, base->offsets, (byte *)&base->offsets[count]);
		result = match_send(task->body, body->size, task, k_match_search);
		*out = task;
	}
	return result;
}

// Makes a session: all attributes are sent. The first byte of the id tells the server the kind of router. When the task is done,
// match_session_get_info gives the id and the key.
// @retail 0x3b3a94
HRESULT c_client::match_session_create(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count,
	s_query_attribute *attributes, void *event, s_match_task **out)
{
	if (this == 0)
		return k_online_not_started;
	byte session[k_session_size] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	session[0] = (byte)(router_get_type() << 4);     // the server gives the rest
	for (dword i = 0; i < count; i++)
		attributes[i].changed = 1;
	return match_session_send(*(qword *)session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Sends the new numbers and the changed attributes of a session of this console. Returns k_match_no_such_session if it is none of its last four.
// @retail 0x3b3b0f
HRESULT c_client::match_session_update(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open,
	dword count, s_query_attribute *attributes, void *event, s_match_task **out)
{
	if (this == 0)
		return k_online_not_started;
	if (FAILED(match_touch_session(session, 0)))
		return k_match_no_such_session;
	return match_session_send(session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Starts a search with one of the title's questions, by its number.
// @retail 0x3b3b64
HRESULT c_client::match_search_start(dword query, dword row_count, dword count, const s_query_attribute *attributes, dword answer_limit,
	void *event, s_match_task **out)
{
	if (this == 0)
		return k_online_not_started;
	return match_search_send(query, row_count, count, attributes, answer_limit, event, out);
}

// Looks for a session by its id: a search with the id as its only parameter, and one row.
// @retail 0x3b3b7a
HRESULT c_client::match_session_find(qword session, void *event, s_match_task **out)
{
	if (this == 0)
		return k_online_not_started;
	s_query_attribute attribute;
	attribute.id = k_query_number;
	attribute.value = session;
	return match_search_send(k_find_by_id, 1, 1, &attribute, k_min_answer_size, event, out);
}
