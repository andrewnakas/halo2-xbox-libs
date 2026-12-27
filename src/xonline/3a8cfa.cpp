// Online library: messages between users. Reading back an attribute of a message to send, the listeners told about new and
// removed messages, the send task (uploads the attached files first), the checks of a received message, the message list.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

#define ONLINE_WRONG_SIZE            0x80150001 // a buffer, a list or an answer is too small
#define ONLINE_NOT_STARTED           0x80150005 // there is no client
#define ONLINE_BAD_REPLY             0x8015000a // the server sent something else
#define ONLINE_WRONG_TYPE            0x8015000c // the attribute has another type
#define MESSAGES_NO_ATTRIBUTE        0x80155a03
#define TASK_DONE                    0x1500f0   // results of a task; 0 means that it goes on
#define E_FAIL                       0x80004005
#define E_OUTOFMEMORY                0x8007000e

// the types of messages
#define MESSAGE_FROM_TITLE           1          // the text or the file of a title
#define MESSAGE_FRIEND_REQUEST       2
#define MESSAGE_GAME_INVITE          3
#define MESSAGE_TEAM_RECRUIT         4
#define MESSAGE_COMPETITION_REMINDER 5
#define MESSAGE_COMPETITION_REQUEST  6
#define MESSAGE_TYPE_7               7          // cannot be sent by a user

// the flags of a message
#define MESSAGE_HAS_FILE             4          // a file, a word and a number that come together
#define MESSAGE_HAS_TEXT             8          // a text and its language
#define MESSAGE_ABOUT_TEAM           0x40       // the context is a team
#define MESSAGE_ABOUT_COMPETITION    0x80       // the context is a competition
#define MESSAGE_DETAILS_WANTED       0x200000   // set here: a listener waits for the attributes
#define MESSAGE_FOR_ANY_TITLE        0x800000   // wanted even if it comes from another title
#define DRAFT_OF_LIBRARY             0x200000   // in a message to send: the task frees it

// the types of attributes; the type is the high byte of a key
#define ATTRIBUTE_NOTHING            1
#define ATTRIBUTE_BYTE               2
#define ATTRIBUTE_WORD               3
#define ATTRIBUTE_DWORD              4
#define ATTRIBUTE_QWORD              5
#define ATTRIBUTE_TEXT               6          // UTF-8 on the way, wide characters for the title
#define ATTRIBUTE_QWORD_7            7          // handled like the type before
#define ATTRIBUTE_BLOB               8          // a word for the size, then the bytes
#define ATTRIBUTE_FILE               9          // stored apart, the message has its size and its name
#define ATTRIBUTE_BOOL               10
#define ATTRIBUTE_DWORD_11           11         // handled like a dword

// the ids with a fixed meaning; the id is the low byte of a key
#define ID_FILE                      0xc1
#define ID_FILE_WORD                 0xc2
#define ID_FILE_NUMBER               0xc3       // not 0
#define ID_TEXT                      0xc4
#define ID_LANGUAGE                  0xc5
#define ID_FIRST_OF_TYPE             0x81       // of an invitation the session
#define KEY_FILE                     0x9c1
#define FILE_IS_PATH                 2          // flag of a file: it was given as a path

#define TASK_UPLOADING               0          // states of a message task: the files go first
#define TASK_SENT                    1          // the request is under way
#define TASK_FINISHED                2          // the result stands in the request
#define MESSAGE_SERVICE              0x12
#define MESSAGE_PATH                 "/xpnfront/xmessaging.srf"
#define MESSAGE_METHOD_SEND          1          // what is limited in its rate by itself
#define REPLY_DETAILS                0x68
#define REPLY_DELETED                0x69
#define REPLY_MESSAGE_SENT           0x6a
#define REQUEST_TIMEOUT              30000      // ms
#define HTTP_OK                      200
#define FILE_OF_MESSAGE              2          // kind of a stored file
#define UPLOAD_FROM_OWN_HEAP         0x40000000 // flag: takes its memory from the heap of the library

#define MOST_MESSAGES                125        // in the list of a user
#define MOST_LISTENERS               8
#define MOST_FILES                   16         // of a message
#define USER_READ_MESSAGES           0x40       // flag of a user: the list has to be read from the server

#define WANTED_ALWAYS                1          // flags for messages_is_wanted
#define WANTED_BY_ANY_TITLE          4
#define WANTED_BY_LISTED_TITLES      0x20
#define TAG_MESSAGE_TASK             0x91       // tag of memory
#define CP_UTF8                      0xfde9

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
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

struct s_draft                    // a message that is written, to be sent
{
	dword task;                   // the task that sends it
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

struct s_send_reply
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	word count;                   // 0x24
	struct { qword id; HRESULT result; } users[1]; // 0x26
};

struct s_send_request
{
	byte unknown_00[0x3a];
	word attributes_size;         // 0x3a
	word user_count;              // 0x3c
	byte unknown_3e[0x4e - 0x3e];
	qword users[1];               // 0x4e, then the attributes
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_message_list
{
	byte unknown_00[0x20];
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

struct __single_inheritance c_client;
struct s_message_task;
struct s_user_id;
typedef HRESULT (c_client::*message_task_step)(s_message_task *);
typedef void (c_client::*message_task_cleanup)(s_message_task *);
typedef HRESULT (c_client::*message_listener)(void *object, long user, long removed, s_message *);
typedef void (c_client::*details_listener)(void *object, long user, s_message *, s_message_task *);

struct s_request_info { HRESULT result; dword expected_reply; dword time; };

struct s_post                     // the web request that is made when the files are stored
{
	dword service, method;
	char url[0x80];               // 0x8
	dword info_size;              // 0x88
	dword body_size;              // 0x8c
	dword reply_size;             // 0x90
	byte data[4];                 // 0x94
};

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
		byte data[4];
	};
};

struct s_message_request { dword type; dword size; dword sequence; byte address[0x14]; };

// the start of s_message_list; waiting: deletions that wait for the task
struct s_message_list_head { void *task; s_message_task *waiting; void *handle; };

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0xc];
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

struct c_events { void events_add_notice(long user, s_message *message); };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0x13a8 - 8];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	byte unknown_14cc[0x14fc - 0x14cc];
	s_listener message_listeners[MOST_LISTENERS]; // 0x14fc
	byte unknown_157c[4];
	c_events events;              // 0x1580
	byte unknown_1581[0x185c - 0x1584];
	dword title_count;            // 0x185c: other titles whose messages the title wants
	dword titles[1];              // 0x1860

	HRESULT messages_draft_get(s_draft *draft, word key, dword size, void *value, dword *value_size, dword *value_flags);
	void messages_get_list(long user, s_message **messages, dword *count);
	void messages_add_listener(message_listener on_message, details_listener on_details, dword user, void *object);
	void messages_remove_listener(message_listener on_message, details_listener on_details, dword user, void *object);
	HRESULT message_task_send(s_message_task *task);
	qword messages_draft_get_context(s_draft *draft);
	word messages_draft_free_places(s_draft *draft);
	void messages_draft_hand_over(s_message_task *task);
	word messages_draft_size(s_draft *draft);
	void messages_draft_write(s_message_task *task, dword size, byte *out);
	s_request_info *message_task_get_info(s_message_task *task);
	long message_task_get_user(s_message_task *task);
	HRESULT message_task_get_reply(s_message_task *task, dword **data, dword *size);
	HRESULT messages_check_nothing(const char *name, long user, s_draft *draft, dword count, const s_user_id *users);
	long messages_is_valid(s_message *message);
	long messages_are_details_valid(dword size, s_attributes *attributes, s_message *message, qword *total);
	void message_task_set_user(s_message_task *task, long old_user, long user);
	long messages_is_wanted(byte type, dword flags);
	HRESULT message_task_new(void *internal, dword info_size, dword body_size, dword reply_size, long user, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **task, void **info, void **body, void **reply);
	void message_task_close(s_message_task *task);
	HRESULT messages_delete_step(s_message_task *task);
	HRESULT messages_send_step(s_message_task *task);
	void messages_tell_removed(long user, s_message *message);
	void messages_details_arrived(long user, s_message *message, s_message_task *task);
	void messages_free_list(long user, s_message_list_head *list);
	void message_task_close_carrier(s_message_task *task);
	HRESULT message_task_step_carrier(s_message_task *task);
	long messages_is_for_us(s_message *message, long *listed);
	HRESULT message_task_new_request(void *internal, dword type, dword body_size, dword reply_size, long user, message_task_step run, void *event, s_message_task **task, s_message_request **body, void **reply);
	HRESULT messages_details_step(s_message_task *task);
	long messages_add(long user, s_message *message);
	void release_draft(s_message_task *task);

	HRESULT messages_get_attribute(void *task, word key, dword size, void *value, dword *value_size, dword *value_flags);
	HRESULT messages_download_file(void *task, word key, void *buffer, dword size, dword event, dword out);
	HRESULT messages_download_get_result(dword task, dword data, dword size, dword total);
	HRESULT messages_draft_new(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out);
	HRESULT messages_draft_free(s_draft *draft);
	HRESULT messages_draft_set(s_draft *draft, word key, dword size, const void *value, dword flags);
	HRESULT storage_upload_folder_start(long, long user, const wchar *name, qword time, const char *path, dword flags, void *event, void **task);
	HRESULT storage_upload_memory_start(long, long user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **task);
	HRESULT storage_get_progress(void *task, long, long, qword *size);
	void teams_message_arrived(long user, s_message *message);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT web_request_get_results(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT web_request_init(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	void web_request_shut_down(s_request *);
	void *memory_allocate(dword size, dword tag);
	void memory_free(void *, dword tag);
	void *heap_allocate(dword size, dword tag);
	void heap_free(void *);
	void function_3cf955(long user, void *);
	dword function_3cfd65(void *address, long);
};

extern c_client *g_online_client;
extern long g_online_messages_of_other_titles, g_online_messages_of_unknown_types;

void __stdcall function_3303f3(qword *);
void __stdcall online_message_file_end(word minutes, qword *time);
long __stdcall online_message_is_over(const s_message *message, const qword *now);
long __stdcall online_message_key_is_valid(byte kind, word attribute);

// Reads back an attribute of a message to send. For a file it gives the bytes or, if it was named by a path, the path.
// @retail 0x3a8cfa
HRESULT c_client::messages_draft_get(s_draft *draft, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword file_flags = 0;
	word count = draft->attributes.count;
	s_attribute *attribute = &draft->attributes.items[0].attribute;
	for (word i = 0; i < count; attribute++, i++)
	{
		if (attribute->id == (byte)key)
		{
			word type = attribute->type;
			if ((byte)type != (byte)(key >> 8))
			{
				result = ONLINE_WRONG_TYPE;
				goto done;
			}
			const void *source;
			dword length;
			long flag;
			switch ((byte)type)
			{
			case ATTRIBUTE_NOTHING:
				length = 0;
				source = 0;
				break;
			case ATTRIBUTE_BYTE:
				length = 1;
				source = &attribute->offset;
				break;
			case ATTRIBUTE_WORD:
				length = 2;
				source = &attribute->offset;
				break;
			case ATTRIBUTE_DWORD:
			case ATTRIBUTE_DWORD_11:
				length = 4;
				source = draft->data + attribute->offset;
				break;
			case ATTRIBUTE_TEXT:
			{
				byte *text = draft->data + attribute->offset;
				int written = MultiByteToWideChar(CP_UTF8, 0, (char *)text + 2, *(word *)text, (wchar *)value, size >> 1);
				if (written < 0)
				{
					result = E_FAIL;
					goto done;
				}
				source = 0;
				length = written;
				break;
			}
			case ATTRIBUTE_QWORD:
			case ATTRIBUTE_QWORD_7:
				length = 8;
				source = draft->data + attribute->offset;
				break;
			case ATTRIBUTE_BLOB:
			{
				byte *blob = draft->data + attribute->offset;
				length = *(word *)blob;
				source = blob + 2;
				break;
			}
			case ATTRIBUTE_FILE:
			{
				s_upload *file = draft->uploads;
				for (word j = 0; j < draft->upload_count; file++, j++)
				{
					if (file->attribute == i)
					{
						s_attached_file *stored = (s_attached_file *)(draft->data + attribute->offset);
						length = stored->size;
						if (length != 0)
							source = file->data;
						else
						{
							source = file->path;
							length = strlen(file->path) + 1;
						}
						file_flags = stored->flags;
						break;
					}
				}
				break;
			}
			case ATTRIBUTE_BOOL:
				flag = *(byte *)&attribute->offset != 0;
				length = 4;
				source = &flag;
				break;
			default:
				source = 0;
				length = 0;
				break;
			}
			if (size >= length)
			{
				if (source != 0)
					memcpy(value, source, length);
				result = 0;
			}
			else
				result = ONLINE_WRONG_SIZE;
			if (value_size != 0)
				*value_size = length;
			if (value_flags != 0)
				*value_flags = file_flags;
			goto done;
		}
	}
	result = MESSAGES_NO_ATTRIBUTE;
done:
	return result;
}

// The messages of a user and their number.
// @retail 0x3a8ea5
void c_client::messages_get_list(long user, s_message **messages, dword *count)
{
	s_message_list *list = states[user].messages;
	*messages = list->messages;
	*count = list->count;
}

// Adds a listener and shows it all messages that are there. Those whose details it wants are marked.
// @retail 0x3a8ec9
void c_client::messages_add_listener(message_listener on_message, details_listener on_details, dword user, void *object)
{
	for (dword i = 0; i < MOST_LISTENERS; i++)
	{
		if (message_listeners[i].on_message == 0)
		{
			message_listeners[i].on_message = on_message;
			message_listeners[i].on_details = on_details;
			message_listeners[i].user = user;
			message_listeners[i].object = object;
			dword j;
			if (user == -1)
				j = 0;
			else
				j = user;
			for (; j < 4; j++)
			{
				s_message_list *list = states[j].messages;
				if (list != 0)
				{
					s_message *message = list->messages;
					for (word k = 0; k < list->count; message++, k++)
					{
						if ((this->*on_message)(object, j, 0, message) && !(message->flags & MESSAGE_DETAILS_WANTED))
						{
							message->flags |= MESSAGE_DETAILS_WANTED;
							list->details_count++;
						}
					}
				}
				if (user != -1)
					break;
			}
			break;
		}
	}
}

// @retail 0x3a8fac
void c_client::messages_remove_listener(message_listener on_message, details_listener on_details, dword user, void *object)
{
	for (dword i = 0; i < MOST_LISTENERS; i++)
	{
		if (message_listeners[i].on_message == on_message && message_listeners[i].on_details == on_details && message_listeners[i].user == user && message_listeners[i].object == object)
		{
			message_listeners[i].on_message = 0;
			message_listeners[i].user = -1;
			message_listeners[i].on_details = 0;
			message_listeners[i].object = 0;
			break;
		}
	}
}

// The team or the competition that a message to send is about.
// @retail 0x3a9010
qword c_client::messages_draft_get_context(s_draft *draft)
{
	return draft->context;
}

// How many attributes of the announced number are still open.
// @retail 0x3a901d
word c_client::messages_draft_free_places(s_draft *draft)
{
	return draft->limit - draft->attributes.count;
}

// From now on the task frees the message that it sends.
// @retail 0x3a9033
void c_client::messages_draft_hand_over(s_message_task *task)
{
	task->draft->flags |= DRAFT_OF_LIBRARY;
}

// The size of the attributes as they are sent, 0 if there are none.
// @retail 0x3a9044
word c_client::messages_draft_size(s_draft *draft)
{
	word size;
	if (draft->attributes.count > 0)
	{
		size = draft->attributes.count * sizeof(s_attribute) + 4;
		size += draft->attributes.used;
	}
	else
		size = 0;
	return size;
}

// Writes the attributes into a request.
// @retail 0x3a906b
void c_client::messages_draft_write(s_message_task *task, dword size, byte *out)
{
	s_draft *draft = task->draft;
	if (draft->attributes.count > 0)
	{
		word header = draft->attributes.count * sizeof(s_attribute) + 4;
		memcpy(out, &draft->attributes, header);
		memcpy(out + header, draft->data, draft->attributes.used);
	}
}

// Starts a request: first the storing of the last file if the message has any, else the request itself.
// @retail 0x3a90cb
HRESULT c_client::message_task_send(s_message_task *task)
{
	HRESULT result;
	s_draft *draft = task->draft;
	if (draft != 0 && draft->upload_count > 0)
	{
		wchar name[0x100];
		qword time;
		s_upload *file = &draft->uploads[draft->upload_count - 1];
		s_attached_file *info = (s_attached_file *)(draft->data + draft->attributes.items[file->attribute].attribute.offset);
		MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
		online_message_file_end(draft->minutes, &time);
		if (info->size == 0)
			result = storage_upload_folder_start(FILE_OF_MESSAGE, task->user, name, time, file->path, 0, task->event, &file->task);
		else
			result = storage_upload_memory_start(FILE_OF_MESSAGE, task->user, name, time, file->data, info->size, 0, task->event, &file->task);
		if (SUCCEEDED(result))
			task->state = TASK_UPLOADING;
	}
	else
	{
		byte *body = task->post.data + task->post.info_size;
		byte *reply = body + task->post.body_size;
		result = web_request_init(task->post.service, task->post.method, task->post.url, reply, task->post.reply_size, 0, 0, body, task->post.body_size, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = TASK_SENT;
		}
	}
	return result;
}

// The part of a task that belongs to its maker, in front of the request.
// @retail 0x3a91fc
s_request_info *c_client::message_task_get_info(s_message_task *task)
{
	return (s_request_info *)task->post.data;
}

// The user of a task. Also called for a message to send: there the same place holds the flags, and the linker has joined the
// two functions.
// @retail 0x3a9208
long c_client::message_task_get_user(s_message_task *task)
{
	return task->user;
}

// The reply of the server; an error if there is none or if the web server reports one.
// @retail 0x3a9212
HRESULT c_client::message_task_get_reply(s_message_task *task, dword **data, dword *size)
{
	dword status;
	HRESULT result = web_request_get_results(&task->request, data, size, 0, 0, &status, 0);
	if (SUCCEEDED(result) && (*data == 0 || status != HTTP_OK))
		result = ONLINE_BAD_REPLY;
	return result;
}

// True if a message of another title is to be shown. Friend requests always are.
// @retail 0x3a924f
long c_client::messages_is_wanted(byte type, dword flags)
{
	if (flags & WANTED_ALWAYS)
		return 1;
	if ((flags & WANTED_BY_LISTED_TITLES) && title_count > 0)
		return 1;
	switch (type)
	{
	case MESSAGE_FROM_TITLE:
	case MESSAGE_TEAM_RECRUIT:
	case MESSAGE_COMPETITION_REMINDER:
	case MESSAGE_COMPETITION_REQUEST:
	case MESSAGE_TYPE_7:
		break;
	case MESSAGE_FRIEND_REQUEST:
		return 1;
	default:
		if (g_online_messages_of_unknown_types)
			return 1;
		break;
	case MESSAGE_GAME_INVITE:
		if (flags & WANTED_BY_ANY_TITLE)
			return 1;
		break;
	}
	return g_online_messages_of_other_titles;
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

__forceinline void c_client::release_draft(s_message_task *task)
{
	if (task->draft != 0)
	{
		if (task->draft->upload_count > 0)
		{
			s_upload *file = &task->draft->uploads[task->draft->upload_count - 1];
			if (file->task != 0)
			{
				task_close(file->task);
				file->task = 0;
			}
		}
		task->draft->task = 0;
		if (task->draft->flags & DRAFT_OF_LIBRARY)
			messages_draft_free(task->draft);
		task->draft = 0;
	}
}

// Frees a task: gives up the upload that runs, lets go of the message, closes the web request.
// @retail 0x3a936e
void c_client::message_task_close(s_message_task *task)
{
	release_draft(task);
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	if (task->internal != 0)
		heap_free(task);
	else
		memory_free(task, TAG_MESSAGE_TASK);
}

// Waits for the answer to a deletion. After an error the list is read again.
// @retail 0x3a9407
HRESULT c_client::messages_delete_step(s_message_task *task)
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
			dword *data;
			dword size;
			qword start, end;
			dword status;
			result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == HTTP_OK && size >= 0x24 && *data == REPLY_DELETED)
				{
					result = data[8];
					if (SUCCEEDED(result))
						result = TASK_DONE;
				}
				else
					result = ONLINE_BAD_REPLY;
			}
		}
		task->request.result = result;
		task->state = TASK_FINISHED;
		if (FAILED(result))
			states[task->user].flags |= USER_READ_MESSAGES;
		break;
	case TASK_FINISHED:
		result = task->request.result;
		break;
	}
	return result;
}

// Stores the files of a message one after the other, the last one first, then sends the request and checks the reply. Result 1
// if some of the receivers did not get it.
// @retail 0x3a94b5
HRESULT c_client::messages_send_step(s_message_task *task)
{
	HRESULT result;
	dword size;
	s_send_reply *data;
	dword status;
	qword end, start;
	switch (task->state)
	{
	case TASK_SENT:
		result = task_continue(&task->request);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto finished;
		result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
		if (FAILED(result))
			goto finished;
		if (data != 0 && status == HTTP_OK)
		{
			if (task->run != &c_client::messages_send_step)
				goto finished;
			if (size >= 0x26 && data->type == REPLY_MESSAGE_SENT && size >= data->count * 12 + 0x26)
			{
				result = data->result;
				if (FAILED(result))
					goto finished;
				if (data->count >= 1)
				{
					word failed = 0;
					for (word i = 0; i < data->count; i++)
					{
						if (data->users[i].result & 0x80000000)
							failed++;
						else if (data->users[i].result == 0)
							goto bad;
					}
					if (failed > 0)
						result = 1;
					else
						result = TASK_DONE;
					goto finished;
				}
			}
		}
bad:
		result = ONLINE_BAD_REPLY;
		goto finished;
	case TASK_UPLOADING:
		{
			s_upload *file = &task->draft->uploads[task->draft->upload_count - 1];
			result = task_continue(file->task);
			if (result != 0)
			{
				qword uploaded;
				s_attribute *attribute = &task->draft->attributes.items[file->attribute].attribute;
				s_attached_file *info = (s_attached_file *)(task->draft->data + attribute->offset);
				if (info->size == 0)
				{
					s_send_request *body;
					if (task->run != &c_client::messages_send_step)
						body = (s_send_request *)(task->post.data + task->post.info_size);
					else
						body = (s_send_request *)task->data;
					s_attributes *attributes = (s_attributes *)&body->users[body->user_count];
					info = (s_attached_file *)((byte *)&attributes->items[attributes->count] + attribute->offset);
					uploaded = 0;
					storage_get_progress(file->task, 0, 0, &uploaded);
					info->size = (dword)uploaded;
					task->total_size += uploaded;
				}
				else
					uploaded = info->size;
				task_close(file->task);
				file->task = 0;
				if (FAILED(result))
					goto finished;
				task->draft->uploaded += uploaded;
				task->draft->upload_count--;
				if (task->draft->upload_count > 0)
				{
					qword time;
					wchar name[0x100];
					file--;
					info = (s_attached_file *)(task->draft->data + task->draft->attributes.items[file->attribute].attribute.offset);
					MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
					online_message_file_end(task->draft->minutes, &time);
					if (info->size == 0)
						result = storage_upload_folder_start(FILE_OF_MESSAGE, task->user, name, time, file->path, UPLOAD_FROM_OWN_HEAP, task->event, &file->task);
					else
						result = storage_upload_memory_start(FILE_OF_MESSAGE, task->user, name, time, file->data, info->size, UPLOAD_FROM_OWN_HEAP, task->event, &file->task);
					if (FAILED(result))
						goto finished;
					goto sent;
				}
				{
					long service, method;
					const char *url;
					byte *body = task->data;
					dword body_size, reply_size;
					byte *reply;
					if (task->run == &c_client::messages_send_step)
					{
						s_send_request *send = (s_send_request *)body;
						service = MESSAGE_SERVICE;
						method = 1;
						url = MESSAGE_PATH;
						body_size = send->attributes_size + send->user_count * 8 + 0x4e;
						reply = body + body_size;
						reply_size = send->user_count * 12 + 0x126;
					}
					else
					{
						s_post *post = (s_post *)body;
						service = post->service;
						method = post->method;
						url = post->url;
						body = post->data + post->info_size;
						body_size = post->body_size;
						reply_size = post->reply_size;
						reply = body + body_size;
					}
					result = web_request_init(service, method, url, reply, reply_size, 0, 0, body, body_size, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
					if (FAILED(result))
					{
finished:
						release_draft(task);
						task->request.result = result;
						task->state = TASK_FINISHED;
						return result;
					}
					else
					{
						task->request_open = 1;
						task->state = TASK_SENT;
sent:
						result = 0;
					}
				}
			}
			break;
		}
	case TASK_FINISHED:
		result = task->request.result;
		break;
	}
done:
	return result;
}

// Always 0. It is called before a message is sent, with the name of the public function and the receivers.
// @retail 0x3a987c
HRESULT c_client::messages_check_nothing(const char *name, long user, s_draft *draft, dword count, const s_user_id *users)
{
	return 0;
}

// Checks number, flags, context and size of a message from the server.
// @retail 0x3a9881
long c_client::messages_is_valid(s_message *message)
{
	if (message->number == 0 || (message->number & 0x80000000))
		return 0;
	if (message->flags & MESSAGE_ABOUT_TEAM)
	{
		if ((message->flags & MESSAGE_ABOUT_COMPETITION) || message->context == 0)
			return 0;
	}
	else if ((message->flags & MESSAGE_ABOUT_COMPETITION) && message->context == 0)
		return 0;
	message->flags &= ~MESSAGE_DETAILS_WANTED;
	switch (message->type)
	{
	case MESSAGE_TEAM_RECRUIT:
		if (!(message->flags & MESSAGE_ABOUT_TEAM))
			return 0;
		break;
	case MESSAGE_COMPETITION_REMINDER:
	case MESSAGE_COMPETITION_REQUEST:
		if (!(message->flags & MESSAGE_ABOUT_COMPETITION))
			return 0;
		break;
	}
	if (message->size != 0 && (message->size < 4 || message->size > 0x1000))
		return 0;
	return 1;
}

// Checks the attributes of a message from the server: places, sizes, types, and whether those are there that its flags and type
// ask for. Adds up the sizes of the files.
// @retail 0x3a98e8
long c_client::messages_are_details_valid(dword size, s_attributes *attributes, s_message *message, qword *total)
{
	long has_file = 0;
	long has_file_word = 0;
	long has_file_number = 0;
	long has_text = 0;
	long has_language = 0;
	long has_session = 0;
	long has_81_of_7 = 0;
	if (size < message->size)
		return 0;
	if (size > message->size)
		size = message->size;
	dword left = size - 4;
	if (left < attributes->count * sizeof(s_attribute))
		return 0;
	if (attributes->used != message->size - 4 - attributes->count * sizeof(s_attribute))
		return 0;
	*total = 0;
	left -= attributes->count * sizeof(s_attribute);
	byte *data = (byte *)&attributes->items[attributes->count];
	for (word i = 0; i < attributes->count; i++)
	{
		s_attribute *attribute = &attributes->items[i].attribute;
		word key = attributes->items[i].key;
		if (!online_message_key_is_valid(message->type, key))
			return 0;
		dword length;
		switch ((byte)(key >> 8))
		{
		case ATTRIBUTE_NOTHING:
		case ATTRIBUTE_BYTE:
		case ATTRIBUTE_WORD:
			length = 0;
			break;
		case ATTRIBUTE_DWORD:
		case ATTRIBUTE_DWORD_11:
			length = 4;
			break;
		case ATTRIBUTE_TEXT:
		{
			if (attribute->offset + 2 > left)
				return 0;
			byte *text = data + attribute->offset;
			word text_length = *(word *)text;
			if (text_length == 0)
				return 0;
			if (text_length + attribute->offset + 2 > left)
				return 0;
			if (text[text_length + 1] != 0)
				return 0;
			length = 0;
			break;
		}
		case ATTRIBUTE_QWORD:
		case ATTRIBUTE_QWORD_7:
			length = 8;
			break;
		case ATTRIBUTE_BLOB:
		{
			if (attribute->offset + 2 > left)
				return 0;
			byte *blob = data + attribute->offset;
			if (*(word *)blob == 0)
				return 0;
			length = *(word *)blob + 2;
			break;
		}
		case ATTRIBUTE_FILE:
		{
			if (attribute->offset + 0xc > left)
				return 0;
			s_attached_file *info = (s_attached_file *)(data + attribute->offset);
			if (info->size == 0)
				return 0;
			if (info->name_length <= 1)
				return 0;
			if (info->name_length + attribute->offset + 0xc > left)
				return 0;
			const char *name = info->name;
			dword j;
			for (j = 0; j < info->name_length - 1; j++)
				if (name[j] == 0)
					break;
			if (j != info->name_length - 1)
				return 0;
			if (name[j] != 0)
				return 0;
			if (key == KEY_FILE && (info->flags & FILE_IS_PATH))
				return 0;
			*total += info->size;
			length = 0;
			break;
		}
		case ATTRIBUTE_BOOL:
			if (*(byte *)&attribute->offset > 1)
				return 0;
			length = 0;
			break;
		default:
			return 0;
		}
		if (length > 0 && attribute->offset + length > left)
			return 0;
		if (attribute->id == ID_FILE)
		{
			if (attribute->type != ATTRIBUTE_FILE || has_file)
				return 0;
			has_file = 1;
		}
		else if (attribute->id == ID_FILE_WORD)
		{
			if (attribute->type != ATTRIBUTE_WORD || has_file_word)
				return 0;
			has_file_word = 1;
		}
		else if (attribute->id == ID_FILE_NUMBER)
		{
			if (attribute->type != ATTRIBUTE_DWORD || has_file_number)
				return 0;
			has_file_number = 1;
			if (*(dword *)(data + attribute->offset) == 0)
				return 0;
		}
		else if (attribute->id == ID_TEXT)
		{
			if (attribute->type != ATTRIBUTE_TEXT || has_text)
				return 0;
			has_text = 1;
		}
		else if (attribute->id == ID_LANGUAGE)
		{
			if (attribute->type != ATTRIBUTE_DWORD || has_language)
				return 0;
			has_language = 1;
		}
		if (message->type == MESSAGE_GAME_INVITE && attribute->id == ID_FIRST_OF_TYPE)
		{
			if (attribute->type != ATTRIBUTE_QWORD || has_session)
				return 0;
			has_session = 1;
		}
		if (message->type == MESSAGE_TYPE_7 && attribute->id == ID_FIRST_OF_TYPE)
		{
			if (attribute->type != ATTRIBUTE_DWORD_11 || has_81_of_7)
				return 0;
			has_81_of_7 = 1;
		}
	}
	if (message->flags & MESSAGE_HAS_FILE)
	{
		if (!has_file || !has_file_word || !has_file_number)
			return 0;
	}
	else if (has_file || has_file_word || has_file_number)
		return 0;
	if (message->flags & MESSAGE_HAS_TEXT)
	{
		if (!has_text || !has_language)
			return 0;
	}
	else if (has_text || has_language)
		return 0;
	switch (message->type)
	{
	case MESSAGE_GAME_INVITE:
		if (!has_session)
			return 0;
		break;
	case MESSAGE_TYPE_7:
		if (!has_81_of_7)
			return 0;
		break;
	}
	return 1;
}

// Tells the listeners that a message is gone.
// @retail 0x3a9c60
void c_client::messages_tell_removed(long user, s_message *message)
{
	for (dword i = 0; i < MOST_LISTENERS; i++)
	{
		message_listener on_message = message_listeners[i].on_message;
		if (on_message != 0 && (message_listeners[i].user == -1 || message_listeners[i].user == user))
			(this->*on_message)(message_listeners[i].object, user, 1, message);
	}
}

// Takes over the flags of a message whose details have come. The listeners are told if one of them has waited or if the library
// asked by itself.
// @retail 0x3a9c9f
void c_client::messages_details_arrived(long user, s_message *message, s_message_task *task)
{
	s_message_list *list = states[user].messages;
	s_message *entry = list->messages;
	word i;
	for (i = 0; i < list->count; entry++, i++)
	{
		if (entry->number == message->number)
		{
			entry->flags = message->flags;
			break;
		}
	}
	if (i < list->count)
	{
		long tell = (long)task->internal;
		if (entry->flags & MESSAGE_DETAILS_WANTED)
		{
			entry->flags &= ~MESSAGE_DETAILS_WANTED;
			list->details_count--;
			tell = 1;
		}
		if (tell)
		{
			for (dword j = 0; j < MOST_LISTENERS; j++)
				if ((message_listeners[j].user == -1 || message_listeners[j].user == user) && message_listeners[j].on_details != 0)
					(this->*message_listeners[j].on_details)(message_listeners[j].object, user, entry, task);
			events.events_add_notice(user, entry);
		}
	}
}

// The user has another place at the console now.
// @retail 0x3a9d57
void c_client::message_task_set_user(s_message_task *task, long old_user, long user)
{
	task->user = user;
}

// @retail 0x3a9d65
HRESULT __stdcall XOnlineMessageDetailsGetResultsProperty(void *task, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	return g_online_client->messages_get_attribute(task, key, size, value, value_size, value_flags);
}

// @retail 0x3a9d74
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemory(void *task, word key, void *buffer, dword size, dword event, dword out)
{
	return g_online_client->messages_download_file(task, key, buffer, size, event, out);
}

// @retail 0x3a9d83
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemoryGetResults(dword task, dword data, dword size, dword total)
{
	return g_online_client->messages_download_get_result(task, data, size, total);
}

// @retail 0x3a9d8e
HRESULT __stdcall XOnlineMessageCreate(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out)
{
	return g_online_client->messages_draft_new(type, limit, capacity, context, flags, minutes, out);
}

// @retail 0x3a9db8
HRESULT __stdcall XOnlineMessageDestroy(s_draft *draft)
{
	return g_online_client->messages_draft_free(draft);
}

// @retail 0x3a9dc3
HRESULT __stdcall XOnlineMessageSetProperty(s_draft *draft, word key, dword size, const void *value, dword flags)
{
	return g_online_client->messages_draft_set(draft, key, size, value, flags);
}

// Frees the list of a user with all of its tasks.
// @retail 0x3a9dd2
void c_client::messages_free_list(long user, s_message_list_head *list)
{
	if (list->task != 0)
	{
		task_close(list->task);
		list->task = 0;
	}
	while (list->waiting != 0)
	{
		s_message_task *task = list->waiting;
		list->waiting = task->next;
		task->next = 0;
		message_task_close(task);
	}
	if (list->handle != 0)
	{
		function_3cf955(user, list->handle);
		list->handle = 0;
	}
	memory_free(list, 0x8092);
}

// The same as message_task_close, for requests that carry a message.
// @retail 0x3a9e2f
void c_client::message_task_close_carrier(s_message_task *task)
{
	message_task_close(task);
}

// The same as messages_send_step, for requests that carry a message.
// @retail 0x3a9e34
HRESULT c_client::message_task_step_carrier(s_message_task *task)
{
	return messages_send_step(task);
}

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

// Waits for a message with its attributes, checks them and passes them on.
// @retail 0x3a9f0c
HRESULT c_client::messages_details_step(s_message_task *task)
{
	HRESULT result;
	s_message_reply *data;
	dword size;
	dword status;
	qword end, start;
	switch (task->state)
	{
	case TASK_SENT:
		{
			result = task_continue(&task->request);
			if (result == 0)
				goto done;
			if (FAILED(result))
				goto finished;
			result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			if (FAILED(result))
				goto finished;
			s_message_reply *reply;
			if (data == 0 || status != HTTP_OK || size < 0x58)
			{
				result = ONLINE_BAD_REPLY;
				goto finished;
			}
			reply = data;
			if (reply->type != REPLY_DETAILS)
			{
				result = ONLINE_BAD_REPLY;
				goto finished;
			}
			result = reply->result;
			if (FAILED(result))
				goto finished;
			s_message *message = &reply->message;
			if (!messages_is_valid(message))
			{
				result = ONLINE_BAD_REPLY;
				goto finished;
			}
			if (reply->message.size > 0)
			{
				if (!messages_are_details_valid(size - 0x58, &reply->attributes, message, &task->total_size))
				{
					result = ONLINE_BAD_REPLY;
					goto finished;
				}
			}
			else
				task->total_size = 0;
			messages_details_arrived(task->user, message, task);
			result = TASK_DONE;
			break;
		}
	case TASK_FINISHED:
		result = task->request.result;
		goto done;
	default:
		goto done;
	}
finished:
	task->request.result = result;
	task->state = TASK_FINISHED;
done:
	return result;
}

// Puts a new message in front of the list, which holds 125; of a message that is known already only the flags are taken. True
// if a listener wants the details.
// @retail 0x3aa003
long c_client::messages_add(long user, s_message *message)
{
	long details_wanted = 0;
	qword now;
	long listed;
	function_3303f3(&now);
	if (online_message_is_over(message, &now))
		return 0;
	s_message_list *list = states[user].messages;
	s_message *first = list->messages;
	s_message *entry = first;
	word left = list->count;
	while (left > 0)
	{
		left--;
		if (online_message_is_over(entry, &now))
		{
			if (messages_is_for_us(entry, &listed))
				messages_tell_removed(user, entry);
			memcpy(entry, entry + 1, left * sizeof(s_message));
			list->count--;
		}
		else
		{
			if (entry->number == message->number)
			{
				entry->flags = message->flags;
				return 0;
			}
			entry++;
		}
	}
	if (list->count == MOST_MESSAGES)
	{
		list->count = 124;
		if (messages_is_for_us(&list->messages[124], &listed))
			messages_tell_removed(user, &list->messages[124]);
	}
	memmove(first + 1, first, list->count * sizeof(s_message));
	*first = *message;
	list->count++;
	if (messages_is_for_us(first, &listed))
	{
		for (dword i = 0; i < MOST_LISTENERS; i++)
		{
			message_listener on_message = message_listeners[i].on_message;
			if (on_message != 0 && (message_listeners[i].user == -1 || message_listeners[i].user == user))
			{
				void *object = message_listeners[i].object;
				if ((this->*on_message)(object, user, 0, first))
					details_wanted = 1;
			}
		}
		teams_message_arrived(user, first);
		if (!details_wanted)
			events.events_add_notice(user, first);
	}
	return details_wanted;
}
#pragma pack(pop)
