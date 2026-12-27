// Online library: requests to the matchmaking servers (packing the attributes, sending, taking the answer), and the names of
// titles: a small cache of names that is filled from a file or, when a name is missing there, from the message server. At
// the end a few small questions: method numbers of the presence servers, and whether two titles belong together.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

#define ONLINE_DONE 0x1500f0                 // the task is finished
#define ONLINE_NEWS 0x1500f1                 // the task goes on, and has something new for the title
#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started
#define MATCH_E_NO_SUCH_SESSION 0x80155100   // not one of this console's sessions
#define MATCH_E_FAILED 0x8015511e            // the server did not answer with status 200
#define E_OUTOFMEMORY 0x8007000e
#define E_UNEXPECTED 0x8000ffff
#define HTTP_OK 200
#define CP_UTF8 65001

// numbers of the services in the table of the logon
#define MESSAGE_SERVICE 2
#define MATCH_SERVICE 6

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
#define TITLE_NAMES_TAG 0x802b
#define TITLE_NAMES_TASK_TAG 0x802c

// the type of an attribute, in its id
#define ATTRIBUTE_TYPE 0xf00000
#define ATTRIBUTE_NUMBER 0
#define ATTRIBUTE_TEXT 0x100000              // UTF-8 on the line, 16-bit characters for the title
#define ATTRIBUTE_BYTES 0x200000
#define ATTRIBUTE_NULL 0xf00000              // without a value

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

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	wchar *__cdecl wcsncpy(wchar *, const wchar *, unsigned int);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, int *);
	int __stdcall lstrlenW(const wchar *);
}

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_match_task;
struct s_title_names_task;
struct s_request;
typedef HRESULT (c_client::*match_callback)(s_match_task *);
typedef HRESULT (c_client::*title_names_callback)(s_title_names_task *);

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	byte unknown_08[0x68];
};

struct s_network_address { byte unknown_00[0x24]; };

struct s_attribute                // 0x10 bytes: a property of a session
{
	dword id;                     // bits 20-23: ATTRIBUTE_..
	dword changed;                // the server does not have the value yet
	union
	{
		qword value;
		struct { const wchar *text; dword size; };
	};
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

struct s_match_task               // 0x50 bytes: a request to the matchmaking servers
{
	match_callback run;
	void (c_client::*cleanup)(s_match_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword kind;                   // 0x10: MATCH_..
	dword id_low, id_high;        // 0x14: the session
	dword key[4];                 // 0x1c
	dword answer_size;            // 0x2c
	dword status;                 // 0x30
	dword row_limit;              // 0x34: length of rows
	dword row_count;              // 0x38: sessions that were found
	void **rows;                  // 0x3c: where the found sessions stand in the answer
	byte *answer;                 // 0x40
	dword answer_limit;           // 0x44
	void *body;                   // 0x48: the request
	void *qos;                    // 0x4c: an XNetQos look-up, given back at the end
};

struct s_title_names_task         // 0x10 bytes
{
	title_names_callback run;
	void (c_client::*cleanup)(s_title_names_task *);
	void *event;                  // 0x8
	s_title_names_task *next;     // 0xc
};

struct s_title_name               // 0xc bytes
{
	dword title_id;
	word language;
	wchar *name;                  // 0x8
};

struct s_title_name_record        // 0x78 bytes: a name as the file keeps it; title and language are the key
{
	dword title_id;
	word language;
	wchar name[0x39];
};

struct s_file_query { dword found; dword size; void *key; dword data_size; void *data; };

#pragma pack(push, 1)
struct s_title_name_request       // the lengths and names follow in the answer, in the same order
{
	word version;
	word language;
	word count;
	dword title_ids[4];
};
#pragma pack(pop)

struct c_title_names              // 0x1784 bytes: names of titles, and the search for those that are missing
{
	s_title_names_task *first;    // the tasks that wait for names
	s_title_names_task *current;  // 0x4: the one that does the work
	dword state;                  // 0x8: TITLE_NAMES_..
	c_client *client;             // 0xc
	dword title_id;               // 0x10: of the running title
	dword count;                  // 0x14: of items
	dword used;                   // 0x18: bytes of names
	s_title_name items[100];      // 0x1c: the last added first; without a name yet: to be looked up
	byte names[0x1000];           // 0x4cc: one behind the other
	void *file;                   // 0x14cc
	void *file_task;              // 0x14d0
	s_file_query query;           // 0x14d4
	s_title_name_record record;   // 0x14e8
	dword failures;               // 0x1560: after two the server is not asked again
	s_request *request;           // 0x1564
	dword request_size;           // 0x1568
	s_title_name_request *request_body; // 0x156c
	dword *next_title_id;         // 0x1570
	byte *answer;                 // 0x1574
	dword answer_size;            // 0x1578
	dword answer_position;        // 0x157c
	byte request_buffer[0x16];    // 0x1580
	byte answer_buffer[0x1ee];    // 0x1596

	void add(s_title_names_task *task) { task->next = first; first = task; }
	c_title_names *init_names(c_client *client, dword title_id);
	void next_names_task();
	HRESULT drop_name();
	HRESULT remove_names_task(s_title_names_task *task);
	HRESULT ask_for_name(dword title_id, word language);
	HRESULT store_name(dword title_id, word language, const wchar *name);
	HRESULT get_name(dword title_id, word language, dword size, wchar *out);
	HRESULT run_names_task(s_title_names_task *task);
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_0008[0x18a4 - 8];
	c_title_names *title_names;   // 0x18a4

	void match_pack_attributes(long changed_only, const void *base, dword count, const s_attribute *attributes, dword *offsets, byte *out);
	HRESULT match_run(s_match_task *task);
	HRESULT match_send(void *body, dword size, s_match_task *task, dword kind);
	void match_end(s_match_task *task);
	HRESULT match_new_task(s_match_task **out, dword size, dword answer_limit, qword session, void *event, dword row_count, dword kind);
	HRESULT match_session_delete(qword session, void *event, s_match_task **out);
	HRESULT match_session_send(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_attribute *attributes, void *event, s_match_task **out);
	HRESULT match_search_send(dword query, dword row_count, dword count, const s_attribute *attributes, dword answer_limit, void *event, s_match_task **out);
	HRESULT match_session_create(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_attribute *attributes, void *event, s_match_task **out);
	HRESULT match_session_update(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_attribute *attributes, void *event, s_match_task **out);
	HRESULT match_search_start(dword query, dword row_count, dword count, const s_attribute *attributes, dword answer_limit, void *event, s_match_task **out);
	HRESULT match_session_find(qword session, void *event, s_match_task **out);
	void title_names_end(s_title_names_task *task);
	HRESULT title_name_get(dword title_id, word language, dword size, wchar *out);
	HRESULT title_names_run(s_title_names_task *task);
	HRESULT title_names_start(void *event, s_title_names_task **out);
	long title_is_same(dword other);
	long title_is_same_publisher(dword other);

	s_user *logon_get_users();
	dword router_get_type();
	void task_init(void *task);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT match_touch_session(qword session, long add);
	HRESULT match_forget_session(qword session);
	dword match_packed_size(long changed_only, dword count, const s_attribute *attributes);
	HRESULT web_request_get_results(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, long);
	HRESULT web_request_send(dword service, long, const char *path, byte *answer, dword *answer_size, long, long, const void *body, dword size, dword timeout, void *event, long, s_request **out);
	void cache_close(void *file);
	HRESULT cache_find(void *file, s_file_query *query);
	HRESULT cache_save_and_close(void *file, void *task);
	HRESULT cache_read(void *file, void *task, s_file_query *query);
	HRESULT cache_open(long kind, long, void *event, long, void **file, void **task);
	HRESULT cache_store(void *file, void *task, const void *key, const void *data, long);
	void *memory_allocate(dword size, dword tag);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
};

void __stdcall function_2d61cb(void *event);
void __stdcall function_3cd172(void *);
dword __stdcall function_3cd17d(s_network_address *);
extern const char *const g_online_match_paths[];

// Packs attributes into a request and notes the offset of each.
// @retail 0x3b33ce
void c_client::match_pack_attributes(long changed_only, const void *base, dword count, const s_attribute *attributes, dword *offsets, byte *out)
{
	for (dword i = 0; i < count; i++)
	{
		if (changed_only && !attributes[i].changed)
			continue;
		switch (attributes[i].id & ATTRIBUTE_TYPE)
		{
		case ATTRIBUTE_NULL:
			*offsets++ = out - (byte *)base;
			*(dword *)out = attributes[i].id;
			out += 4;
			break;
		case ATTRIBUTE_BYTES:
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
		case ATTRIBUTE_TEXT:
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
		case ATTRIBUTE_NUMBER:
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
					result = MATCH_E_FAILED;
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
	return web_request_send(MATCH_SERVICE, kind, g_online_match_paths[kind], task->answer, &task->answer_limit, 0, 0, body, size, 30000, task->event, 0, &task->request);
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
		function_3cd172(task->qos);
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
		(*out)->rows = (void **)memory_allocate(row_count * 4, MATCH_ROWS_TAG);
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
		return ONLINE_E_NO_CLIENT;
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
HRESULT c_client::match_session_send(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_attribute *attributes, void *event, s_match_task **out)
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
		function_3cd17d(&body->address);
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
HRESULT c_client::match_search_send(dword query, dword row_count, dword count, const s_attribute *attributes, dword answer_limit, void *event, s_match_task **out)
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
		function_3cd17d(&body->address);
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
HRESULT c_client::match_session_create(dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_attribute *attributes, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	byte session[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	session[0] = (byte)(router_get_type() << 4); // the kind of NAT; the server gives the rest
	for (dword i = 0; i < count; i++)
		attributes[i].changed = 1;
	return match_session_send(*(qword *)session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Sends the new numbers and the changed attributes of a session of this console.
// @retail 0x3b3b0f
HRESULT c_client::match_session_update(qword session, dword public_filled, dword public_open, dword private_filled, dword private_open, dword count, s_attribute *attributes, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	if (FAILED(match_touch_session(session, 0)))
		return MATCH_E_NO_SUCH_SESSION;
	return match_session_send(session, public_filled, public_open, private_filled, private_open, count, attributes, event, out);
}

// Starts a search with one of the title's queries.
// @retail 0x3b3b64
HRESULT c_client::match_search_start(dword query, dword row_count, dword count, const s_attribute *attributes, dword answer_limit, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	return match_search_send(query, row_count, count, attributes, answer_limit, event, out);
}

// Looks for a session by its id: a search with the number -1.
// @retail 0x3b3b7a
HRESULT c_client::match_session_find(qword session, void *event, s_match_task **out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_attribute attribute;
	attribute.id = 0;
	attribute.value = session;
	return match_search_send(-1, 1, 1, &attribute, MIN_ANSWER_SIZE, event, out);
}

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
			client->cache_close(file);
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
		result = client->cache_open(TITLE_NAMES_FILE, 0, task->event, 1, &file, &file_task);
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
				result = client->cache_find(file, &query);
				if (FAILED(result))
					goto failed;
				if (query.found != 0 && query.size != 0)
				{
					result = client->cache_read(file, file_task, &query);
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
				result = client->cache_save_and_close(file, file_task);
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
		result = client->web_request_send(MESSAGE_SERVICE, 0, "/msgserver/msgserver.ashx", answer_buffer, &limit, 0, 0, request_buffer, request_size, 60000, task->event, 1, &request);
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
					result = client->cache_store(file, file_task, &record, &record, 1);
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
		client->cache_close(file);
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
		return ONLINE_E_NO_CLIENT;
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
		return ONLINE_E_NO_CLIENT;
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

// Which method of the presence service a message to the presence server counts as. Each method has its own shortest time
// between two calls.
// @retail 0x3b46fc
dword __stdcall online_presence_method(dword message)
{
	dword result;
	switch (message)
	{
	case 0x407:
		result = 0;
		break;
	case 0x412:
		result = 3;
		break;
	case 0x413:
		result = 4;
		break;
	default:
		result = 1;
		break;
	}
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
