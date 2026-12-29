// Online library: listing, deleting and sending messages, and keeping the lists up to date. Begin with messages_step, which the logon
// calls again and again: it learns of new and removed messages and starts the requests of the library itself, one at a time.
// Their runs are messages_list_step (the whole list), messages_fetch_step (one new message) and messages_details_step (attributes, in
// message_list.cpp). What the title asks for goes through messages_enumerate, messages_delete, messages_send and messages_details; the
// public functions stand behind these. message_task_new_carrier is for message_requests.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "message_small.cpp"
#include "layout_checks.h"

#define k_block_sender                 1          // in s_message_request.set of a deletion
#define k_most_new                     4          // new messages that are fetched one by one; if there are more, the list is read
#define k_news_with_numbers            3          // an s_message_news has the numbers of so many; if there are more, the list is read

// room for the replies
#define k_list_reply_room              (k_list_reply_head + k_most_messages * sizeof(s_message) + k_answer_room)
#define k_one_reply_room               (k_one_reply_head + k_most_details + k_answer_room)
#define k_details_reply_room           (k_one_reply_head + k_answer_room)   // and the attributes

#pragma pack(push, 1)
struct s_list_reply               // all messages of a user
{
	dword type;
	byte unknown_04[0x20 - 4];
	HRESULT result;               // 0x20
	word count;                   // 0x24
	s_message messages[1];        // 0x26
};
CHECK_SIZE(s_list_reply, 0x5a);
#pragma pack(pop)

#pragma pack(push, 4)
struct s_guid { dword a; word b; word c; byte d[8]; };
CHECK_SIZE(s_guid, 0x10);
#pragma pack(pop)

// Lets a task whose request is through go on with the details of a message: it becomes one of messages_details_step. `size` is that of the
// attributes. The new request takes the place of the old one; an error if it cannot be started.
__forceinline HRESULT go_on_with_details(c_client *client, s_message_task *task, long number, word size)
{
	client->web_request_shut_down(&task->request);
	memset(&task->request, 0, sizeof(task->request));
	task->request_open = 0;
	task->run = &c_client::messages_details_step;
	s_message_request *body = &task->body;
	body->type = k_request_details;
	body->size = k_details_request - k_message_head;
	body->sequence = client->sequence++;
	client->network_poll_logon(body->address, 0);
	body->user_id = client->players[task->user].user_id;
	body->number = number;
	body->set = 0;
	body->clear = 0;
	void *const &answer = body->reply;     // a reference only for the compiler
	return client->web_request_init(k_service_messages, k_message_method_details, k_message_path, (byte *)answer, size + k_details_reply_room, 0, 0, (const byte *)body, k_details_request, k_request_timeout, task->event, &task->request, 0, 0);
}

// Gives each file of a message its name on the server, with the sender and a random number, and adds up the sizes in `*total`. For a
// folder that is 0: its size is known when it is stored (messages_send_step).
// @retail 0x3aa1a9
void c_client::messages_draft_name_files(s_draft *draft, s_user_id user, qword *total)
{
	*total = 0;
	if (draft->upload_count > 0)
	{
		s_guid guid;
		network_random_bytes(&guid, sizeof(guid));
		s_message_file *file = draft->uploads;
		for (word i = 0; i < draft->upload_count; file++, i++)
		{
			s_message_attribute *attribute = &draft->attributes.items[file->attribute].attribute;
			s_named_file *stored = (s_named_file *)(draft->data + attribute->offset);
			online_print(stored->name, k_file_name_size, "//msg.%02x/u:%016I64x/%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x_%02x",
				(byte)(user.flags >> 8), user.id, guid.a, guid.b, guid.c, guid.d[0], guid.d[1], guid.d[2], guid.d[3],
				guid.d[4], guid.d[5], guid.d[6], guid.d[7], attribute->id);
			*total += stored->size;
		}
	}
}

// Copies the messages that the title may see. `out` must have room for 125 (k_most_messages), and the rest of it is cleared; `*count`
// becomes the number of messages. Those whose life has ended leave the list. 0, or the success code k_messages_incomplete if the list
// has not come from the server yet.
// @retail 0x3aa282
HRESULT c_client::messages_enumerate(long user, s_message_summary *out, dword *count)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = 0;
	dword written = 0;
	qword now;
	long listed;
	if (players[user].flags & k_player_messages_loading)
		result = k_messages_incomplete;
	get_system_time_3303f3(&now);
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
			memcpy(message, message + 1, left * sizeof(s_message));   // the two overlap, as in the original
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
	memset(next, 0, (k_most_messages - written) * sizeof(s_message_summary));
	*count = written;
	return result;
}

// Deletes a message here and on the server, and blocks its sender if asked. If another request of the user runs this one waits for it. The
// message leaves the list at once; if the server refuses, or if a request that had to wait cannot be started, the list is read again.
// k_messages_not_found if the title sees no message with this number, else an error if there is no memory or the request cannot be started
// now; the message stays then.
// @retail 0x3aa39b
HRESULT c_client::messages_delete(long user, long number, long block)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = k_messages_not_found;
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
				result = message_task_new_request(0, k_request_delete, k_delete_request, k_answer_room, user, &c_client::messages_delete_step, logon->event, &task, (s_message_head **)&body, (void **)&reply);
				if (SUCCEEDED(result))
				{
					body->user_id = players[user].user_id;
					body->number = number;
					body->set = 0;
					if (block && message->sender != 0)
						body->set |= k_block_sender;
					if (players[user].messages->task == 0)
					{
						result = web_request_init(k_service_messages, k_message_method_other, k_message_path, reply, k_answer_room, 0, 0, (const byte *)body, k_delete_request, k_request_timeout, task->event, &task->request, 0, 0);
						if (FAILED(result))
							goto done;
						task->request_open = 1;
						task->state = k_task_sent;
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

// Sends a message to one or more users. If it has files the last one is stored first, and messages_send_step goes on from there. An
// error if there is no memory or if the first step cannot be started. The message must stay until the task is closed.
// @retail 0x3aa54d
HRESULT c_client::messages_send(long user, s_draft *draft, dword count, const s_user_id *to, void *event, s_message_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result;
	s_message_task *task = 0;
	s_send_request *body;
	byte *reply;
	word header, attributes_size;
	*out = 0;
	if (draft->attributes.count > 0)
	{
		header = draft->attributes.count * sizeof(s_message_attribute) + k_attributes_head;
		attributes_size = header + draft->attributes.used;
	}
	else
	{
		header = 0;
		attributes_size = 0;
	}
	dword body_size = attributes_size + count * sizeof(qword) + k_send_request_head;
	dword reply_size = count * k_send_reply_entry + k_send_reply_head + k_answer_room;
	result = message_task_new_request(0, k_request_send, body_size, reply_size, user, &c_client::messages_send_step, event, &task, (s_message_head **)&body, (void **)&reply);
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
				result = storage_upload_folder_start(k_file_of_message, user, name, time, file->path, 0, event, &file->task);
			else
				result = storage_upload_memory_start(k_file_of_message, user, name, time, file->data, info->size, 0, event, &file->task);
			if (FAILED(result))
				goto done;
			task->state = k_task_uploading;
		}
		else
		{
			result = web_request_init(k_service_messages, k_message_method_send, k_message_path, reply, reply_size, 0, 0, (const byte *)body, body_size, k_request_timeout, task->event, &task->request, 0, 0);
			if (FAILED(result))
				goto done;
			task->request_open = 1;
			task->state = k_task_sent;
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

// Makes a task for a request to any service that may carry a message. The address is kept, since the files are stored first;
// message_task_send starts it. `info` points at `info_size` bytes for the caller, `body` at the request that the caller fills in.
// E_OUTOFMEMORY without memory.
// @retail 0x3aa83a
HRESULT c_client::message_task_new_carrier(dword service, dword method, const char *url, dword info_size, dword body_size, dword reply_size, long user, s_draft *draft, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **out, void **info, void **body)
{
	qword total = 0;
	s_draft *carried;                // the same as draft, a second name only for the compiler
	if (draft != 0)
		carried = draft;
	s_message_task *task;
	s_post *post;
	void *reply;
	HRESULT result = message_task_new(0, info_size + sizeof(s_post) - sizeof(post->data), body_size, reply_size, user, run, cleanup, event, &task, (void **)&post, body, &reply);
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

// Asks for a message with its attributes, which have `size` bytes; the server can change its flags at the same time. `internal` is
// k_of_library, or 0 if the title asks. An error if there is no memory or if the request cannot be started; `*out` is 0 then.
// @retail 0x3aa93a
HRESULT c_client::messages_details_start(void *internal, long user, long number, word size, dword set, dword clear, void *event, s_message_task **out)
{
	*out = 0;
	s_message_task *task = 0;
	s_message_request *body;
	byte *reply;
	dword reply_size = size + k_details_reply_room;
	HRESULT result = message_task_new_request(internal, k_request_details, k_details_request, reply_size, user, &c_client::messages_details_step, event, &task, (s_message_head **)&body, (void **)&reply);
	if (SUCCEEDED(result))
	{
		body->user_id = players[user].user_id;
		body->number = number;
		body->set = set;
		body->clear = clear;
		result = web_request_init(k_service_messages, k_message_method_details, k_message_path, reply, reply_size, 0, 0, (const byte *)body, k_details_request, k_request_timeout, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = k_task_sent;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		message_task_close(task);
	return result;
}

// Waits for the list of messages and compares it with the old one: tells the listeners what is new and what is gone. Then goes
// on with the details of the first message that a listener wants: the task becomes one of messages_details_step. The others that are
// wanted are marked for messages_step.
// 0 while it works, then k_online_done or an error at each call: k_online_bad_reply if the answer is missing or wrong, or the error of the
// request or of the server. After an error in the first request the old list stays.
// @retail 0x3aaa12
HRESULT c_client::messages_list_step(s_message_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_task_sent:
		result = task_continue(&task->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			s_list_reply *data;
			dword size;
			qword received, total;
			dword status;
			result = web_request_get_results(&task->request, (byte **)&data, &size, &received, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				s_list_reply *reply;
				if (data != 0 && status == k_http_ok && size >= k_list_reply_head && (reply = data)->type == k_reply_list)
				{
					result = reply->result;
					if (SUCCEEDED(result))
					{
						long known[k_most_messages], is_new[k_most_messages];   // by place in the old list, and in the reply
						qword now;
						long listed;
						word *count = &reply->count;     // as in the original it is not compared with k_most_messages, the size of the two lists
						if (size < *count * sizeof(s_message) + k_list_reply_head)
							goto bad;
						memset(known, 0, sizeof(known));
						memset(is_new, 0, sizeof(is_new));
						get_system_time_3303f3(&now);
						s_message_list *list = players[task->user].messages;
						s_message *messages = reply->messages;
						s_message *message = messages;
						s_message *entry;
						word i, j;

						// which messages of the reply are new, and which of the old list are still there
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
									for (dword k = 0; k < list->new_count; k++)   // need not be fetched alone any more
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

						// the ones that are gone
						entry = list->messages;
						for (i = 0; i < list->count; entry++, i++)
						{
							if (!known[i])
							{
								if (entry->flags & k_message_details_wanted)
								{
									entry->flags &= ~k_message_details_wanted;
									list->details_count--;
								}
								if (messages_is_for_us(entry, &listed))
									messages_tell_removed(task->user, entry);
							}
						}

						// the list is made anew from the reply; each new message is shown to the listeners
						long wanted = 0;   // number of the message whose details this task will fetch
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
									for (dword k = 0; k < k_most_listeners; k++)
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
												else if (wanted != entry->number && !(entry->flags & k_message_details_wanted))
												{
													entry->flags |= k_message_details_wanted;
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
								if (list->count >= k_most_messages)
									break;
							}
						}
						if (wanted != 0)
						{
							result = go_on_with_details(this, task, wanted, wanted_size);
							if (SUCCEEDED(result))
							{
								task->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = k_online_done;
					}
				}
				else
bad:
					result = k_online_bad_reply;
			}
		}
		task->request.result = result;
		task->state = k_task_finished;
		break;
	case k_task_finished:
		result = task->request.result;
		break;
	}
	return result;
}

// Waits for one new message and puts it into the list; messages_add says what happens to one that is over or there already. Goes on with its
// details if a listener wants them. The results are those of messages_list_step.
// @retail 0x3aae77
HRESULT c_client::messages_fetch_step(s_message_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_task_sent:
		result = task_continue(&task->request);
		if (result == 0)
			break;
		if (SUCCEEDED(result))
		{
			s_message_reply *data;
			dword size;
			qword received, total;
			dword status;
			result = web_request_get_results(&task->request, (byte **)&data, &size, &received, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				s_message_reply *reply;
				if (data != 0 && status == k_http_ok && size >= k_one_reply_head && (reply = data)->type == k_reply_one)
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
							result = go_on_with_details(this, task, number, message_size);
							if (SUCCEEDED(result))
							{
								task->request_open = 1;
								result = 0;
								break;
							}
						}
						else
							result = k_online_done;
					}
				}
				else
bad:
					result = k_online_bad_reply;
			}
		}
		task->request.result = result;
		task->state = k_task_finished;
		break;
	case k_task_finished:
		result = task->request.result;
		break;
	}
	return result;
}

// True if the task fetches the message with this number and has not gone on to its details. `user` is not used.
// @retail 0x3ab026
long c_client::messages_is_fetching(s_message_task *task, long user, long number)
{
	if (task->run != &c_client::messages_fetch_step)
		return 0;
	return task->body.number == number;
}

// Public entry: copies the messages of a user. `out` must have room for 125.
// @retail 0x3ab04a
HRESULT __stdcall XOnlineMessageEnumerate(long user, s_message_summary *out, dword *count)
{
	return g_online_client->messages_enumerate(user, out, count);
}

// Public entry: deletes a message, and blocks its sender, if it has one, when `block` is set.
// @retail 0x3ab055
HRESULT __stdcall XOnlineMessageDelete(long user, long number, long block)
{
	return g_online_client->messages_delete(user, number, block);
}

// Public entry: sends a message to one or more users. It must stay until the task is closed.
// @retail 0x3ab060
HRESULT __stdcall XOnlineMessageSend(long user, s_draft *draft, dword count, const s_user_id *users, void *event, s_message_task **out)
{
	return g_online_client->messages_send(user, draft, count, users, event, out);
}

// Asks for the attributes of a message in the list; flags to set and to clear are sent along and changed here too.
// k_messages_not_found if there is no such message or the title may not see it, k_messages_no_details if it has no attributes, else what
// messages_details_start returns.
// @retail 0x3ab06f
HRESULT c_client::messages_details(long user, long number, dword set, dword clear, void *event, s_message_task **out)
{
	if (this == 0)
		return k_online_not_started;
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
				return k_messages_no_details;
			HRESULT result = messages_details_start(0, user, message->number, message->size, set, clear, event, out);
			if (SUCCEEDED(result))
				message->flags = (message->flags | set) & ~clear;
			return result;
		}
	}
	return k_messages_not_found;
}

// Asks for all messages of a user. An error if there is no memory or if the request cannot be started; `*out` is 0 then.
// @retail 0x3ab112
HRESULT c_client::messages_list_start(long user, void *event, s_message_task **out)
{
	*out = 0;
	s_message_task *task = 0;
	s_message_request *body;
	byte *reply;
	HRESULT result = message_task_new_request(k_of_library, k_request_list, k_details_request, k_list_reply_room, user, &c_client::messages_list_step, event, &task, (s_message_head **)&body, (void **)&reply);
	if (SUCCEEDED(result))
	{
		body->size = k_list_request - k_message_head;
		body->user_id = players[user].user_id;
		result = web_request_init(k_service_messages, k_message_method_other, k_message_path, reply, k_list_reply_room, 0, 0, (const byte *)body, k_list_request, k_request_timeout, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = k_task_sent;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		message_task_close(task);
	return result;
}

// Asks for one new message. The task has room for the request for its details, too. An error as from messages_list_start.
// @retail 0x3ab1d9
HRESULT c_client::messages_fetch_start(long user, long number, void *event, s_message_task **out)
{
	*out = 0;
	s_message_task *task = 0;
	s_message_request *body;
	byte *reply;
	HRESULT result = message_task_new_request(k_of_library, k_request_one, k_details_request, k_one_reply_room, user, &c_client::messages_fetch_step, event, &task, (s_message_head **)&body, (void **)&reply);
	if (SUCCEEDED(result))
	{
		body->size = k_one_request - k_message_head;
		body->user_id = players[user].user_id;
		body->number = number;
		result = web_request_init(k_service_messages, k_message_method_other, k_message_path, reply, k_one_reply_room, 0, 0, (const byte *)body, k_one_request, k_request_timeout, task->event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = k_task_sent;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		message_task_close(task);
	return result;
}

// Public entry: asks for the attributes of a message; `set` and `clear` are flags of the message to change.
// @retail 0x3ab2a6
HRESULT __stdcall XOnlineMessageDetails(long user, long number, dword set, dword clear, void *event, s_message_task **out)
{
	return g_online_client->messages_details(user, number, set, clear, event, out);
}

// Keeps the lists of messages up to date; called again and again while the logon lasts. For each user it goes on with the request under way
// and, when that has ended, with the next deletion that waits; then it takes over what the server's counters say about new and removed
// messages. If no request of any user runs after that, it starts one: the whole list, the details of a message, or one new message, in this
// order. Whenever the counters and the list do not fit together the whole list is read again (k_player_read_messages).
// Nobody hears of an error: a request that cannot be started or that fails is dropped, and the list counts as complete then, too. Only after
// a deletion that fails the list is read again. Without the service for messages in the logon all lists count as complete.
// @retail 0x3ab2b5
void c_client::messages_step(s_logon_task *logon_task)
{
	long silent = 0;                  // nobody listens: new messages become notices, and the lists are not read
	long any = 0;                     // there is a list
	long busy = 0;                    // a request of some user is under way
	dword i, j, k;
	word index;
	if (notices_without_lists)
	{
		for (i = 0; i < k_most_listeners; i++)
			if (message_listeners[i].on_message != 0)
				break;
		if (i >= k_most_listeners)
			silent = 1;
	}
	for (i = 0; i < 4; i++)
	{
		s_message_list *list = players[i].messages;
		if (list != 0)
		{
			any = 1;

			// the request under way, then the deletions that wait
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
						void *const &answer = body + k_delete_request;     // a reference only for the compiler
						HRESULT result = web_request_init(k_service_messages, k_message_method_other, k_message_path, (byte *)answer, k_answer_room, 0, 0, body, k_delete_request, k_request_timeout, task->event, &task->request, 0, 0);
						if (FAILED(result))
						{
							message_task_close(task);
							players[i].flags |= k_player_read_messages;
						}
						else
						{
							task->request_open = 1;
							task->state = k_task_sent;
							list->task = task;
							busy = 1;
							break;
						}
					}
				}
				else
					busy = 1;
			}

			// what the counters say
			s_message_news added, removed;
			memset(&added, 0, sizeof(added));
			memset(&removed, 0, sizeof(removed));
			if (events.events_get_message_news(i, silent, &added, &removed))
			{
				if (added.count <= k_news_with_numbers && removed.count <= k_news_with_numbers)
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
						if (index >= count)          // not in the list: perhaps it is just being fetched
						{
							if (list->task != 0 && messages_is_fetching(list->task, i, removed.numbers[j]))
							{
								players[i].flags |= k_player_read_messages;
								added.count = 0;
								break;
							}
							for (k = 0; k < list->new_count; k++)
							{
								if (list->new_numbers[k] == removed.numbers[j])
								{
									players[i].flags |= k_player_read_messages;
									added.count = 0;
									break;
								}
							}
							if (index < list->new_count)     // as in the original: index is compared, not k
								break;
						}
					}
					if (added.count > 0)
					{
						const dword &total = list->new_count + added.count;     // a reference only for the compiler
						if (total <= k_most_new)
						{
							for (dword n = 0; n < added.count; n++)
							{
								for (k = 0; k < removed.count; k++)
								{
									if (removed.numbers[k] == added.numbers[n])
									{
										players[i].flags |= k_player_read_messages;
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
							players[i].flags |= k_player_read_messages;
					}
				}
				else
					players[i].flags |= k_player_read_messages;
			}
		}
	}

	// the next request
	if (any && !busy && !silent)
	{
		if (FAILED(service_get_info(k_service_messages, 0)))
		{
			for (i = 0; i < 4; i++)
			{
				if (players[i].messages != 0)
				{
					players[i].flags &= ~k_player_messages_loading;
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
					if (players[i].flags & k_player_read_messages)
					{
						players[i].flags &= ~k_player_read_messages;
						list->new_count = 0;
						if (messages_list_start(i, logon_task->event, &list->task) == 0)
							return;
					}
					if (list->details_count > 0)
					{
						s_message *message = list->messages;
						for (index = 0; index < list->count; message++, index++)
						{
							if (message->flags & k_message_details_wanted)
							{
								message->flags &= ~k_message_details_wanted;
								list->details_count--;
								if (messages_details_start(k_of_library, i, message->number, message->size, 0, 0, logon_task->event, &list->task) == 0)
									return;
							}
						}
					}
					if (players[i].flags & k_player_messages_loading)
					{
						players[i].flags &= ~k_player_messages_loading;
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
