// Online library: listing, deleting and sending messages, and keeping the lists up to date. Begin with messages_step, which the logon
// calls again and again. It checks each player's pending request and can start one new fetch when the lists are idle.
// messages_list_step gets the list and messages_fetch_step one new message. For attributes see messages_details_step in message_list.cpp.
// For deletion see messages_delete_step in message_tasks.cpp. The public calls lead to messages_enumerate, messages_delete,
// messages_send and messages_details. message_task_new_carrier is for message_requests.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "message_small.cpp"
#include "layout_checks.h"
#include "guid.h"

#define k_block_sender                 1          // in s_message_request.set of a deletion

// room for the replies
#define k_list_reply_room              (k_list_reply_head + k_most_messages * sizeof(s_message) + k_answer_room)
#define k_one_reply_room               (k_one_reply_head + k_most_details + k_answer_room)
#define k_details_reply_room           (k_one_reply_head + k_answer_room)   // and the attributes

// Starts the web request of a `task` to the service for messages; `body` is the request, `reply` the buffer for its answer.
#define ASK_MESSAGE_SERVER(method, reply, reply_size, body, body_size) \
	web_request_init(k_service_messages, method, k_message_path, reply, reply_size, 0, 0, (const byte *)body, body_size, k_request_timeout, \
		task->event, &task->request, 0, 0)

#pragma pack(push, 1)
struct s_list_reply               // all messages of a user
{
	dword type;
	byte header_tail[k_message_head - sizeof(dword)];   // 0x4: the bytes between type and result. The client skips them.
	HRESULT result;               // 0x20
	word count;                   // 0x24
	s_message messages[1];        // 0x26
};
CHECK_SIZE(s_list_reply, 0x5a);
#pragma pack(pop)

// Lets a task whose request has ended fetch the details of a message, too: closes that request and starts a new one in the same memory;
// from now on messages_details_step is the run of the task. `size` is that of the attributes. An error if the request cannot be started; else
// the caller sets request_open.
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
	client->network_poll_logon(body->online_id, 0);
	body->user_id = client->players[task->user].user_id;
	body->number = number;
	body->set = 0;
	body->clear = 0;
	s_buffer answer = { k_details_reply_room, body->reply };     // and room for the attributes
	return client->ASK_MESSAGE_SERVER(k_message_method_details, answer.data, answer.size + size, body, k_details_request);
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
		XNetRandom(&guid, sizeof(guid));
		s_message_file *file = draft->uploads;
		for (word i = 0; i < draft->upload_count; file++, i++)
		{
			s_message_attribute *attribute = &draft->attributes.items[file->attribute].attribute;
			s_named_file *stored = (s_named_file *)(draft->data + attribute->offset);
			online_print(stored->name, k_file_name_size, "//msg.%02x/u:%016I64x/%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x_%02x",
				(byte)(user.flags >> 8), user.id, guid.data_1, guid.data_2, guid.data_3, guid.data_4[0], guid.data_4[1],
				guid.data_4[2], guid.data_4[3], guid.data_4[4], guid.data_4[5], guid.data_4[6], guid.data_4[7], attribute->id);
			*total += stored->size;
		}
	}
}

// Copies the messages that the title may see and removes expired messages from the list. `out` must have room for 125 messages
// (k_most_messages). Clears the unused entries and puts the number copied in `*count`. Returns k_online_not_started without a client.
// Otherwise returns the success code k_messages_incomplete while k_player_messages_loading is set, or 0 once it is clear.
// A return of 0 does not guarantee that the server supplied the list.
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
	GetSystemTimeAsFileTime(&now);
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
			memcpy(message, message + 1, left * sizeof(s_message));   // the two overlap, but the copy goes from front to back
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

// Deletes a message here and asks the server to delete it. Blocking requires a nonzero sender. If another request of the user runs,
// this one waits. The message leaves the list at once. A refusal or a failed start after waiting marks the list for another read.
// Returns k_messages_not_found if the title sees no message with this number, else an error if there is no memory or the request cannot be
// started now; the message stays then.
// @retail 0x3aa39b
HRESULT c_client::messages_delete(long user, long number, long block)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = k_messages_not_found;
	s_message_task *task = 0;
	// look for the message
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
				// the request
				result = message_task_new_request(0, k_request_delete, k_delete_request, k_answer_room, user, &c_client::messages_delete_step,
					logon->event, &task, (s_message_head **)&body, (void **)&reply);
				if (SUCCEEDED(result))
				{
					body->user_id = players[user].user_id;
					body->number = number;
					body->set = 0;
					if (block && message->sender != 0)
						body->set |= k_block_sender;
					// start it now, or let it wait for the one under way
					if (players[user].messages->task == 0)
					{
						result = ASK_MESSAGE_SERVER(k_message_method_other, reply, k_answer_room, body, k_delete_request);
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
					// take the message out of the list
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

// Sends a message to one or more users. If it has files the last one is stored first, and messages_send_step goes on from there. Returns an
// error if there is no memory or if the first step cannot be started. The message must stay until the task has finished or is closed.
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
		header = ATTRIBUTE_LIST_SIZE(draft->attributes.count);
		attributes_size = header + draft->attributes.used;
	}
	else
	{
		header = 0;
		attributes_size = 0;
	}
	// the request: its head, the receivers, the attributes
	dword body_size = attributes_size + count * sizeof(qword) + k_send_request_head;
	dword reply_size = count * k_send_reply_entry + k_send_reply_head + k_answer_room;
	result = message_task_new_request(0, k_request_send, body_size, reply_size, user, &c_client::messages_send_step, event, &task,
		(s_message_head **)&body, (void **)&reply);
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
		// the first step: stores the last file, or sends the message at once if there is none
		if (draft->upload_count > 0)
		{
			s_message_file *file = &draft->uploads[draft->upload_count - 1];
			s_named_file *info;
			START_UPLOAD(result, user, draft, file, info, 0, event);
			if (FAILED(result))
				goto done;
			task->state = k_task_uploading;
		}
		else
		{
			result = ASK_MESSAGE_SERVER(k_message_method_send, reply, reply_size, body, body_size);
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
done:               // A failed upload or send leaves the new task here to close.
	if (task != 0)
		message_task_close(task);
	return result;
}

// Makes a task for a request to any service that may carry a message. The address is kept, since the files are stored first;
// message_task_send starts it. `info` points at `info_size` bytes for the caller, `body` at the request that the caller fills in.
// Returns E_OUTOFMEMORY without memory.
// @retail 0x3aa83a
HRESULT c_client::message_task_new_carrier(dword service, dword method, const char *url, dword info_size, dword body_size, dword reply_size,
	long user, s_draft *draft, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **out, void **info, void **body)
{
	qword total = 0;
	s_draft *carried;                // the same as draft, a second name only for the compiler (docs/STEERED.md)
	if (draft != 0)
		carried = draft;
	s_message_task *task;
	s_post *post;
	void *reply;
	HRESULT result = message_task_new(0, info_size + sizeof(s_post) - sizeof(post->data), body_size, reply_size, user, run, cleanup, event,
		&task, (void **)&post, body, &reply);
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
// k_of_library, or 0 if the title asks. Returns an error if there is no memory or if the request cannot be started; `*out` is 0 then.
// @retail 0x3aa93a
HRESULT c_client::messages_details_start(long internal, long user, long number, word size, dword set, dword clear, void *event, s_message_task **out)
{
	*out = 0;
	s_message_task *task = 0;
	s_message_request *body;
	byte *reply;
	dword reply_size = size + k_details_reply_room;
	HRESULT result = message_task_new_request(internal, k_request_details, k_details_request, reply_size, user,
		&c_client::messages_details_step, event, &task, (s_message_head **)&body, (void **)&reply);
	if (SUCCEEDED(result))
	{
		body->user_id = players[user].user_id;
		body->number = number;
		body->set = set;
		body->clear = clear;
		result = ASK_MESSAGE_SERVER(k_message_method_details, reply, reply_size, body, k_details_request);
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

// Compares the messages of a reply with the list: `known` gets which entries of the list are in the reply, `is_new` which messages of the reply
// are not in the list; those whose life has ended count as neither. Returns 0 if a message of the reply is wrong, else 1.
__forceinline long compare_with_list(c_client *client, s_message_list *&list, s_message *&message, word *&count, const qword &now, long *known,
	long *is_new, s_message *&entry, word &i, word &j)
{
	for (i = 0; i < *count; message++, i++)
	{
		if (!client->messages_is_valid(message))
			return 0;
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
				for (dword k = 0; k < list->new_count; k++)   // need not be fetched alone anymore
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
	return 1;
}

// Tells the listeners about visible messages missing from the reply or present only as expired messages. Their details are
// not wanted anymore either.
__forceinline void tell_gone(c_client *client, s_message_task *&task, s_message_list *&list, const long *known, s_message *&entry, word &i, long &listed)
{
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
			if (client->messages_is_for_us(entry, &listed))
				client->messages_tell_removed(task->user, entry);
		}
	}
}

// Shows a new message to the listeners. If one of them wants its details, `wanted` gets its number and `wanted_size` their size; if there is a
// wanted message already, this one is only marked. If nobody wants the details the title gets its notice now.
__forceinline void show_new_message(c_client *client, s_message_task *task, s_message_list *list, s_message *entry, long &wanted, word &wanted_size)
{
	long nobody_wants_details = 1;
	for (dword k = 0; k < k_most_listeners; k++)
	{
		message_listener on_message = client->message_listeners[k].on_message;
		if (on_message != 0 && (client->message_listeners[k].user == k_all_users || client->message_listeners[k].user == task->user))
		{
			void *object = client->message_listeners[k].object;
			if ((client->*on_message)(object, task->user, k_message_has_come, entry))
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
				nobody_wants_details = 0;
			}
		}
	}
	client->teams_message_arrived(task->user, entry);
	if (nobody_wants_details)
		client->events.events_add_notice(task->user, entry);
}

// Waits for the list of messages and compares it with the old one: tells the listeners what is new and what is gone. Then goes
// on with the details of the first message that a listener wants: the task becomes one of messages_details_step. The others that are
// wanted are marked for messages_step.
// Returns 0 while it works, then k_online_done or an error at each call: k_online_bad_reply if the answer is missing or wrong, or the error of
// the request or of the server. After an error in the first request the old list stays.
// @retail 0x3aaa12
HRESULT c_client::messages_list_step(s_message_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_task_sent:
		// waits for the answer. The steps with it: check it, compare it with the old list, tell what is gone, make the new list, fetch details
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
						word *count = &reply->count;     // as in the original: only tested against the size of the answer, not against k_most_messages
						if (size < *count * sizeof(s_message) + k_list_reply_head)
						{
							result = k_online_bad_reply;
							goto finished;
						}
						memset(known, 0, sizeof(known));
						memset(is_new, 0, sizeof(is_new));
						GetSystemTimeAsFileTime(&now);
						s_message_list *list = players[task->user].messages;
						s_message *messages = reply->messages;
						s_message *message = messages;
						s_message *entry;
						word i, j;

						// which messages of the reply are new, and which of the old list are still there
						if (!compare_with_list(this, list, message, count, now, known, is_new, entry, i, j))
						{
							result = k_online_bad_reply;
							goto finished;
						}


						tell_gone(this, task, list, known, entry, i, listed);

						// the list is made from the reply; each new message that the title may see is shown to the listeners
						long wanted = 0;   // number of the message whose details this task will fetch
						list->count = 0;
						list->details_count = 0;
						memset(list->messages, 0, sizeof(list->messages));
						word wanted_size;
						message = messages;
						entry = list->messages;
						for (i = 0; i < *count; message++, i++)   // Skip expired messages and stop when the local list fills.
						{
							if (!online_message_is_over(message, (const int64 *)&now))
							{
								*entry = *message;
								if (is_new[i] && messages_is_for_us(entry, &listed))
									show_new_message(this, task, list, entry, wanted, wanted_size);
								entry++;
								list->count++;
								if (list->count >= k_most_messages)
									break;
							}
						}

						// the details of the first message that is wanted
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
					result = k_online_bad_reply;
			}
		}
finished:           // A failed reply check ends the task here without asking for details.
		task->request.result = result;
		task->state = k_task_finished;
		break;
	case k_task_finished:
		result = task->request.result;
		break;
	}
	return result;
}

// Waits for one new message and puts it into the list; messages_add says what happens to one whose life has ended or that is there already. Goes
// on with its details if a listener wants them. The results are those of messages_list_step.
// @retail 0x3aae77
HRESULT c_client::messages_fetch_step(s_message_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_task_sent:
		// wait for the answer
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
				// is it a whole answer of the right kind?
				if (data != 0 && status == k_http_ok && size >= k_one_reply_head && (reply = data)->type == k_reply_one)
				{
					result = reply->result;
					if (SUCCEEDED(result))
					{
						s_message *message = &reply->message;
						if (!messages_is_valid(message))
						{
							result = k_online_bad_reply;
							goto finished;
						}
						// the message goes into the list; perhaps a listener wants its details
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
					result = k_online_bad_reply;
			}
		}
finished:
		task->request.result = result;
		task->state = k_task_finished;
		break;
	case k_task_finished:
		result = task->request.result;
		break;
	}
	return result;
}

// Returns true if the task fetches the message with this number and has not gone on to its details. `user` is not used.
// @retail 0x3ab026
long c_client::messages_is_fetching(s_message_task *task, long user, long number)
{
	if (task->run != &c_client::messages_fetch_step)
		return 0;
	return task->body.number == number;
}

// Copies the messages of a user (public entry). `out` must have room for 125.
// @retail 0x3ab04a
extern "C" HRESULT __stdcall XOnlineMessageEnumerate(long user, s_message_summary *out, dword *count)
{
	return g_online_client->messages_enumerate(user, out, count);
}

// Deletes a message, and blocks its sender, if it has one, when `block` is set (public entry).
// @retail 0x3ab055
extern "C" HRESULT __stdcall XOnlineMessageDelete(long user, long number, long block)
{
	return g_online_client->messages_delete(user, number, block);
}

// Sends a message to one or more users (public entry). It must stay until the task has finished or is closed.
// @retail 0x3ab060
extern "C" HRESULT __stdcall XOnlineMessageSend(long user, s_draft *draft, dword count, const s_user_id *users, void *event, s_message_task **out)
{
	return g_online_client->messages_send(user, draft, count, users, event, out);
}

// Asks for the attributes of a message in the list. The flags sent along change here only if the request starts.
// Returns k_messages_not_found if there is no such message or the title may not see it, k_messages_no_details if it has no attributes, else what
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

// The body of the next two functions: makes the task, with room for a later request for details, sends `size_of_request` bytes, and frees
// the task if that fails. `set_number` fills in what only one of them asks for.
#define START_REQUEST(kind, step, size_of_request, reply_room, set_number) \
	*out = 0; \
	s_message_task *task = 0; \
	s_message_request *body; \
	byte *reply; \
	HRESULT result = message_task_new_request(k_of_library, kind, k_details_request, reply_room, user, step, event, &task, \
		(s_message_head **)&body, (void **)&reply); \
	if (SUCCEEDED(result)) \
	{ \
		body->size = size_of_request - k_message_head; \
		body->user_id = players[user].user_id; \
		set_number \
		result = ASK_MESSAGE_SERVER(k_message_method_other, reply, reply_room, body, size_of_request); \
		if (SUCCEEDED(result)) \
		{ \
			task->request_open = 1; \
			task->state = k_task_sent; \
			*out = task; \
			task = 0; \
		} \
	} \
	if (task != 0) \
		message_task_close(task); \
	return result;

// Asks for all messages of a user. Returns an error if there is no memory or if the request cannot be started; `*out` is 0 then.
// @retail 0x3ab112
HRESULT c_client::messages_list_start(long user, void *event, s_message_task **out)
{
	START_REQUEST(k_request_list, &c_client::messages_list_step, k_list_request, k_list_reply_room, ;)
}

// Asks for one new message. The task has room for the request for its details, too. Returns an error as from messages_list_start.
// @retail 0x3ab1d9
HRESULT c_client::messages_fetch_start(long user, long number, void *event, s_message_task **out)
{
	START_REQUEST(k_request_one, &c_client::messages_fetch_step, k_one_request, k_one_reply_room, body->number = number;)
}

// Asks for the attributes of a message; `set` and `clear` are flags of the message to change (public entry).
// @retail 0x3ab2a6
extern "C" HRESULT __stdcall XOnlineMessageDetails(long user, long number, dword set, dword clear, void *event, s_message_task **out)
{
	return g_online_client->messages_details(user, number, set, clear, event, out);
}

// Starts the user's next waiting message deletion and sets `busy` then. A failed start drops that request and marks the list for another read.
__forceinline void start_waiting_deletion(c_client *client, dword user, s_message_list *list, long &busy)
{
	while (list->waiting != 0)
	{
		s_message_task *task = list->waiting;
		list->waiting = task->next;
		byte *body = task->data;
		s_buffer answer = { k_answer_room, body + k_delete_request };
		HRESULT result = client->ASK_MESSAGE_SERVER(k_message_method_other, answer.data, answer.size, body, k_delete_request);
		if (FAILED(result))
		{
			client->message_task_close(task);
			client->players[user].flags |= k_player_read_messages;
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

// Takes the removed messages out of the list. If one of them is being fetched, or waits for that, the whole list is to be read again, and the
// new messages (`added`) do not count.
__forceinline void take_removed(c_client *client, const dword &user, s_message_list *&list, s_message_news &added, const s_message_news &removed,
	dword &j, dword &k, word &index)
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
				if (client->messages_is_for_us(message, &listed))
					client->messages_tell_removed(user, message);
				list->count--;
				if (index < list->count)
					memmove(message, message + 1, (list->count - index) * sizeof(s_message));
				break;
			}
		}
		if (index >= count)          // not in the list: perhaps it is just being fetched
		{
			if (list->task != 0 && client->messages_is_fetching(list->task, user, removed.numbers[j]))
			{
				client->players[user].flags |= k_player_read_messages;
				added.count = 0;
				break;
			}
			for (k = 0; k < list->new_count; k++)
			{
				if (list->new_numbers[k] == removed.numbers[j])
				{
					client->players[user].flags |= k_player_read_messages;
					added.count = 0;
					break;
				}
			}
			if (index < list->new_count)     // index is compared, not k: see messages_step
				break;
		}
	}
}

// Notes the new messages, to be fetched one by one. If they are too many for that, or one of them is removed already, the whole list is to be
// read again.
__forceinline void note_added(c_client *client, dword user, s_message_list *list, const s_message_news &added, const s_message_news &removed)
{
	dword k;
	const dword &total = list->new_count + added.count;     // a reference only for the compiler
	if (total <= k_most_new)
	{
		for (dword n = 0; n < added.count; n++)
		{
			for (k = 0; k < removed.count; k++)
			{
				if (removed.numbers[k] == added.numbers[n])
				{
					client->players[user].flags |= k_player_read_messages;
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
		client->players[user].flags |= k_player_read_messages;
}

// Tries each user in turn until one request starts. A list counts as complete once no request for the list or details remains to start,
// even if earlier attempts failed.
__forceinline void ask_for_next(c_client *client, s_logon_task *&logon_task, dword &i, word &index)
{
	if (FAILED(client->service_get_info(k_service_messages, 0)))      // there is no server to ask: all lists count as complete
	{
		for (i = 0; i < k_most_users; i++)
		{
			if (client->players[i].messages != 0)
			{
				client->players[i].flags &= ~k_player_messages_loading;
				client->events.players[i].loading = 0;
			}
		}
	}
	else
	{
		for (i = 0; i < k_most_users; i++)
		{
			s_message_list *list = client->players[i].messages;
			if (list != 0)
			{
				// the whole list
				if (client->players[i].flags & k_player_read_messages)
				{
					client->players[i].flags &= ~k_player_read_messages;
					list->new_count = 0;
					if (client->messages_list_start(i, logon_task->event, &list->task) == 0)
						return;
				}
				// the details that listeners want, until one request starts
				if (list->details_count > 0)
				{
					s_message *message = list->messages;
					for (index = 0; index < list->count; message++, index++)
					{
						if (message->flags & k_message_details_wanted)
						{
							message->flags &= ~k_message_details_wanted;
							list->details_count--;
							if (client->messages_details_start(k_of_library, i, message->number, message->size, 0, 0, logon_task->event, &list->task) == 0)
								return;
						}
					}
				}
				// neither is left to ask for: the list counts as complete
				if (client->players[i].flags & k_player_messages_loading)
				{
					client->players[i].flags &= ~k_player_messages_loading;
					client->events.players[i].loading = 0;
				}
				// the first new message
				if (list->new_count > 0)
				{
					long number = list->new_numbers[0];
					list->new_count--;
					if (list->new_count > 0)
						memmove(&list->new_numbers[0], &list->new_numbers[1], list->new_count * sizeof(long));
					if (client->messages_fetch_start(i, number, logon_task->event, &list->task) == 0)
						return;
				}
			}
		}
	}
}

// Keeps the lists of messages of all users up to date; called again and again while the logon lasts. For each user it goes on with the request
// under way. When that ends, it tries the waiting deletions of this user even if a request of another user runs.
//
// Then it looks at what the server's counters say about removed and new messages. It requests a fresh list (k_player_read_messages) if there
// are too many changes to handle one by one, if a removed message is being fetched or waits to be fetched (new_numbers), or if the same number is
// among both the new and the removed ones. As in the original a wrong index is compared after a removed message that is not in the list was looked
// for in new_numbers: if the list is shorter than new_count then, the other removed messages are passed over and stay in the list.
//
// If no request of any user runs after that, it looks for something else to ask for: from user to user, for the whole list of the user first,
// then for the details of messages, then for one new message. It starts at most one request in this search.
//
// Errors are not reported. A request that cannot be started or that fails is dropped. A failed deletion marks the list for another
// read. A list counts as complete (k_player_messages_loading is cleared) when neither the list nor details are left to ask for, whether they
// have come or not, and always if the logon gave no service for messages.
// @retail 0x3ab2b5
void c_client::messages_step(s_logon_task *logon_task)
{
	long notices_only = 0;            // there is no listener: new messages become notices, and the lists are not read. Stays 0, because
	                                  // nothing sets notices_without_lists
	long has_lists = 0;               // at least one user has a list
	long busy = 0;                    // a request of some user is under way
	dword i, j, k;
	word index;
	if (notices_without_lists)
	{
		for (i = 0; i < k_most_listeners; i++)
			if (message_listeners[i].on_message != 0)
				break;
		if (i >= k_most_listeners)
			notices_only = 1;
	}
	for (i = 0; i < k_most_users; i++)
	{
		s_message_list *list = players[i].messages;
		if (list != 0)
		{
			has_lists = 1;

			// the request under way, then the deletions that wait
			if (list->task != 0)
			{
				if (task_continue(list->task) != 0)
				{
					task_close(list->task);
					list->task = 0;
					start_waiting_deletion(this, i, list, busy);
				}
				else
					busy = 1;
			}

			// what the counters say: first the messages that are gone, then the new ones; with more of them than the counters
			// have numbers for, or than can be fetched one by one, ask for the whole list
			s_message_news added, removed;
			memset(&added, 0, sizeof(added));
			memset(&removed, 0, sizeof(removed));
			if (events.events_get_message_news(i, notices_only, &added, &removed))
			{
				if (added.count <= k_newest && removed.count <= k_newest)
				{
					take_removed(this, i, list, added, removed, j, k, index);
					if (added.count > 0)
						note_added(this, i, list, added, removed);
				}
				else
					players[i].flags |= k_player_read_messages;
			}
		}
	}

	if (has_lists && !busy && !notices_only)
		ask_for_next(this, logon_task, i, index);
}
