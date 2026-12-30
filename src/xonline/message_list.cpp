// Online library: the list of messages of a user: listeners, checks of what the server sends, new and removed messages; the public entries
// for attributes. message_server.cpp works with it: messages_add puts a new message into the list, messages_details_step waits for the
// attributes of one, messages_tell_removed says that one is gone. A listener (messages_add_listener) is called for all that; the lists of
// friends and of watched players are listeners.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_number_sign 0x80000000               // of a message: the numbers of the server are not below 0
#include "message_small.cpp"

// the ids with a fixed meaning; the id is the low byte of a key
#define k_id_file                      0xc1
#define k_id_file_word                 0xc2
#define k_id_file_number               0xc3       // not 0
#define k_id_text                      0xc4
#define k_id_language                  0xc5
#define k_id_first_of_type             0x81       // of an invitation the session
#define k_key_file                     0x9c1      // k_attribute_file and k_id_file

// If set, messages are also wanted that come from other titles or have unknown types. Nothing here sets these two.
extern long g_online_messages_of_other_titles, g_online_messages_of_unknown_types;

// Gives the messages of a user and their number.
// @retail 0x3a8ea5
void c_client::messages_get_list(long user, s_message **messages, dword *count)
{
	s_message_list *list = players[user].messages;
	*messages = list->messages;
	*count = list->count;
}

// Adds a listener for a user, or for all users (k_all_users), and shows it all messages in the list, also those of other titles that
// messages_is_for_us would leave out. The ones whose details it wants are marked, and messages_step asks for them. If there are 8
// listeners already nothing happens, and the caller does not learn it.
// @retail 0x3a8ec9
void c_client::messages_add_listener(message_listener on_message, details_listener on_details, dword user, void *object)
{
	for (dword i = 0; i < k_most_listeners; i++)
	{
		if (message_listeners[i].on_message == 0)
		{
			message_listeners[i].on_message = on_message;
			message_listeners[i].on_details = on_details;
			message_listeners[i].user = user;
			message_listeners[i].object = object;
			dword j;
			if (user == k_all_users)
				j = 0;
			else
				j = user;
			for (; j < k_most_users; j++)
			{
				s_message_list *list = players[j].messages;
				if (list != 0)
				{
					s_message *message = list->messages;
					for (word k = 0; k < list->count; message++, k++)
					{
						if ((this->*on_message)(object, j, k_message_has_come, message) && !(message->flags & k_message_details_wanted))
						{
							message->flags |= k_message_details_wanted;
							list->details_count++;
						}
					}
				}
				if (user != k_all_users)
					break;
			}
			break;
		}
	}
}

// Removes the listener with exactly these four values.
// @retail 0x3a8fac
void c_client::messages_remove_listener(message_listener on_message, details_listener on_details, dword user, void *object)
{
	for (dword i = 0; i < k_most_listeners; i++)
	{
		if (message_listeners[i].on_message == on_message && message_listeners[i].on_details == on_details && message_listeners[i].user == user
			&& message_listeners[i].object == object)
		{
			message_listeners[i].on_message = 0;
			message_listeners[i].user = k_all_users;
			message_listeners[i].on_details = 0;
			message_listeners[i].object = 0;
			break;
		}
	}
}

// Returns true if a message of another title is to be shown. With k_wanted_always each one is, and with k_wanted_by_listed_titles if the
// title has named other titles at all. Else a friend request is, and an invitation to a game with k_wanted_by_any_title. For the rest two
// settings of the library decide, one of them for unknown types only.
// @retail 0x3a924f
long c_client::messages_is_wanted(byte type, dword flags)
{
	if (flags & k_wanted_always)
		return 1;
	if ((flags & k_wanted_by_listed_titles) && title_count > 0)
		return 1;
	switch (type)
	{
	case k_message_from_title:
	case k_message_team_recruit:
	case k_message_competition_reminder:
	case k_message_competition_request:
	case k_message_type_7:
		break;
	case k_message_friend_request:
		return 1;
	default:
		if (g_online_messages_of_unknown_types)
			return 1;
		break;
	case k_message_game_invite:
		if (flags & k_wanted_by_any_title)
			return 1;
		break;
	}
	return g_online_messages_of_other_titles;
}

// Returns true if the message number, flags, context, type and size pass the checks for a message from the server.
// Once the number and context checks pass, it clears k_message_details_wanted. This flag belongs to the library.
// It stays clear even if a later check fails.
// @retail 0x3a9881
long c_client::messages_is_valid(s_message *message)
{
	if (message->number == 0 || (message->number & k_number_sign))
		return 0;
	if (message->flags & k_message_about_team)
	{
		if ((message->flags & k_message_about_competition) || message->context == 0)
			return 0;
	}
	else if ((message->flags & k_message_about_competition) && message->context == 0)
		return 0;
	message->flags &= ~k_message_details_wanted;
	switch (message->type)
	{
	case k_message_team_recruit:
		if (!(message->flags & k_message_about_team))
			return 0;
		break;
	case k_message_competition_reminder:
	case k_message_competition_request:
		if (!(message->flags & k_message_about_competition))
			return 0;
		break;
	}
	if (message->size != 0 && (message->size < k_attributes_head || message->size > k_most_details))
		return 0;
	return 1;
}

// Returns true if the attributes from the server fit the message and pass the checks for their types. `size` is the number of bytes received.
// The list and its data must fill the size in the message. Small values are in the list itself. Other values must fit in the data after it.
// k_message_has_file requires all three file ids. k_message_has_text requires the text and its language. Without each flag, none of its
// attributes may appear. An invitation needs a session. k_message_type_7 needs its own id 0x81.
// On success, `*total` is the sum of the file sizes in bytes.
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

	// the list and the data after it have to fill the size exactly
	dword left = size - k_attributes_head;   // of the list and the data, below of the data alone
	if (left < attributes->count * sizeof(s_message_attribute))
		return 0;
	if (attributes->used != message->size - ATTRIBUTE_LIST_SIZE(attributes->count))
		return 0;
	*total = 0;
	left -= attributes->count * sizeof(s_message_attribute);
	byte *data = (byte *)&attributes->items[attributes->count];
	for (word i = 0; i < attributes->count; i++)
	{
		// Each value has to lie inside the data. `length` becomes the number of its bytes that is compared below, and 0 where the
		// value is in the list itself or is checked here
		s_message_attribute *attribute = &attributes->items[i].attribute;
		word key = attributes->items[i].key;
		if (!online_message_key_is_valid(message->type, key))
			return 0;
		dword length;
		switch ((byte)(key >> 8))
		{
		case k_attribute_nothing:
		case k_attribute_byte:
		case k_attribute_word:
			length = 0;
			break;
		case k_attribute_dword:
		case k_attribute_dword_11:
			length = 4;
			break;
		case k_attribute_text:
		{
			if (attribute->offset + k_size_field > left)
				return 0;
			byte *text = data + attribute->offset;
			word text_length = *(word *)text;   // with the 0 at its end; the text follows this word
			if (text_length == 0)
				return 0;
			if (text_length + attribute->offset + k_size_field > left)
				return 0;
			if (text[k_size_field + text_length - 1] != 0)
				return 0;
			length = 0;
			break;
		}
		case k_attribute_qword:
		case k_attribute_qword_7:
			length = 8;
			break;
		case k_attribute_blob:
		{
			if (attribute->offset + k_size_field > left)
				return 0;
			byte *blob = data + attribute->offset;
			if (*(word *)blob == 0)
				return 0;
			length = *(word *)blob + k_size_field;
			break;
		}
		case k_attribute_file:
		{
			if (attribute->offset + sizeof(s_attached_file) > left)
				return 0;
			s_named_file *info = (s_named_file *)(data + attribute->offset);
			if (info->size == 0)
				return 0;
			if (info->name_length <= 1)
				return 0;
			if (info->name_length + attribute->offset + sizeof(s_attached_file) > left)
				return 0;
			const char *name = info->name;
			dword j;                               // the first 0 has to be the last byte
			for (j = 0; j < info->name_length - 1; j++)
				if (name[j] == 0)
					break;
			if (j != info->name_length - 1)
				return 0;
			if (name[j] != 0)
				return 0;
			if (key == k_key_file && (info->flags & k_file_is_path))
				return 0;
			*total += info->size;
			length = 0;
			break;
		}
		case k_attribute_bool:
			if (*(byte *)&attribute->offset > 1)
				return 0;
			length = 0;
			break;
		default:
			return 0;
		}
		if (length > 0 && attribute->offset + length > left)
			return 0;

		// The five ids that any message can have, the session of an invitation and the id 0x81 of k_message_type_7 have their own types
		// and come only once. Of the other ids with a fixed meaning only the type was checked, in online_message_key_is_valid.
		if (attribute->id == k_id_file)
		{
			if (attribute->type != k_attribute_file || has_file)
				return 0;
			has_file = 1;
		}
		else if (attribute->id == k_id_file_word)
		{
			if (attribute->type != k_attribute_word || has_file_word)
				return 0;
			has_file_word = 1;
		}
		else if (attribute->id == k_id_file_number)
		{
			if (attribute->type != k_attribute_dword || has_file_number)
				return 0;
			has_file_number = 1;
			if (*(dword *)(data + attribute->offset) == 0)
				return 0;
		}
		else if (attribute->id == k_id_text)
		{
			if (attribute->type != k_attribute_text || has_text)
				return 0;
			has_text = 1;
		}
		else if (attribute->id == k_id_language)
		{
			if (attribute->type != k_attribute_dword || has_language)
				return 0;
			has_language = 1;
		}
		if (message->type == k_message_game_invite && attribute->id == k_id_first_of_type)
		{
			if (attribute->type != k_attribute_qword || has_session)
				return 0;
			has_session = 1;
		}
		if (message->type == k_message_type_7 && attribute->id == k_id_first_of_type)
		{
			if (attribute->type != k_attribute_dword_11 || has_81_of_7)
				return 0;
			has_81_of_7 = 1;
		}
	}

	// the attributes that the flags ask for have to be there, and without the flag none of them; then those that the type asks for
	if (message->flags & k_message_has_file)
	{
		if (!has_file || !has_file_word || !has_file_number)
			return 0;
	}
	else if (has_file || has_file_word || has_file_number)
		return 0;
	if (message->flags & k_message_has_text)
	{
		if (!has_text || !has_language)
			return 0;
	}
	else if (has_text || has_language)
		return 0;
	switch (message->type)
	{
	case k_message_game_invite:
		if (!has_session)
			return 0;
		break;
	case k_message_type_7:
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
	for (dword i = 0; i < k_most_listeners; i++)
	{
		message_listener on_message = message_listeners[i].on_message;
		if (on_message != 0 && (message_listeners[i].user == k_all_users || message_listeners[i].user == user))
			(this->*on_message)(message_listeners[i].object, user, k_message_is_gone, message);
	}
}

// Takes over the flags of a message whose details have come; nothing happens if it is no longer in the list. If the library has asked by
// itself the listeners are told, and the title gets a notice. As in the original a listener that is told that the details have come cannot
// read them: the task gets the state k_task_finished only after that, so that messages_get_attribute returns k_online_busy. As in the
// original the test for a listener that still waits is never true, because messages_is_valid has cleared k_message_details_wanted in the new
// flags: if the title was the one who asked for the details, such a listener is not told.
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
		if (entry->flags & k_message_details_wanted)
		{
			entry->flags &= ~k_message_details_wanted;
			list->details_count--;
			tell = 1;
		}
		if (tell)
		{
			for (dword j = 0; j < k_most_listeners; j++)
				if ((message_listeners[j].user == k_all_users || message_listeners[j].user == user) && message_listeners[j].on_details != 0)
					(this->*message_listeners[j].on_details)(message_listeners[j].object, user, entry, task);
			events.events_add_notice(user, entry);
		}
	}
}

// Reads one attribute of a message whose details have come (public entry). `size` is the room in bytes.
// @retail 0x3a9d65
extern "C" HRESULT __stdcall XOnlineMessageDetailsGetResultsProperty(s_message_task *task, word key, dword size, void *value,
	dword *value_size, dword *value_flags)
{
	return g_online_client->messages_get_attribute(task, key, size, value, value_size, value_flags);
}

// Starts the download of a file of such a message into memory (public entry).
// @retail 0x3a9d74
extern "C" HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemory(s_message_task *task, word key, void *buffer, dword size,
	void *event, s_file_task **out)
{
	return g_online_client->messages_download_file(task, key, buffer, size, event, out);
}

// Gives address and size of what such a download has brought, and the size of the whole file (public entry).
// @retail 0x3a9d83
extern "C" HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemoryGetResults(s_file_task *task, void **data, dword *size, dword *total)
{
	return g_online_client->messages_download_get_result(task, data, size, total);
}

// Begins a message to send, with room for `limit` attributes and at first `capacity` bytes of data, or 128 if that is 0 (public entry).
// @retail 0x3a9d8e
extern "C" HRESULT __stdcall XOnlineMessageCreate(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out)
{
	return g_online_client->messages_draft_new(type, limit, capacity, context, flags, minutes, out);
}

// Frees a message to send (public entry). Returns 0, or k_online_not_started.
// @retail 0x3a9db8
extern "C" HRESULT __stdcall XOnlineMessageDestroy(s_draft *draft)
{
	return g_online_client->messages_draft_free(draft);
}

// Adds an attribute to a message to send (public entry). `size` is the size of the value in bytes.
// For a file, keep the bytes at the same address until the upload ends. With k_file_is_path the library copies the path instead.
// @retail 0x3a9dc3
extern "C" HRESULT __stdcall XOnlineMessageSetProperty(s_draft *draft, word key, dword size, const void *value, dword flags)
{
	return g_online_client->messages_draft_set(draft, key, size, value, flags);
}

// Frees the list of a user with all of its tasks; requests that are under way or wait are given up.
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
		network_remove_notice_event(user, list->event_number);
		list->event_number = 0;
	}
	memory_free(list, k_message_list_tag);
}

// Waits for a message with its attributes, checks them and tells messages_details_arrived. The attributes stay in the task, where
// messages_get_attribute reads them once this has returned its result. Returns 0 while it waits, then k_online_done or an error at each call:
// k_online_bad_reply if the answer is missing or wrong, the error of the request, or what the server says.
// @retail 0x3a9f0c
HRESULT c_client::messages_details_step(s_message_task *task)
{
	HRESULT result;
	s_message_reply *data;
	dword size;
	dword status;
	qword total, received;
	switch (task->state)
	{
	case k_task_sent:
		{
			// wait for the answer
			result = task_continue(&task->request);
			if (result == 0)
				goto done;
			if (FAILED(result))
				goto finished;
			result = web_request_get_results(&task->request, (byte **)&data, &size, &received, &total, &status, 0);
			if (FAILED(result))
				goto finished;
			s_message_reply *reply;
			// is it a whole answer of the right kind, without an error of the server?
			if (data == 0 || status != k_http_ok || size < k_one_reply_head)
			{
				result = k_online_bad_reply;
				goto finished;
			}
			reply = data;
			if (reply->type != k_reply_details)
			{
				result = k_online_bad_reply;
				goto finished;
			}
			result = reply->result;
			if (FAILED(result))
				goto finished;
			// the message, and its attributes if it has any
			s_message *message = &reply->message;
			if (!messages_is_valid(message))
			{
				result = k_online_bad_reply;
				goto finished;
			}
			if (reply->message.size > 0)
			{
				if (!messages_are_details_valid(size - k_one_reply_head, &reply->attributes, message, &task->total_size))
				{
					result = k_online_bad_reply;
					goto finished;
				}
			}
			else
				task->total_size = 0;
			// all is good
			messages_details_arrived(task->user, message, task);
			result = k_online_done;
			break;
		}
	case k_task_finished:
		result = task->request.result;
		goto done;
	default:                      // a task of this kind has no other state; as in the original nothing would set the result
		goto done;
	}
finished:
	task->request.result = result;
	task->state = k_task_finished;
done:
	return result;
}

// Puts a new message in front of the list, which holds 125: if it is full the last one goes. Of a message that is in the list already only the
// flags are taken, and one whose life has ended is ignored. Messages in the list whose life has ended leave it, but only those in front of the
// place where the same message is found. The listeners are told what goes and what comes, as far as the title may see it (messages_is_for_us).
// True if one of them wants the details of the new message; if the title may see it and none does, the title gets its notice now. As in the
// original details_count is not lowered for a message that leaves the list while its details are still wanted: messages_step then looks for
// such a message in vain, again and again, until the whole list is read anew.
// @retail 0x3aa003
long c_client::messages_add(long user, s_message *message)
{
	long details_wanted = 0;
	qword now;
	long listed;
	GetSystemTimeAsFileTime(&now);
	if (online_message_is_over(message, (const int64 *)&now))
		return 0;

	// through the list: what has ended leaves it, and the message may be there already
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
			memcpy(entry, entry + 1, left * sizeof(s_message));   // the two overlap, but the copy goes from front to back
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
	// room in front, and the message into it
	if (list->count == k_most_messages)
	{
		list->count = k_most_messages - 1;
		if (messages_is_for_us(&list->messages[k_most_messages - 1], &listed))
			messages_tell_removed(user, &list->messages[k_most_messages - 1]);
	}
	memmove(first + 1, first, list->count * sizeof(s_message));
	*first = *message;
	list->count++;
	// the listeners, then the notice for the title
	if (messages_is_for_us(first, &listed))
	{
		for (dword i = 0; i < k_most_listeners; i++)
		{
			message_listener on_message = message_listeners[i].on_message;
			if (on_message != 0 && (message_listeners[i].user == k_all_users || message_listeners[i].user == user))
			{
				void *object = message_listeners[i].object;
				if ((this->*on_message)(object, user, k_message_has_come, first))
					details_wanted = 1;
			}
		}
		teams_message_arrived(user, first);
		if (!details_wanted)
			events.events_add_notice(user, first);
	}
	return details_wanted;
}
