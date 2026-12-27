// Online library: messages between users. Listing, deleting and sending messages, reading their attributes, the tasks that read
// the whole list or one new message from the server, and the regular step that keeps the lists of all users up to date.
// @flags /O1 /Oi
#include "xonline_lib.h"
// @symbol _memmove 0x320890

#define ONLINE_NOT_STARTED           0x80150005 // there is no client
#define ONLINE_BAD_REPLY             0x8015000a // the server sent something else
#define MESSAGES_NOT_FOUND           0x80155a01
#define MESSAGES_INCOMPLETE          0x155a01   // a success: the list has not come from the server yet
#define MESSAGES_NO_DETAILS          0x80155a05 // the message has no attributes
#define ONLINE_DONE                    0x1500f0   // results of a task; 0 means that it goes on
#define E_OUTOFMEMORY                0x8007000e

#define MESSAGE_DETAILS_WANTED       0x200000   // set here: a listener waits for the attributes
#define MESSAGE_FOR_ANY_TITLE        0x800000   // wanted even if it comes from another title
#define WANTED_BY_ANY_TITLE          4          // flag for messages_is_wanted

#define TASK_UPLOADING               0          // states of a message task: the files go first
#define TASK_SENT                    1          // the request is under way
#define TASK_FINISHED                2          // the result stands in the request

// the server for messages
#define SERVICE_MESSAGES              0x12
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
#define PLAYER_READ_MESSAGES           0x40       // flag of a user: the list has to be read from the server
#define PLAYER_MESSAGES_LOADING        0x80       // flag of a user: it has not been read since the logon
#define TAG_MESSAGE_TASK             0x91       // tag of memory

#pragma pack(push, 1)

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

struct s_guid { dword a; word b; word c; byte d[8]; };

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

// Gives each file of a message its name on the server, with the sender and a random number, and adds up the sizes.
// @retail 0x3aa1a9
void c_client::messages_draft_name_files(s_draft *draft, s_user_id user, qword *total)
{
	*total = 0;
	if (draft->upload_count > 0)
	{
		s_guid guid;
		function_3cd0c0(&guid, sizeof(guid));
		s_message_file *file = draft->uploads;
		for (word i = 0; i < draft->upload_count; file++, i++)
		{
			s_message_attribute *attribute = &draft->attributes.items[file->attribute].attribute;
			s_named_file *stored = (s_named_file *)(draft->data + attribute->offset);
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
	if (players[user].flags & PLAYER_MESSAGES_LOADING)
		result = MESSAGES_INCOMPLETE;
	function_3303f3(&now);
	s_message *message = players[user].messages->messages;
	word left = players[user].messages->count;
	s_message_summary *next = out;
	while (left > 0)
	{
		left--;
		if (online_message_is_over(message, (const int64 *)&now))
		{
			if (messages_is_for_us(message, &listed))
				messages_tell_removed(user, message);
			memcpy(message, message + 1, left * sizeof(s_message));
			players[user].messages->count--;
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
	s_message *message = players[user].messages->messages;
	for (word i = 0; i < players[user].messages->count; message++, i++)
	{
		if (message->number == number)
		{
			long listed;
			if (messages_is_for_us(message, &listed))
			{
				s_message_request *body;
				byte *reply;
				result = message_task_new_request(0, REQUEST_DELETE, 0x30, 0x100, user, &c_client::messages_delete_step, logon->event, &task, (s_message_head **)&body, (void **)&reply);
				if (SUCCEEDED(result))
				{
					body->user_id = players[user].user_id;
					body->number = number;
					body->set = 0;
					if (block && message->sender != 0)
						body->set |= BLOCK_SENDER;
					if (players[user].messages->task == 0)
					{
						result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_OTHER, MESSAGE_PATH, reply, 0x100, 0, 0, (const byte *)body, 0x30, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
						if (FAILED(result))
							goto done;
						task->request_open = 1;
						task->state = TASK_SENT;
						players[user].messages->task = task;
					}
					else
					{
						task->next = players[user].messages->waiting;
						players[user].messages->waiting = task;
					}
					task = 0;
					messages_tell_removed(user, message);
					players[user].messages->count--;
					if (i < players[user].messages->count)
						memmove(message, message + 1, (players[user].messages->count - i) * sizeof(s_message));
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
	byte *reply;
	word header, attributes_size;
	*out = 0;
	if (draft->attributes.count > 0)
	{
		header = draft->attributes.count * sizeof(s_message_attribute) + 4;
		attributes_size = header + draft->attributes.used;
	}
	else
	{
		header = 0;
		attributes_size = 0;
	}
	dword body_size = attributes_size + count * 8 + 0x4e;
	dword reply_size = count * 12 + 0x126;
	result = message_task_new_request(0, REQUEST_SEND, body_size, reply_size, user, &c_client::messages_send_step, event, &task, (s_message_head **)((s_message_request **)&body), (void **)&reply);
	if (SUCCEEDED(result))
	{
		qword total;
		messages_draft_name_files(draft, *(s_user_id *)&online_users[user].id, &total);
		task->total_size = total + body_size;
		body->user_id = players[user].user_id;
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
			s_message_file *file = &draft->uploads[draft->upload_count - 1];
			s_named_file *info = (s_named_file *)(draft->data + draft->attributes.items[file->attribute].attribute.offset);
			MultiByteToWideChar(0, 0, info->name, -1, name, 0x100);
			online_message_file_end(draft->minutes, (int64 *)&time);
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
			result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_SEND, MESSAGE_PATH, reply, reply_size, 0, 0, (const byte *)body, body_size, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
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
			messages_draft_name_files(carried, *(s_user_id *)&online_users[task->user].id, &total);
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
	byte *reply;
	dword reply_size = size + 0x158;
	HRESULT result = message_task_new_request(internal, REQUEST_DETAILS, 0x34, reply_size, user, &c_client::messages_details_step, event, &task, (s_message_head **)&body, (void **)&reply);
	if (SUCCEEDED(result))
	{
		body->user_id = players[user].user_id;
		body->number = number;
		body->set = set;
		body->clear = clear;
		result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_DETAILS, MESSAGE_PATH, reply, reply_size, 0, 0, (const byte *)body, 0x34, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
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
			result = web_request_get_results(&task->request, (byte **)&data, &size, &start, &end, &status, 0);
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
						s_message_list *list = players[task->user].messages;
						s_message *messages = reply->messages;
						s_message *message = messages;
						s_message *entry;
						word i, j;
						for (i = 0; i < *count; message++, i++)
						{
							if (!messages_is_valid(message))
								goto bad;
							if (!online_message_is_over(message, (const int64 *)&now))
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
							if (!online_message_is_over(message, (const int64 *)&now))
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
							body->user_id = players[task->user].user_id;
							body->number = wanted;
							body->set = 0;
							body->clear = 0;
							void *const &answer = body->reply;     // a reference only for the compiler
							result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_DETAILS, MESSAGE_PATH, (byte *)answer, wanted_size + 0x158, 0, 0, (const byte *)body, 0x34, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
							if (SUCCEEDED(result))
							{
								task->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = ONLINE_DONE;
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
			result = web_request_get_results(&task->request, (byte **)&data, &size, &start, &end, &status, 0);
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
							body->user_id = players[task->user].user_id;
							body->number = number;
							body->set = 0;
							body->clear = 0;
							void *const &answer = body->reply;     // a reference only for the compiler
							result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_DETAILS, MESSAGE_PATH, (byte *)answer, message_size + 0x158, 0, 0, (const byte *)body, 0x34, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
							if (SUCCEEDED(result))
							{
								task->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = ONLINE_DONE;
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
	s_message *message = players[user].messages->messages;
	for (word i = 0; i < players[user].messages->count; message++, i++)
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
	byte *reply;
	HRESULT result = message_task_new_request((void *)1, REQUEST_LIST, 0x34, 0x1a8a, user, &c_client::messages_list_step, event, &task, (s_message_head **)&body, (void **)&reply);
	if (SUCCEEDED(result))
	{
		body->size = 8;
		body->user_id = players[user].user_id;
		result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_OTHER, MESSAGE_PATH, reply, 0x1a8a, 0, 0, (const byte *)body, 0x28, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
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
	byte *reply;
	HRESULT result = message_task_new_request((void *)1, REQUEST_ONE, 0x34, 0x1158, user, &c_client::messages_fetch_step, event, &task, (s_message_head **)&body, (void **)&reply);
	if (SUCCEEDED(result))
	{
		body->size = 12;
		body->user_id = players[user].user_id;
		body->number = number;
		result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_OTHER, MESSAGE_PATH, reply, 0x1158, 0, 0, (const byte *)body, 0x2c, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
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
		s_message_list *list = players[i].messages;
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
						HRESULT result = web_request_init(SERVICE_MESSAGES, MESSAGE_METHOD_OTHER, MESSAGE_PATH, (byte *)answer, 0x100, 0, 0, body, 0x30, REQUEST_TIMEOUT, task->event, &task->request, 0, 0);
						if (FAILED(result))
						{
							message_task_close(task);
							players[i].flags |= PLAYER_READ_MESSAGES;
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
			s_message_news added, removed;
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
								players[i].flags |= PLAYER_READ_MESSAGES;
								added.count = 0;
								break;
							}
							for (k = 0; k < list->new_count; k++)
							{
								if (list->new_numbers[k] == removed.numbers[j])
								{
									players[i].flags |= PLAYER_READ_MESSAGES;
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
										players[i].flags |= PLAYER_READ_MESSAGES;
										break;
									}
								}
								if (k < removed.count)
									break;
								const dword *const &number = &added.numbers[n];     // a reference only for the compiler
								list->new_numbers[list->new_count] = *number;
								list->new_count++;
							}
						}
						else
							players[i].flags |= PLAYER_READ_MESSAGES;
					}
				}
				else
					players[i].flags |= PLAYER_READ_MESSAGES;
			}
		}
	}
	if (any && !busy && !silent)
	{
		if (FAILED(service_get_info(SERVICE_MESSAGES, 0)))
		{
			for (i = 0; i < 4; i++)
			{
				if (players[i].messages != 0)
				{
					players[i].flags &= ~PLAYER_MESSAGES_LOADING;
					events.players[i].loading = 0;
				}
			}
		}
		else
		{
			for (i = 0; i < 4; i++)
			{
				s_message_list *list = players[i].messages;
				if (list != 0)
				{
					if (players[i].flags & PLAYER_READ_MESSAGES)
					{
						players[i].flags &= ~PLAYER_READ_MESSAGES;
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
					if (players[i].flags & PLAYER_MESSAGES_LOADING)
					{
						players[i].flags &= ~PLAYER_MESSAGES_LOADING;
						events.players[i].loading = 0;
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
