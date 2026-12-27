// Online library: messages between users. Listing, deleting and sending messages, reading their attributes, the tasks that read
// the whole list or one new message from the server, and the regular step that keeps the lists of all users up to date.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

#define ONLINE_NOT_STARTED           0x80150005 // there is no client
#define ONLINE_BAD_REPLY             0x8015000a // the server sent something else
#define MESSAGES_NOT_FOUND           0x80155a01
#define MESSAGES_INCOMPLETE          0x155a01   // a success: the list has not come from the server yet
#define MESSAGES_NO_DETAILS          0x80155a05 // the message has no attributes
#define TASK_DONE                    0x1500f0   // results of a task; 0 means that it goes on
#define E_OUTOFMEMORY                0x8007000e

#define MESSAGE_DETAILS_WANTED       0x200000   // set here: a listener waits for the attributes
#define MESSAGE_FOR_ANY_TITLE        0x800000   // wanted even if it comes from another title
#define WANTED_BY_ANY_TITLE          4          // flag for messages_is_wanted

#define TASK_UPLOADING               0          // states of a message task: the files go first
#define TASK_SENT                    1          // the request is under way
#define TASK_FINISHED                2          // the result stands in the request

// the server for messages
#define MESSAGE_SERVICE              0x12
#define MESSAGE_PATH                 "/xpnfront/xmessaging.srf"
#define MESSAGE_METHOD_OTHER         0          // each has its own limit of how often it may be called
#define MESSAGE_METHOD_SEND          1
#define MESSAGE_METHOD_DETAILS       2
#define REQUEST_LIST                 0xd
#define REQUEST_ONE                  0xe        // one message without its attributes
#define REQUEST_DETAILS              0xf        // one with them; may change its flags
#define REQUEST_DELETE               0x10
#define REQUEST_SEND                 0x11
#define BLOCK_SENDER                 1          // of a deletion
#define REPLY_LIST                   0x66
#define REPLY_ONE                    0x67
#define REQUEST_TIMEOUT              30000      // ms
#define HTTP_OK                      200

#define MOST_MESSAGES                125        // in the list of a user
#define MOST_NEW                     4          // new messages that are fetched one by one; if there are more, the list is read
#define MOST_LISTENERS               8
#define MOST_FILES                   16         // of a message
#define FILE_NAME_SIZE               0x44
#define FILE_OF_MESSAGE              2          // kind of a stored file
#define USER_READ_MESSAGES           0x40       // flag of a user: the list has to be read from the server
#define USER_MESSAGES_MISSING        0x80       // flag of a user: it has not been read since the logon
#define TAG_MESSAGE_TASK             0x91       // tag of memory

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	char *strcpy(char *, const char *);
	char *strncpy(char *, const char *, unsigned int);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
}

#pragma pack(push, 1)
struct s_attribute { byte id; byte type; word offset; };       // the offset is the value itself for small types

struct s_attributes { word count; word used; union { word key; s_attribute attribute; } items[1]; };

struct s_attached_file { dword size; dword flags; dword name_length; char name[1]; };

struct s_upload                   // 0x10c bytes: a file sent with an attribute
{
	void *task;                   // the upload under way
	word attribute;               // 0x4: the place of the attribute
	word unknown_06;
	union
	{
		char path[0x104];
		const void *data;
	};
};

struct s_message_task;

struct s_draft                    // a message that is written, to be sent
{
	s_message_task *task;         // the task that sends it
	qword context;                // 0x4: the team or the competition the message is about
	qword uploaded;               // 0xc: bytes of the files so far
	dword flags;                  // 0x14
	byte *data;                   // 0x18: of the attributes
	word capacity;                // 0x1c: of the data
	word limit;                   // 0x1e: how many attributes the title has announced
	word minutes;                 // 0x20: how long the message is kept
	word upload_count;            // 0x22
	s_upload uploads[MOST_FILES]; // 0x24
	byte type;                    // 0x10e4
	s_attributes attributes;      // 0x10e5
};

struct s_message                  // 0x34 bytes: a message between users
{
	qword sender;                 // 0x0
	qword context;                // 0x8: the team or the competition the message is about
	dword time;                   // 0x10: when it was sent, in seconds since 2003
	long number;                  // 0x14
	dword flags;                  // 0x18
	dword title_id;               // 0x1c
	word minutes;                 // 0x20: how long it is kept
	word size;                    // 0x22: of the attributes
	byte type;                    // 0x24
	char name[15];                // 0x25
};

struct s_message_reply            // one message with its attributes
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	s_message message;            // 0x24
	s_attributes attributes;      // 0x58
};

struct s_list_reply               // all messages of a user
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	word count;                   // 0x24
	s_message messages[1];        // 0x26
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	s_user_id id;
	char name[0x64];              // 0xc
};

struct s_guid { dword a; word b; word c; byte d[8]; };

// the numbers of the messages that have come or gone
struct s_numbers { dword count; long numbers[6]; };

struct s_message_list
{
	s_message_task *task;         // 0x0
	s_message_task *waiting;      // 0x4: deletions that wait for the task
	void *handle;                 // 0x8
	dword new_count;              // 0xc: new messages to fetch one by one
	long new_numbers[MOST_NEW];   // 0x10
	word count;                   // 0x20
	word details_count;           // 0x22: messages whose details have to be fetched for a listener
	s_message messages[MOST_MESSAGES]; // 0x24
};

struct s_request                  // the web request inside a task
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x150 - 0x10];
};

struct s_logon_task { void *run; void *cleanup; void *event; };

struct __single_inheritance c_client;
typedef HRESULT (c_client::*message_task_step)(s_message_task *);
typedef void (c_client::*message_task_cleanup)(s_message_task *);
typedef HRESULT (c_client::*message_listener)(void *object, long user, long removed, s_message *);
typedef void (c_client::*details_listener)(void *object, long user, s_message *, s_message_task *);

struct s_post                     // the web request that is made when the files are stored
{
	dword service, method;
	char url[0x80];               // 0x8
	dword info_size;              // 0x88
	dword body_size;              // 0x8c
	dword reply_size;             // 0x90
	byte data[4];                 // 0x94
};

struct s_message_request          // a request to the message server
{
	dword type;
	dword size;
	dword sequence;
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
	long number;                  // 0x28: of the message
	dword set;                    // flags to set; of a deletion: 1 = block the sender too
	dword clear;                  // flags to clear
	byte reply[4];                // 0x34
};

#pragma pack(push, 1)
struct s_send_request
{
	byte unknown_00[0x20];
	qword user_id;                // 0x20
	qword context;                // 0x28
	dword flags;                  // 0x30
	dword title_id;               // 0x34
	word minutes;                 // 0x38
	word attributes_size;         // 0x3a
	word user_count;              // 0x3c
	byte type;                    // 0x3e
	char name[15];                // 0x3f
	qword users[1];               // 0x4e, then the attributes
};
#pragma pack(pop)

struct s_message_task             // a request to the server that may carry a message with files
{
	message_task_step run;        // 0x0
	message_task_cleanup cleanup; // 0x4
	void *event;                  // 0x8
	void *internal;               // 0xc: not 0: begun by the library itself: memory from its own heap
	long state;                   // 0x10: TASK_..
	long user;                    // 0x14
	s_message_task *next;         // 0x18
	s_request request;            // 0x1c
	long request_open;            // 0x16c
	s_draft *draft;               // 0x170
	qword total_size;             // 0x174: of the request and of all files
	union
	{
		s_post post;              // 0x17c
		s_message_request body;
		byte data[4];
	};
};

struct s_user_state               // 0x48 bytes
{
	qword user_id;
	byte unknown_08[4];
	dword flags;                  // 0xc: USER_..
	byte unknown_10[0x38 - 0x10];
	s_message_list *messages;     // 0x38
	byte unknown_3c[0xc];
};

struct s_listener                 // someone who wants to know about messages, such as the peer list
{
	message_listener on_message;  // a message has come or is gone; not 0: the details are wanted
	details_listener on_details;  // the details of a message have come
	long user;                    // -1: all users
	void *object;                 // the first argument
};

struct c_events
{
	dword unknown_00;
	struct { dword loading; byte unknown_04[0xb0 - 4]; } users[4]; // loading: the messages have not been read since the logon

	void events_add_notice(long user, s_message *message);
	long events_get_message_news(long user, long silent, s_numbers *added, s_numbers *removed);
};

struct s_message_summary;

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xc8 - 8];
	s_logon_task *logon;          // 0xc8
	byte unknown_cc[4];
	s_user *online_users;         // 0xd0
	byte unknown_d4[0x13a8 - 0xd4];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	byte unknown_14cc[0x14fc - 0x14cc];
	s_listener message_listeners[MOST_LISTENERS]; // 0x14fc
	long notices_without_lists;   // the title gets notices before the lists have come; without listeners the lists are not read at all
	c_events events;              // 0x1580
	byte unknown_1844[0x1858 - 0x1844];
	dword message_title_id;       // stands in the messages that are sent
	dword title_count;            // 0x185c: other titles whose messages the title wants
	dword titles[1];              // 0x1860

	void messages_draft_name_files(s_draft *draft, s_user_id user, qword *total);
	HRESULT messages_enumerate(long user, s_message_summary *out, dword *count);
	HRESULT messages_delete(long user, long number, long block);
	HRESULT messages_send(long user, s_draft *draft, dword count, const s_user_id *users, void *event, s_message_task **out);
	HRESULT message_task_new_carrier(dword service, dword method, const char *url, dword info_size, dword body_size, dword reply_size, long user, s_draft *draft, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **out, void **info, void **body);
	HRESULT messages_details_start(void *internal, long user, long number, word size, dword set, dword clear, void *event, s_message_task **out);
	HRESULT messages_list_step(s_message_task *task);
	HRESULT messages_fetch_step(s_message_task *task);
	long messages_is_fetching(s_message_task *task, long user, long number);
	HRESULT messages_details(long user, long number, dword set, dword clear, void *event, s_message_task **out);
	HRESULT messages_list_start(long user, void *event, s_message_task **out);
	HRESULT messages_fetch_start(long user, long number, void *event, s_message_task **out);
	void messages_step(s_logon_task *logon_task);

	s_user *logon_get_users();
	HRESULT service_get_info(long service, void *);
	HRESULT message_task_new(void *internal, dword info_size, dword body_size, dword reply_size, long user, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **task, void **info, void **body, void **reply);
	void message_task_close(s_message_task *task);
	long messages_is_wanted(byte type, dword flags);
	HRESULT messages_delete_step(s_message_task *task);
	HRESULT messages_send_step(s_message_task *task);
	long messages_is_valid(s_message *message);
	void messages_tell_removed(long user, s_message *message);
	long messages_is_for_us(s_message *message, long *listed);
	HRESULT message_task_new_request(void *internal, dword type, dword body_size, dword reply_size, long user, message_task_step run, void *event, s_message_task **task, s_message_request **body, void **reply);
	HRESULT messages_details_step(s_message_task *task);
	long messages_add(long user, s_message *message);
	HRESULT storage_upload_folder_start(long, long user, const wchar *name, qword time, const char *path, dword flags, void *event, void **task);
	HRESULT storage_upload_memory_start(long, long user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **task);
	void teams_message_arrived(long user, s_message *message);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT web_request_get_results(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT web_request_init(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	void web_request_shut_down(s_request *);
	void *memory_allocate(dword size, dword tag);
	void *heap_allocate(dword size, dword tag);
	void task_init(void *task);
	dword function_3cfd65(void *address, long);
};

extern c_client *g_online_client;

void __stdcall function_3303f3(qword *);
void __stdcall online_message_summarize(const s_message *message, s_message_summary *out, long listed);
void __stdcall online_message_file_end(word minutes, qword *time);
long __stdcall online_message_is_over(const s_message *message, const qword *now);
int __cdecl online_print(char *out, dword size, const char *format, ...);
long __stdcall function_3cd0c0(void *out, dword size);

struct s_message_summary { byte unknown_00[0x40]; };

// The next three functions belong to 3a8cfa.cpp; both files are one source in retail, the callers here depend on their bodies.

// True if the message is from this title or is wanted all the same. Says whether it is from one of the other titles that the
// title has named.
// @retail 0x3a9e39
long c_client::messages_is_for_us(s_message *message, long *listed)
{
	*listed = 0;
	if (message->title_id == title_id)
		return 1;
	for (dword i = 0; i < title_count; i++)
	{
		if (titles[i] == message->title_id)
		{
			*listed = 1;
			return 1;
		}
	}
	dword flags = 0;
	if (message->flags & MESSAGE_FOR_ANY_TITLE)
		flags = WANTED_BY_ANY_TITLE;
	return messages_is_wanted(message->type, flags);
}

// Makes a task in one block with the data of its maker, the request and the reply. The library's own tasks come from its own
// heap.
// @retail 0x3a9299
HRESULT c_client::message_task_new(void *internal, dword info_size, dword body_size, dword reply_size, long user, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **task, void **info, void **body, void **reply)
{
	*task = (s_message_task *)(internal != 0 ? heap_allocate(info_size + body_size + reply_size + 0x17c, TAG_MESSAGE_TASK) : memory_allocate(info_size + body_size + reply_size + 0x17c, TAG_MESSAGE_TASK));
	if (*task == 0)
		return E_OUTOFMEMORY;
	(*task)->internal = internal;
	task_init(*task);
	(*task)->run = run;
	(*task)->cleanup = cleanup;
	(*task)->event = event;
	(*task)->state = TASK_FINISHED;
	(*task)->user = user;
	(*task)->next = 0;
	memset(&(*task)->request, 0, sizeof(s_request));
	(*task)->request_open = 0;
	(*task)->draft = 0;
	(*task)->total_size = 0;
	*info = (*task)->data;
	*body = (byte *)*info + info_size;
	*reply = (byte *)*body + body_size;
	return 0;
}

// Makes a task and fills in the head of its request.
// @retail 0x3a9e99
HRESULT c_client::message_task_new_request(void *internal, dword type, dword body_size, dword reply_size, long user, message_task_step run, void *event, s_message_task **task, s_message_request **body, void **reply)
{
	void *info;
	HRESULT result = message_task_new(internal, 0, body_size, reply_size, user, run, &c_client::message_task_close, event, task, (void **)body, &info, reply);
	if (SUCCEEDED(result))
	{
		(*body)->type = type;
		(*body)->size = body_size - 0x20;
		(*body)->sequence = sequence++;
		function_3cfd65((*body)->address, 0);
	}
	return result;
}

// Gives each file of a message its name on the server, with the sender and a random number, and adds up the sizes.
// @retail 0x3aa1a9
void c_client::messages_draft_name_files(s_draft *draft, s_user_id user, qword *total)
{
	*total = 0;
	if (draft->upload_count > 0)
	{
		s_guid guid;
		function_3cd0c0(&guid, sizeof(guid));
		s_upload *file = draft->uploads;
		for (word i = 0; i < draft->upload_count; file++, i++)
		{
			s_attribute *attribute = &draft->attributes.items[file->attribute].attribute;
			s_attached_file *stored = (s_attached_file *)(draft->data + attribute->offset);
			online_print(stored->name, FILE_NAME_SIZE, "//msg.%02x/u:%016I64x/%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x_%02x",
				(byte)(user.flags >> 8), user.id, guid.a, guid.b, guid.c, guid.d[0], guid.d[1], guid.d[2], guid.d[3],
				guid.d[4], guid.d[5], guid.d[6], guid.d[7], attribute->id);
			*total += stored->size;
		}
	}
}

// Copies the messages that the title may see. A success code of its own says that the list has not come from the server yet.
// @retail 0x3aa282
HRESULT c_client::messages_enumerate(long user, s_message_summary *out, dword *count)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = 0;
	dword written = 0;
	qword now;
	long listed;
	if (states[user].flags & USER_MESSAGES_MISSING)
		result = MESSAGES_INCOMPLETE;
	function_3303f3(&now);
	s_message *message = states[user].messages->messages;
	word left = states[user].messages->count;
	s_message_summary *next = out;
	while (left > 0)
	{
		left--;
		if (online_message_is_over(message, &now))
		{
			if (messages_is_for_us(message, &listed))
				messages_tell_removed(user, message);
			memcpy(message, message + 1, left * sizeof(s_message));
			states[user].messages->count--;
		}
		else
		{
			if (messages_is_for_us(message, &listed))
			{
				online_message_summarize(message, next, listed);
				written++;
				next++;
			}
			message++;
		}
	}
	memset(next, 0, (MOST_MESSAGES - written) * sizeof(s_message_summary));
	*count = written;
	return result;
}

// Deletes a message here and on the server, and blocks its sender if asked. The request waits if another one of the user runs.
// @retail 0x3aa39b
HRESULT c_client::messages_delete(long user, long number, long block)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = MESSAGES_NOT_FOUND;
	s_message_task *task = 0;
	s_message *message = states[user].messages->messages;
	for (word i = 0; i < states[user].messages->count; message++, i++)
	{
		if (message->number == number)
		{
			long listed;
			if (messages_is_for_us(message, &listed))
			{
				s_message_request *body;
				void *reply;
				result = message_task_new_request(0, REQUEST_DELETE, 0x30, 0x100, user, &c_client::messages_delete_step, logon->event, &task, &body, &reply);
				if (SUCCEEDED(result))
				{
					body->user_id = states[user].user_id;
					body->number = number;
					body->set = 0;
					if (block && message->sender != 0)
						body->set |= BLOCK_SENDER;
					if (states[user].messages->task == 0)
					{
						result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_OTHER, MESSAGE_PATH, reply, 0x100, 0, 0, body, 0x30, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
						if (FAILED(result))
							goto done;
						task->request_open = 1;
						task->state = TASK_SENT;
						states[user].messages->task = task;
					}
					else
					{
						task->next = states[user].messages->waiting;
						states[user].messages->waiting = task;
					}
					task = 0;
					messages_tell_removed(user, message);
					states[user].messages->count--;
					if (i < states[user].messages->count)
						memmove(message, message + 1, (states[user].messages->count - i) * sizeof(s_message));
				}
done:
				if (task != 0)
					message_task_close(task);
			}
			break;
		}
	}
	return result;
}

// Sends a message to one or more users.
// @retail 0x3aa54d
HRESULT c_client::messages_send(long user, s_draft *draft, dword count, const s_user_id *to, void *event, s_message_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	s_message_task *task = 0;
	s_send_request *body;
	void *reply;
	word header, attributes_size;
	*out = 0;
	if (draft->attributes.count > 0)
	{
		header = draft->attributes.count * sizeof(s_attribute) + 4;
		attributes_size = header + draft->attributes.used;
	}
	else
	{
		header = 0;
		attributes_size = 0;
	}
	dword body_size = attributes_size + count * 8 + 0x4e;
	dword reply_size = count * 12 + 0x126;
	result = message_task_new_request(0, REQUEST_SEND, body_size, reply_size, user, &c_client::messages_send_step, event, &task, (s_message_request **)&body, &reply);
	if (SUCCEEDED(result))
	{
		qword total;
		messages_draft_name_files(draft, online_users[user].id, &total);
		task->total_size = total + body_size;
		body->user_id = states[user].user_id;
		body->context = draft->context;
		body->flags = draft->flags;
		body->title_id = message_title_id;
		body->minutes = draft->minutes;
		body->attributes_size = attributes_size;
		body->user_count = (word)count;
		body->type = draft->type;
		memset(body->name, 0, sizeof(body->name));
		s_user *me = logon_get_users();
		strncpy(body->name, me[user].name, sizeof(body->name));
		qword *ids = body->users;
		const s_user_id *next = to;
		for (dword i = 0; i < count; i++)
			*ids++ = (next++)->id;
		if (draft->attributes.count > 0)
		{
			memcpy(ids, &draft->attributes, header);
			memcpy((byte *)ids + header, draft->data, draft->attributes.used);
		}
		if (draft->upload_count > 0)
		{
			wchar name[0x100];
			qword time;
			s_upload *file = &draft->uploads[draft->upload_count - 1];
			s_attached_file *info = (s_attached_file *)(draft->data + draft->attributes.items[file->attribute].attribute.offset);
			MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
			online_message_file_end(draft->minutes, &time);
			if (info->size == 0)
				result = storage_upload_folder_start(FILE_OF_MESSAGE, user, name, time, file->path, 0, event, &file->task);
			else
				result = storage_upload_memory_start(FILE_OF_MESSAGE, user, name, time, file->data, info->size, 0, event, &file->task);
			if (FAILED(result))
				goto done;
			task->state = TASK_UPLOADING;
		}
		else
		{
			result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_SEND, MESSAGE_PATH, reply, reply_size, 0, 0, body, body_size, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
			if (FAILED(result))
				goto done;
			task->request_open = 1;
			task->state = TASK_SENT;
		}
		task->draft = draft;
		draft->task = task;
		*out = task;
		task = 0;
	}
done:
	if (task != 0)
		message_task_close(task);
	return result;
}

// Makes a task for a request to any service that may carry a message. The address is kept, since the files are stored first.
// @retail 0x3aa83a
HRESULT c_client::message_task_new_carrier(dword service, dword method, const char *url, dword info_size, dword body_size, dword reply_size, long user, s_draft *draft, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **out, void **info, void **body)
{
	qword total = 0;
	s_draft *carried;
	if (draft != 0)
		carried = draft;
	s_message_task *task;
	s_post *post;
	void *reply;
	HRESULT result = message_task_new(0, info_size + sizeof(s_post) - 4, body_size, reply_size, user, run, cleanup, event, &task, (void **)&post, body, &reply);
	if (SUCCEEDED(result))
	{
		if (draft != 0)
		{
			carried->task = task;
			task->draft = carried;
			messages_draft_name_files(carried, online_users[task->user].id, &total);
		}
		task->total_size = body_size + total;
		post->service = service;
		post->method = method;
		strcpy(post->url, url);
		post->info_size = info_size;
		post->body_size = body_size;
		post->reply_size = reply_size;
		*out = task;
		*info = post->data;
	}
	return result;
}

// Asks for a message with its attributes; the server can change its flags at the same time.
// @retail 0x3aa93a
HRESULT c_client::messages_details_start(void *internal, long user, long number, word size, dword set, dword clear, void *event, s_message_task **out)
{
	*out = 0;
	s_message_task *task = 0;
	s_message_request *body;
	void *reply;
	dword reply_size = size + 0x158;
	HRESULT result = message_task_new_request(internal, REQUEST_DETAILS, 0x34, reply_size, user, &c_client::messages_details_step, event, &task, &body, &reply);
	if (SUCCEEDED(result))
	{
		body->user_id = states[user].user_id;
		body->number = number;
		body->set = set;
		body->clear = clear;
		result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_DETAILS, MESSAGE_PATH, reply, reply_size, 0, 0, body, 0x34, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = TASK_SENT;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		message_task_close(task);
	return result;
}

// Waits for the list of messages and compares it with the old one: tells the listeners what is new and what is gone. Then goes
// on with the details of the first message that a listener wants.
// @retail 0x3aaa12
HRESULT c_client::messages_list_step(s_message_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case TASK_SENT:
		result = task_continue(&task->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			s_list_reply *data;
			dword size;
			qword start, end;
			dword status;
			result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				s_list_reply *reply;
				if (data != 0 && status == HTTP_OK && size >= 0x26 && (reply = data)->type == REPLY_LIST)
				{
					result = reply->result;
					if (SUCCEEDED(result))
					{
						long known[MOST_MESSAGES], is_new[MOST_MESSAGES];
						qword now;
						long listed;
						word *count = &reply->count;
						if (size < *count * sizeof(s_message) + 0x26)
							goto bad;
						memset(known, 0, sizeof(known));
						memset(is_new, 0, sizeof(is_new));
						function_3303f3(&now);
						s_message_list *list = states[task->user].messages;
						s_message *messages = reply->messages;
						s_message *message = messages;
						s_message *entry;
						word i, j;
						for (i = 0; i < *count; message++, i++)
						{
							if (!messages_is_valid(message))
								goto bad;
							if (!online_message_is_over(message, &now))
							{
								entry = list->messages;
								for (j = 0; j < list->count; entry++, j++)
								{
									if (entry->number == message->number)
									{
										known[j] = 1;
										break;
									}
								}
								if (j >= list->count)
								{
									is_new[i] = 1;
									for (dword k = 0; k < list->new_count; k++)
									{
										if (list->new_numbers[k] == message->number)
										{
											list->new_count--;
											if (k < list->new_count)
												memmove(&list->new_numbers[k], &list->new_numbers[k + 1], (list->new_count - k) * sizeof(long));
											break;
										}
									}
								}
							}
						}
						entry = list->messages;
						for (i = 0; i < list->count; entry++, i++)
						{
							if (!known[i])
							{
								if (entry->flags & MESSAGE_DETAILS_WANTED)
								{
									entry->flags &= ~MESSAGE_DETAILS_WANTED;
									list->details_count--;
								}
								if (messages_is_for_us(entry, &listed))
									messages_tell_removed(task->user, entry);
							}
						}
						long wanted = 0;
						list->count = 0;
						list->details_count = 0;
						memset(list->messages, 0, sizeof(list->messages));
						word wanted_size;
						message = messages;
						entry = list->messages;
						for (i = 0; i < *count; message++, i++)
						{
							if (!online_message_is_over(message, &now))
							{
								*entry = *message;
								if (is_new[i] && messages_is_for_us(entry, &listed))
								{
									long unwanted = 1;
									for (dword k = 0; k < MOST_LISTENERS; k++)
									{
										message_listener on_message = message_listeners[k].on_message;
										if (on_message != 0 && (message_listeners[k].user == -1 || message_listeners[k].user == task->user))
										{
											void *object = message_listeners[k].object;
											if ((this->*on_message)(object, task->user, 0, entry))
											{
												if (wanted == 0)
												{
													wanted = entry->number;
													wanted_size = entry->size;
												}
												else if (wanted != entry->number && !(entry->flags & MESSAGE_DETAILS_WANTED))
												{
													entry->flags |= MESSAGE_DETAILS_WANTED;
													list->details_count++;
												}
												unwanted = 0;
											}
										}
									}
									teams_message_arrived(task->user, entry);
									if (unwanted)
										events.events_add_notice(task->user, entry);
								}
								entry++;
								list->count++;
								if (list->count >= MOST_MESSAGES)
									break;
							}
						}
						if (wanted != 0)
						{
							web_request_shut_down(&task->request);
							memset(&task->request, 0, sizeof(task->request));
							task->request_open = 0;
							task->run = &c_client::messages_details_step;
							s_message_request *body = &task->body;
							body->type = REQUEST_DETAILS;
							body->size = 0x14;
							body->sequence = sequence++;
							function_3cfd65(body->address, 0);
							body->user_id = states[task->user].user_id;
							body->number = wanted;
							body->set = 0;
							body->clear = 0;
							void *const &answer = body->reply;     // a reference only for the compiler
							result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_DETAILS, MESSAGE_PATH, answer, wanted_size + 0x158, 0, 0, body, 0x34, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
							if (SUCCEEDED(result))
							{
								task->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = TASK_DONE;
					}
				}
				else
bad:
					result = ONLINE_BAD_REPLY;
			}
		}
		task->request.result = result;
		task->state = TASK_FINISHED;
		break;
	case TASK_FINISHED:
		result = task->request.result;
		break;
	}
	return result;
}

// Waits for one new message and adds it to the list. Goes on with its details if a listener wants them.
// @retail 0x3aae77
HRESULT c_client::messages_fetch_step(s_message_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case TASK_SENT:
		result = task_continue(&task->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			s_message_reply *data;
			dword size;
			qword start, end;
			dword status;
			result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				s_message_reply *reply;
				if (data != 0 && status == HTTP_OK && size >= 0x58 && (reply = data)->type == REPLY_ONE)
				{
					result = reply->result;
					if (SUCCEEDED(result))
					{
						s_message *message = &reply->message;
						if (!messages_is_valid(message))
							goto bad;
						if (messages_add(task->user, message))
						{
							long number = reply->message.number;
							word message_size = reply->message.size;
							web_request_shut_down(&task->request);
							memset(&task->request, 0, sizeof(task->request));
							task->request_open = 0;
							task->run = &c_client::messages_details_step;
							s_message_request *body = &task->body;
							body->type = REQUEST_DETAILS;
							body->size = 0x14;
							body->sequence = sequence++;
							function_3cfd65(body->address, 0);
							body->user_id = states[task->user].user_id;
							body->number = number;
							body->set = 0;
							body->clear = 0;
							void *const &answer = body->reply;     // a reference only for the compiler
							result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_DETAILS, MESSAGE_PATH, answer, message_size + 0x158, 0, 0, body, 0x34, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
							if (SUCCEEDED(result))
							{
								task->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = TASK_DONE;
					}
				}
				else
bad:
					result = ONLINE_BAD_REPLY;
			}
		}
		task->request.result = result;
		task->state = TASK_FINISHED;
		break;
	case TASK_FINISHED:
		result = task->request.result;
		break;
	}
	return result;
}

// True if the task fetches the message with this number.
// @retail 0x3ab026
long c_client::messages_is_fetching(s_message_task *task, long user, long number)
{
	if (task->run != &c_client::messages_fetch_step)
		return 0;
	return task->body.number == number;
}

// @retail 0x3ab04a
HRESULT __stdcall XOnlineMessageEnumerate(long user, s_message_summary *out, dword *count)
{
	return g_online_client->messages_enumerate(user, out, count);
}

// @retail 0x3ab055
HRESULT __stdcall XOnlineMessageDelete(long user, long number, long block)
{
	return g_online_client->messages_delete(user, number, block);
}

// @retail 0x3ab060
HRESULT __stdcall XOnlineMessageSend(long user, s_draft *draft, dword count, const s_user_id *users, void *event, s_message_task **out)
{
	return g_online_client->messages_send(user, draft, count, users, event, out);
}

// Asks for the attributes of a message in the list; flags to set and to clear are sent along and changed here too.
// @retail 0x3ab06f
HRESULT c_client::messages_details(long user, long number, dword set, dword clear, void *event, s_message_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*out = 0;
	s_message *message = states[user].messages->messages;
	for (word i = 0; i < states[user].messages->count; message++, i++)
	{
		if (message->number == number)
		{
			long listed;
			if (!messages_is_for_us(message, &listed))
				break;
			if (message->size == 0)
				return MESSAGES_NO_DETAILS;
			HRESULT result = messages_details_start(0, user, message->number, message->size, set, clear, event, out);
			if (SUCCEEDED(result))
				message->flags = (message->flags | set) & ~clear;
			return result;
		}
	}
	return MESSAGES_NOT_FOUND;
}

// Asks for all messages of a user.
// @retail 0x3ab112
HRESULT c_client::messages_list_start(long user, void *event, s_message_task **out)
{
	*out = 0;
	s_message_task *task = 0;
	s_message_request *body;
	void *reply;
	HRESULT result = message_task_new_request((void *)1, REQUEST_LIST, 0x34, 0x1a8a, user, &c_client::messages_list_step, event, &task, &body, &reply);
	if (SUCCEEDED(result))
	{
		body->size = 8;
		body->user_id = states[user].user_id;
		result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_OTHER, MESSAGE_PATH, reply, 0x1a8a, 0, 0, body, 0x28, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = TASK_SENT;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		message_task_close(task);
	return result;
}

// Asks for one new message.
// @retail 0x3ab1d9
HRESULT c_client::messages_fetch_start(long user, long number, void *event, s_message_task **out)
{
	*out = 0;
	s_message_task *task = 0;
	s_message_request *body;
	void *reply;
	HRESULT result = message_task_new_request((void *)1, REQUEST_ONE, 0x34, 0x1158, user, &c_client::messages_fetch_step, event, &task, &body, &reply);
	if (SUCCEEDED(result))
	{
		body->size = 12;
		body->user_id = states[user].user_id;
		body->number = number;
		result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_OTHER, MESSAGE_PATH, reply, 0x1158, 0, 0, body, 0x2c, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = TASK_SENT;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		message_task_close(task);
	return result;
}

// @retail 0x3ab2a6
HRESULT __stdcall XOnlineMessageDetails(long user, long number, dword set, dword clear, void *event, s_message_task **out)
{
	return g_online_client->messages_details(user, number, set, clear, event, out);
}

// Called while the logon lasts. Notes what the server's counters say about new and deleted messages, then starts one request at
// a time: deletions, the whole list, details, single messages.
// @retail 0x3ab2b5
void c_client::messages_step(s_logon_task *logon_task)
{
	long silent = 0;
	long any = 0;
	long busy = 0;
	dword i, j, k;
	word index;
	if (notices_without_lists)
	{
		for (i = 0; i < MOST_LISTENERS; i++)
			if (message_listeners[i].on_message != 0)
				break;
		if (i >= MOST_LISTENERS)
			silent = 1;
	}
	for (i = 0; i < 4; i++)
	{
		s_message_list *list = states[i].messages;
		if (list != 0)
		{
			any = 1;
			if (list->task != 0)
			{
				if (task_continue(list->task) != 0)
				{
					task_close(list->task);
					list->task = 0;
					while (list->waiting != 0)
					{
						s_message_task *task = list->waiting;
						list->waiting = task->next;
						byte *body = task->data;
						void *const &answer = body + 0x30;     // a reference only for the compiler
						HRESULT result = web_request_init(MESSAGE_SERVICE, MESSAGE_METHOD_OTHER, MESSAGE_PATH, answer, 0x100, 0, 0, body, 0x30, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
						if (FAILED(result))
						{
							message_task_close(task);
							states[i].flags |= USER_READ_MESSAGES;
						}
						else
						{
							task->request_open = 1;
							task->state = TASK_SENT;
							list->task = task;
							busy = 1;
							break;
						}
					}
				}
				else
					busy = 1;
			}
			s_numbers added, removed;
			memset(&added, 0, sizeof(added));
			memset(&removed, 0, sizeof(removed));
			if (events.events_get_message_news(i, silent, &added, &removed))
			{
				if (added.count <= 3 && removed.count <= 3)
				{
					for (j = 0; j < removed.count; j++)
					{
						word count = list->count;
						s_message *message = list->messages;
						for (index = 0; index < count; message++, index++)
						{
							if (message->number == removed.numbers[j])
							{
								long listed;
								if (messages_is_for_us(message, &listed))
									messages_tell_removed(i, message);
								list->count--;
								if (index < list->count)
									memmove(message, message + 1, (list->count - index) * sizeof(s_message));
								break;
							}
						}
						if (index >= count)
						{
							if (list->task != 0 && messages_is_fetching(list->task, i, removed.numbers[j]))
							{
								states[i].flags |= USER_READ_MESSAGES;
								added.count = 0;
								break;
							}
							for (k = 0; k < list->new_count; k++)
							{
								if (list->new_numbers[k] == removed.numbers[j])
								{
									states[i].flags |= USER_READ_MESSAGES;
									added.count = 0;
									break;
								}
							}
							if (index < list->new_count)     // retail compares index, not k
								break;
						}
					}
					if (added.count > 0)
					{
						const dword &total = list->new_count + added.count;     // a reference only for the compiler
						if (total <= MOST_NEW)
						{
							for (dword n = 0; n < added.count; n++)
							{
								for (k = 0; k < removed.count; k++)
								{
									if (removed.numbers[k] == added.numbers[n])
									{
										states[i].flags |= USER_READ_MESSAGES;
										break;
									}
								}
								if (k < removed.count)
									break;
								const long *const &number = &added.numbers[n];     // a reference only for the compiler
								list->new_numbers[list->new_count] = *number;
								list->new_count++;
							}
						}
						else
							states[i].flags |= USER_READ_MESSAGES;
					}
				}
				else
					states[i].flags |= USER_READ_MESSAGES;
			}
		}
	}
	if (any && !busy && !silent)
	{
		if (FAILED(service_get_info(MESSAGE_SERVICE, 0)))
		{
			for (i = 0; i < 4; i++)
			{
				if (states[i].messages != 0)
				{
					states[i].flags &= ~USER_MESSAGES_MISSING;
					events.users[i].loading = 0;
				}
			}
		}
		else
		{
			for (i = 0; i < 4; i++)
			{
				s_message_list *list = states[i].messages;
				if (list != 0)
				{
					if (states[i].flags & USER_READ_MESSAGES)
					{
						states[i].flags &= ~USER_READ_MESSAGES;
						list->new_count = 0;
						if (messages_list_start(i, logon_task->event, &list->task) == 0)
							return;
					}
					if (list->details_count > 0)
					{
						s_message *message = list->messages;
						for (index = 0; index < list->count; message++, index++)
						{
							if (message->flags & MESSAGE_DETAILS_WANTED)
							{
								message->flags &= ~MESSAGE_DETAILS_WANTED;
								list->details_count--;
								if (messages_details_start((void *)1, i, message->number, message->size, 0, 0, logon_task->event, &list->task) == 0)
									return;
							}
						}
					}
					if (states[i].flags & USER_MESSAGES_MISSING)
					{
						states[i].flags &= ~USER_MESSAGES_MISSING;
						events.users[i].loading = 0;
					}
					if (list->new_count > 0)
					{
						long number = list->new_numbers[0];
						list->new_count--;
						if (list->new_count > 0)
							memmove(&list->new_numbers[0], &list->new_numbers[1], list->new_count * sizeof(long));
						if (messages_fetch_start(i, number, logon_task->event, &list->task) == 0)
							return;
					}
				}
			}
		}
	}
}
#pragma pack(pop)
