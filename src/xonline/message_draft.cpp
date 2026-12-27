// Online library: times and attributes of messages: reading those of a message that has arrived, writing a message that is to be sent.
// A file of its own: the callers do not see these functions. For a message to send the title calls messages_draft_new, then
// messages_draft_set for each attribute; message_server.cpp sends it. For one that has arrived it calls messages_get_attribute with the
// task of messages_details, and messages_download_file for a file. The attributes stand in both cases as a list of
// s_message_attribute with the data of the larger ones behind it.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define ATTRIBUTE_PUBLIC             0x80       // an id with a fixed meaning, not one of the title
#define ATTRIBUTE_COMMON             0x40       // an id that is the same in all types of messages
#define SECOND                       10000000   // times of the kernel count 100 ns
#define MINUTE                       600000000
#define SECONDS_TO_2003              0x2f422c080 // from 1601, where the time of the kernel begins
#define DEFAULT_MINUTES              43200      // 30 days
#define MOST_FILES                   16         // of a message
#define TAG_DRAFT                    0x93       // tag of memory
#define DRAFT_HEAD                   0x10e9     // bytes of an s_draft in front of its attributes
#define DEFAULT_CAPACITY             0x80       // bytes for the data of the attributes at first
#define SIZE_FIELD                   2          // in front of the bytes of a text or a blob

static int64 g_online_message_extra_time = 180000000000;   // five hours in units of 100 ns

#pragma pack(push, 2)
struct s_attribute_keys { word count; word *keys; }; // a key: the id in the low byte, the type in the high byte
#pragma pack(pop)

extern s_attribute_keys g_online_message_keys[8];

// Turns the seconds of the servers, which count from the start of 2003, into a time of the kernel.
// @retail 0x3a8434
qword __stdcall online_time_from_seconds(dword seconds)
{
	return ((qword)seconds + SECONDS_TO_2003) * SECOND;
}

// Writes the summary of a message that the title gets. `listed`: the message is from another title that the title has named.
// @retail 0x3a8453
void __stdcall online_message_summarize(const s_message *message, s_message_summary *summary, long listed)
{
	memset(summary, 0, sizeof(*summary));
	summary->sender = message->sender;
	summary->type = message->type;
	summary->context = message->context;
	summary->time = online_time_from_seconds(message->time);
	summary->number = message->number;
	summary->flags = message->flags;
	if (listed)
		summary->flags |= MESSAGE_OF_LISTED_TITLE;
	summary->title_id = message->title_id;
	summary->minutes = message->minutes;
	summary->size = message->size;
	strncpy(summary->name, message->name, 15);
}

// Until when the files of a message have to be kept, as a time of the kernel: its life from now on (30 days if `minutes` is 0) and
// five hours more.
// @retail 0x3a84d8
void __stdcall online_message_file_end(word minutes, int64 *expiry)
{
	get_system_time_3303f3((qword *)expiry);
	if (minutes == 0)
		minutes = DEFAULT_MINUTES;
	*expiry += (int64)minutes * MINUTE;
	*expiry += g_online_message_extra_time;
}

// True if the life of a message has ended; `now` is a time of the kernel. A message with 0 minutes is over at once.
// @retail 0x3a851f
long __stdcall online_message_is_over(const s_message *message, const int64 *now)
{
	int64 start = online_time_from_seconds(message->time);
	int64 over = *now - (int64)message->minutes * MINUTE - start;
	return over > 0 ? 1 : 0;
}

// False if an id with a fixed meaning comes with another type than its own. Ids that are not known are allowed. `kind` is the type of
// the message.
// @retail 0x3a8574
long __stdcall online_message_key_is_valid(byte kind, word key)
{
	if (!(key & ATTRIBUTE_PUBLIC))
		return 1;
	if (key & ATTRIBUTE_COMMON)
		kind = 0;
	else if (kind >= sizeof(g_online_message_keys) / sizeof(g_online_message_keys[0]))
		return 1;
	word count = g_online_message_keys[kind].count;
	word *keys = g_online_message_keys[kind].keys;
	for (word i = 0; i < count; i++)
		if ((byte)key == (byte)keys[i] && key != keys[i])
			return 0;
	return 1;
}

// Reads one attribute of a message whose details have come. `size` is the room in bytes; `*value_size` becomes the size of the value,
// for a text in characters. The flags are those of a file, else 0.
// ONLINE_BUSY if the details have not come yet, MESSAGES_NO_ATTRIBUTE if the message has no such id, ONLINE_WRONG_TYPE if the type is
// another one, ONLINE_WRONG_SIZE if the room is too small. A file only gives its size and flags, with the result MESSAGES_IS_FILE.
// ONLINE_WRONG_SIZE never comes for a text, because its characters are compared with the bytes of the room.
// @retail 0x3a85d4
HRESULT c_client::messages_get_attribute(s_message_task *task, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	s_message_reply *reply;
	dword file_flags;
	dword status;
	dword reply_size;
	qword total, received;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	reply = 0;
	file_flags = 0;
	if (task->state != TASK_FINISHED)
		return ONLINE_BUSY;
	HRESULT result = web_request_get_results(&task->request, (byte **)&reply, &reply_size, &received, &total, &status, 0);
	if (FAILED(result))
		return result;
	if (value_size != 0)
		*value_size = 0;
	result = MESSAGES_NO_ATTRIBUTE;
	if (reply->message.size > 0)
	{
		word count = reply->attributes.count;
		byte *data = (byte *)&reply->attributes.items[count].attribute;
		for (word i = 0; i < count; i++)
		{
			if (reply->attributes.items[i].attribute.id == (byte)key)
			{
				s_message_attribute *attribute = &reply->attributes.items[i].attribute;
				word type = attribute->type;
				if ((byte)type != (byte)(key >> 8))
				{
					result = ONLINE_WRONG_TYPE;
					goto done;
				}
				const void *source;
				dword length;
				long flag;
				switch ((byte)type)            // source 0: nothing to copy any more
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
					source = data + attribute->offset;
					break;
				case ATTRIBUTE_TEXT:
					{
						byte *text = data + attribute->offset;
						int written = MultiByteToWideChar(CP_UTF8, 0, (char *)text + SIZE_FIELD, *(word *)text, (wchar *)value, size >> 1);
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
					source = data + attribute->offset;
					break;
				case ATTRIBUTE_BLOB:
					{
						byte *blob = data + attribute->offset;
						length = *(word *)blob;
						source = blob + SIZE_FIELD;
						break;
					}
				case ATTRIBUTE_FILE:
					{
						s_named_file *file = (s_named_file *)(data + attribute->offset);
						length = file->size;
						source = 0;
						file_flags = *(dword *)&file->flags;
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
				if (attribute->type == ATTRIBUTE_FILE)
					result = MESSAGES_IS_FILE;
				else if (size >= length)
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
	}
done:
	return result;
}

// Starts the download of a file of such a message into a buffer of `size` bytes. The errors as for messages_get_attribute;
// ONLINE_WRONG_TYPE also for a file that was sent as a folder, ONLINE_UNEXPECTED if its name is empty or too long.
// @retail 0x3a87b3
HRESULT c_client::messages_download_file(s_message_task *task, word key, void *buffer, dword size, void *event, s_file_task **out)
{
	s_message_reply *reply;
	dword reply_size;
	dword status;
	qword total, received;
	wchar name[0x100];
	if (this == 0)
		return ONLINE_NOT_STARTED;
	reply = 0;
	if (task->state != TASK_FINISHED)
		return ONLINE_BUSY;
	HRESULT result = web_request_get_results(&task->request, (byte **)&reply, &reply_size, &received, &total, &status, 0);
	if (FAILED(result))
		goto done;
	result = MESSAGES_NO_ATTRIBUTE;
	if (reply->message.size > 0)
	{
		word count = reply->attributes.count;
		byte *data = (byte *)&reply->attributes.items[count].attribute;
		for (word i = 0; i < count; i++)
		{
			if (reply->attributes.items[i].attribute.id == (byte)key)
			{
				s_message_attribute *attribute = &reply->attributes.items[i].attribute;
				if (attribute->type != ATTRIBUTE_FILE)
				{
					result = ONLINE_WRONG_TYPE;
					goto done;
				}
				s_named_file *file = (s_named_file *)(data + attribute->offset);
				if (file->flags & FILE_IS_PATH)
				{
					result = ONLINE_WRONG_TYPE;
					goto done;
				}
				if (file->size > size)
				{
					result = ONLINE_WRONG_SIZE;
					goto done;
				}
				if (MultiByteToWideChar(0, 0, file->name, -1, name, 0x100) <= 1)
				{
					result = ONLINE_UNEXPECTED;
					goto done;
				}
				result = storage_download_to_memory(FILE_OF_MESSAGE, task->user, name, buffer, size, 0, event, out);
				goto done;
			}
		}
	}
done:
	return result;
}

// The result of such a download: the place and the size of what has come, and the size of the whole file.
// @retail 0x3a88c7
HRESULT c_client::messages_download_get_result(s_file_task *task, void **data, dword *size, dword *total)
{
	return storage_download_get_result(task, data, size, total, 0, 0);
}

// Begins a message of a type (MESSAGE_..) with room for `limit` attributes and at first `capacity` bytes of data. Messages for a team
// or about a competition must say so in their flags, and MESSAGE_TYPE_7 is not for users, else E_INVALIDARG. ONLINE_NO_MEMORY without
// memory. `*out` is only set if all is well.
// @retail 0x3a88e3
HRESULT c_client::messages_draft_new(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out)
{
	HRESULT result;
	s_draft *draft = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	switch (type)
	{
	case MESSAGE_FROM_TITLE:
		result = 0;
		break;
	case MESSAGE_FRIEND_REQUEST:
		result = 0;
		break;
	case MESSAGE_GAME_INVITE:
		result = 0;
		break;
	case MESSAGE_TEAM_RECRUIT:
		if (!(flags & MESSAGE_ABOUT_TEAM))
		{
			result = E_INVALIDARG;
			goto done;
		}
		result = 0;
		break;
	case MESSAGE_COMPETITION_REMINDER:
		if (!(flags & MESSAGE_ABOUT_COMPETITION))
		{
			result = E_INVALIDARG;
			goto done;
		}
		result = 0;
		break;
	case MESSAGE_COMPETITION_REQUEST:
		if (!(flags & MESSAGE_ABOUT_COMPETITION))
		{
			result = E_INVALIDARG;
			goto done;
		}
		result = 0;
		break;
	case MESSAGE_TYPE_7:
		result = E_INVALIDARG;
		goto done;
	default:
		result = 0;
		break;
	}
	draft = (s_draft *)memory_allocate(limit * sizeof(s_message_attribute) + DRAFT_HEAD, TAG_DRAFT);
	if (draft == 0)
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	draft->context = context;
	draft->flags = flags;
	draft->task = 0;
	draft->uploaded = 0;
	if (capacity > 0)
		draft->capacity = capacity;
	else
		draft->capacity = DEFAULT_CAPACITY;
	draft->data = (byte *)memory_allocate(draft->capacity, TAG_DRAFT);
	if (draft->data == 0)
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	draft->minutes = minutes;
	draft->type = type;
	draft->limit = limit;
	draft->upload_count = 0;
	draft->attributes.count = 0;
	draft->attributes.used = 0;
	*out = draft;
	result = 0;
	goto exit;
done:
	if (FAILED(result))
	{
		if (draft != 0)
			memory_free(draft, FRIENDS_BODY_TAG);    // as in the original: another tag than the one it was allocated with
	}
exit:
	return result;
}

// Frees a message to send. Always 0.
// @retail 0x3a89dd
HRESULT c_client::messages_draft_free(s_draft *draft)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (draft->data != 0)
		memory_free(draft->data, TAG_DRAFT);
	memory_free(draft, TAG_DRAFT);
	return 0;
}

// Adds an attribute to a message; the memory for the data grows, up to 4 KB for all attributes (MESSAGES_TOO_LARGE). A text must end
// with 0, and `value_size` is its size in bytes with that. Files are only noted here and stored when the message is sent, so the
// bytes of a file must stay where they are; with the flag FILE_IS_PATH `value` is a path, which is copied. ONLINE_WRONG_SIZE for more
// than 16 files, ONLINE_NO_MEMORY without memory. The caller must not go beyond the number of attributes that he has announced: that
// is not checked.
// @retail 0x3a8a17
HRESULT c_client::messages_draft_set(s_draft *draft, word key, dword value_size, const void *value, dword flags)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	word size = 0;
	const void *source;
	s_attached_file file;
	s_message_attribute *item = &draft->attributes.items[draft->attributes.count].attribute;
	*(word *)item = key;
	switch ((byte)(key >> 8))
	{
	case ATTRIBUTE_NOTHING:
		item->offset = 0;
		break;
	case ATTRIBUTE_BYTE:
		item->offset = 0;
		*(byte *)&item->offset = *(byte *)value;
		break;
	case ATTRIBUTE_WORD:
		item->offset = *(word *)value;
		break;
	case ATTRIBUTE_DWORD:
	case ATTRIBUTE_DWORD_11:
		size = 4;
		source = value;
		break;
	case ATTRIBUTE_TEXT:
	{
		int length = wcslen((const wchar *)value) + 1;
		size = WideCharToMultiByte(CP_UTF8, 0, (const wchar *)value, length, 0, 0, 0, 0) + SIZE_FIELD;
		source = value;
		break;
	}
	case ATTRIBUTE_QWORD:
	case ATTRIBUTE_QWORD_7:
		size = 8;
		source = value;
		break;
	case ATTRIBUTE_BLOB:
		size = value_size + SIZE_FIELD;
		source = value;
		goto check;
	case ATTRIBUTE_FILE:
		if (draft->upload_count >= MOST_FILES)
		{
			result = ONLINE_WRONG_SIZE;
			goto done;
		}
		draft->uploads[draft->upload_count].task = 0;
		draft->uploads[draft->upload_count].attribute = draft->attributes.count;
		if (flags & FILE_IS_PATH)
		{
			strncpy(draft->uploads[draft->upload_count].path, (const char *)value, sizeof(draft->uploads[0].path));
			file.size = 0;
		}
		else
		{
			draft->uploads[draft->upload_count].data = value;
			file.size = value_size;
		}
		draft->upload_count++;
		file.flags = flags;
		file.name_length = FILE_NAME_SIZE;
		size = sizeof(s_attached_file) + FILE_NAME_SIZE;
		source = 0;
		break;
	case ATTRIBUTE_BOOL:
		item->offset = 0;
		if (*(long *)value != 0)
			*(byte *)&item->offset = 1;
		else
			*(byte *)&item->offset = 0;
		break;
	}
check:
	if (size > 0)
	{
		word left = draft->capacity - draft->attributes.used;
		if (left < size)
		{
			word capacity = draft->capacity - left + size;
			if (capacity + draft->attributes.count * sizeof(s_message_attribute) + 2 * sizeof(s_message_attribute) > MOST_DETAILS)   // this attribute, and the two counts in front
			{
				result = MESSAGES_TOO_LARGE;
				goto done;
			}
			byte *data = (byte *)memory_allocate(capacity, TAG_DRAFT);
			if (data == 0)
			{
				result = ONLINE_NO_MEMORY;
				goto done;
			}
			memcpy(data, draft->data, draft->attributes.used);
			memory_free(draft->data, TAG_DRAFT);
			draft->data = data;
			draft->capacity = capacity;
		}
		word offset = draft->attributes.used;
		item->offset = offset;
		switch (item->type)
		{
		case ATTRIBUTE_TEXT:
		{
			byte *to = draft->data + offset;
			*(word *)to = size - SIZE_FIELD;
			WideCharToMultiByte(CP_UTF8, 0, (const wchar *)source, value_size >> 1, (char *)to + SIZE_FIELD, size, 0, 0);
			break;
		}
		case ATTRIBUTE_BLOB:
		{
			byte *to = draft->data + offset;
			*(word *)to = (word)value_size;
			memcpy(to + SIZE_FIELD, source, (word)value_size);
			break;
		}
		case ATTRIBUTE_FILE:
			*(s_attached_file *)(draft->data + offset) = file;
			break;
		default:
			memcpy(draft->data + offset, source, size);
			break;
		}
	}
	draft->attributes.count++;
	draft->attributes.used += size;
	result = 0;
done:
	return result;
}

// Reads back an attribute of a message to send, with the same errors for a missing id, another type and too little room as
// messages_get_attribute. For a file it gives the bytes or, if it was named by a path, the path.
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
				int written = MultiByteToWideChar(CP_UTF8, 0, (char *)text + SIZE_FIELD, *(word *)text, (wchar *)value, size >> 1);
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
				source = blob + SIZE_FIELD;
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

// The size of the attributes in bytes as they are sent, 0 if there are none.
// @retail 0x3a9044
word c_client::messages_draft_size(s_draft *draft)
{
	word size;
	if (draft->attributes.count > 0)
	{
		size = draft->attributes.count * sizeof(s_message_attribute) + ATTRIBUTES_HEAD;
		size += draft->attributes.used;
	}
	else
		size = 0;
	return size;
}

// Writes the attributes of the task's message to `out`: the list, then the data. `size` is what messages_draft_size has said, and is
// not used.
// @retail 0x3a906b
void c_client::messages_draft_write(s_message_task *task, dword size, byte *out)
{
	s_draft *draft = task->draft;
	if (draft->attributes.count > 0)
	{
		word header = draft->attributes.count * sizeof(s_message_attribute) + ATTRIBUTES_HEAD;
		memcpy(out, &draft->attributes, header);
		memcpy(out + header, draft->data, draft->attributes.used);
	}
}
