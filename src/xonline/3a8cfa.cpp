// Online library: messages between users. Reading back an attribute of a message to send, the listeners told about new and
// removed messages, the send task (uploads the attached files first), the checks of a received message, the message list.
// @flags /O1 /Oi
#include "xonline_lib.h"
// @symbol _memmove 0x320890

#define ONLINE_WRONG_SIZE            0x80150001 // a buffer, a list or an answer is too small
#define ONLINE_NOT_STARTED           0x80150005 // there is no client
#define ONLINE_BAD_REPLY             0x8015000a // the server sent something else
#define ONLINE_WRONG_TYPE            0x8015000c // the attribute has another type
#define MESSAGES_NO_ATTRIBUTE        0x80155a03
#define ONLINE_DONE                    0x1500f0   // results of a task; 0 means that it goes on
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
#define SERVICE_MESSAGES              0x12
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
#define PLAYER_READ_MESSAGES           0x40       // flag of a user: the list has to be read from the server

#define WANTED_ALWAYS                1          // flags for messages_is_wanted
#define WANTED_BY_ANY_TITLE          4
#define WANTED_BY_LISTED_TITLES      0x20
#define TAG_MESSAGE_TASK             0x91       // tag of memory
#define CP_UTF8                      0xfde9

#pragma pack(push, 1)

struct s_send_reply
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	word count;                   // 0x24
	struct { qword id; HRESULT result; } users[1]; // 0x26
};

#pragma pack(pop)

#pragma pack(push, 4)

extern long g_online_messages_of_other_titles, g_online_messages_of_unknown_types;

// Reads back an attribute of a message to send. For a file it gives the bytes or, if it was named by a path, the path.
// @retail 0x3a8cfa
HRESULT c_client::messages_draft_get(s_draft *draft, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword file_flags = 0;
	word count = draft->attributes.count;
	s_message_attribute *attribute = &draft->attributes.items[0].attribute;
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
				s_message_file *file = draft->uploads;
				for (word j = 0; j < draft->upload_count; file++, j++)
				{
					if (file->attribute == i)
					{
						s_named_file *stored = (s_named_file *)(draft->data + attribute->offset);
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
	s_message_list *list = players[user].messages;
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
				s_message_list *list = players[j].messages;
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
		size = draft->attributes.count * sizeof(s_message_attribute) + 4;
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
		word header = draft->attributes.count * sizeof(s_message_attribute) + 4;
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
		s_message_file *file = &draft->uploads[draft->upload_count - 1];
		s_named_file *info = (s_named_file *)(draft->data + draft->attributes.items[file->attribute].attribute.offset);
		MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
		online_message_file_end(draft->minutes, (int64 *)&time);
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
	HRESULT result = web_request_get_results(&task->request, (byte **)data, size, 0, 0, &status, 0);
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
			s_message_file *file = &task->draft->uploads[task->draft->upload_count - 1];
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
			result = web_request_get_results(&task->request, (byte **)&data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == HTTP_OK && size >= 0x24 && *data == REPLY_DELETED)
				{
					result = data[8];
					if (SUCCEEDED(result))
						result = ONLINE_DONE;
				}
				else
					result = ONLINE_BAD_REPLY;
			}
		}
		task->request.result = result;
		task->state = TASK_FINISHED;
		if (FAILED(result))
			players[task->user].flags |= PLAYER_READ_MESSAGES;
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
		result = web_request_get_results(&task->request, (byte **)(byte **)&data, &size, &start, &end, &status, 0);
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
						result = ONLINE_DONE;
					goto finished;
				}
			}
		}
bad:
		result = ONLINE_BAD_REPLY;
		goto finished;
	case TASK_UPLOADING:
		{
			s_message_file *file = &task->draft->uploads[task->draft->upload_count - 1];
			result = task_continue(file->task);
			if (result != 0)
			{
				qword uploaded;
				s_message_attribute *attribute = &task->draft->attributes.items[file->attribute].attribute;
				s_named_file *info = (s_named_file *)(task->draft->data + attribute->offset);
				if (info->size == 0)
				{
					s_send_request *body;
					if (task->run != &c_client::messages_send_step)
						body = (s_send_request *)(task->post.data + task->post.info_size);
					else
						body = (s_send_request *)task->data;
					s_attributes *attributes = (s_attributes *)&body->users[body->user_count];
					info = (s_named_file *)((byte *)&attributes->items[attributes->count] + attribute->offset);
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
					info = (s_named_file *)(task->draft->data + task->draft->attributes.items[file->attribute].attribute.offset);
					MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
					online_message_file_end(task->draft->minutes, (int64 *)&time);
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
						service = SERVICE_MESSAGES;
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
	if (left < attributes->count * sizeof(s_message_attribute))
		return 0;
	if (attributes->used != message->size - 4 - attributes->count * sizeof(s_message_attribute))
		return 0;
	*total = 0;
	left -= attributes->count * sizeof(s_message_attribute);
	byte *data = (byte *)&attributes->items[attributes->count];
	for (word i = 0; i < attributes->count; i++)
	{
		s_message_attribute *attribute = &attributes->items[i].attribute;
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
			s_named_file *info = (s_named_file *)(data + attribute->offset);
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
	s_message_list *list = players[user].messages;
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
HRESULT __stdcall XOnlineMessageDetailsGetResultsProperty(s_message_task *task, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	return g_online_client->messages_get_attribute(task, key, size, value, value_size, value_flags);
}

// @retail 0x3a9d74
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemory(s_message_task *task, word key, void *buffer, dword size, void *event, s_file_task **out)
{
	return g_online_client->messages_download_file(task, key, buffer, size, event, out);
}

// @retail 0x3a9d83
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemoryGetResults(s_file_task *task, void **data, dword *size, dword *total)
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
void c_client::messages_free_list(long user, s_message_list *list)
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
	if (list->event_number != 0)
	{
		function_3cf955(user, list->event_number);
		list->event_number = 0;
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
HRESULT c_client::message_task_new_request(void *internal, dword type, dword body_size, dword reply_size, long user, message_task_step run, void *event, s_message_task **task, s_message_head **body, void **reply)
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
			result = web_request_get_results(&task->request, (byte **)(byte **)&data, &size, &start, &end, &status, 0);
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
			result = ONLINE_DONE;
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
	if (online_message_is_over(message, (const int64 *)&now))
		return 0;
	s_message_list *list = players[user].messages;
	s_message *first = list->messages;
	s_message *entry = first;
	word left = list->count;
	while (left > 0)
	{
		left--;
		if (online_message_is_over(entry, (const int64 *)&now))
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
