// Online library: the list of messages of a user: listeners, checks of what the server sends, new and removed messages; the public
// entries for attributes.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "message_small.cpp"

// the ids with a fixed meaning; the id is the low byte of a key
#define ID_FILE                      0xc1
#define ID_FILE_WORD                 0xc2
#define ID_FILE_NUMBER               0xc3       // not 0
#define ID_TEXT                      0xc4
#define ID_LANGUAGE                  0xc5
#define ID_FIRST_OF_TYPE             0x81       // of an invitation the session
#define KEY_FILE                     0x9c1

#define REPLY_DETAILS                0x68

extern long g_online_messages_of_other_titles, g_online_messages_of_unknown_types;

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
		network_remove_notice_event(user, list->event_number);
		list->event_number = 0;
	}
	memory_free(list, 0x8092);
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
