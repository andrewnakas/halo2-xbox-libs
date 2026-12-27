// Online library: times and attributes of messages: reading those of a message that has arrived, writing a message that is to be sent.
// A file of its own: the callers do not see these functions.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define ATTRIBUTE_PUBLIC             0x80       // an id with a fixed meaning, not one of the title
#define ATTRIBUTE_COMMON             0x40       // an id that is the same in all types of messages
#define SECOND                       10000000   // times of the kernel count 100 ns
#define MINUTE                       600000000
#define SECONDS_TO_2003              0x2f422c080 // from 1601, where the time of the kernel begins
#define MOST_FILES                   16         // of a message
#define TAG_DRAFT                    0x93       // tag of memory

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

// Writes the summary of a message that the title gets.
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

// Until when the files of a message have to be kept: its life from now on (30 days if none is given) and five hours more.
// @retail 0x3a84d8
void __stdcall online_message_file_end(word minutes, int64 *expiry)
{
	function_3303f3((qword *)expiry);
	if (minutes == 0)
		minutes = 43200;             // 30 days
	*expiry += (int64)minutes * MINUTE;
	*expiry += g_online_message_extra_time;
}

// True if the life of a message has ended.
// @retail 0x3a851f
long __stdcall online_message_is_over(const s_message *message, const int64 *now)
{
	int64 start = online_time_from_seconds(message->time);
	int64 over = *now - (int64)message->minutes * MINUTE - start;
	return over > 0 ? 1 : 0;
}

// False if an id with a fixed meaning comes with another type than its own. Ids that are not known are allowed.
// @retail 0x3a8574
long __stdcall online_message_key_is_valid(byte kind, word key)
{
	if (!(key & ATTRIBUTE_PUBLIC))
		return 1;
	if (key & ATTRIBUTE_COMMON)
		kind = 0;
	else if (kind >= 8)
		return 1;
	word count = g_online_message_keys[kind].count;
	word *keys = g_online_message_keys[kind].keys;
	for (word i = 0; i < count; i++)
		if ((byte)key == (byte)keys[i] && key != keys[i])
			return 0;
	return 1;
}

// Reads one attribute of a message whose details have come. A file only gives its size and flags.
// @retail 0x3a85d4
HRESULT c_client::messages_get_attribute(s_message_task *task, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	s_message_reply *reply;
	dword file_flags;
	dword status;
	dword reply_size;
	qword end, start;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	reply = 0;
	file_flags = 0;
	if (task->state != TASK_FINISHED)
		return ONLINE_BUSY;
	HRESULT result = web_request_get_results(&task->request, (byte **)&reply, &reply_size, &start, &end, &status, 0);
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
					source = data + attribute->offset;
					break;
				case ATTRIBUTE_TEXT:
					{
						byte *text = data + attribute->offset;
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
					source = data + attribute->offset;
					break;
				case ATTRIBUTE_BLOB:
					{
						byte *blob = data + attribute->offset;
						length = *(word *)blob;
						source = blob + 2;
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

// Starts the download of a file of such a message into a buffer.
// @retail 0x3a87b3
HRESULT c_client::messages_download_file(s_message_task *task, word key, void *buffer, dword size, void *event, s_file_task **out)
{
	s_message_reply *reply;
	dword reply_size;
	dword status;
	qword end, start;
	wchar name[0x100];
	if (this == 0)
		return ONLINE_NOT_STARTED;
	reply = 0;
	if (task->state != TASK_FINISHED)
		return ONLINE_BUSY;
	HRESULT result = web_request_get_results(&task->request, (byte **)&reply, &reply_size, &start, &end, &status, 0);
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
				result = storage_download_to_memory(2, task->user, name, buffer, size, 0, event, out);
				goto done;
			}
		}
	}
done:
	return result;
}

// @retail 0x3a88c7
HRESULT c_client::messages_download_get_result(s_file_task *task, void **data, dword *size, dword *total)
{
	return storage_download_get_result(task, data, size, total, 0, 0);
}

// Begins a message. Messages for a team or about a competition must say so in their flags.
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
	draft = (s_draft *)memory_allocate(limit * sizeof(s_message_attribute) + 0x10e9, TAG_DRAFT);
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
		draft->capacity = 0x80;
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
			memory_free(draft, 0x20);    // another tag than the one it was allocated with
	}
exit:
	return result;
}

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

// Adds an attribute to a message; the memory grows up to 4 KB. Files are only noted here and stored when the message is sent.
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
		size = WideCharToMultiByte(CP_UTF8, 0, (const wchar *)value, length, 0, 0, 0, 0) + 2;
		source = value;
		break;
	}
	case ATTRIBUTE_QWORD:
	case ATTRIBUTE_QWORD_7:
		size = 8;
		source = value;
		break;
	case ATTRIBUTE_BLOB:
		size = value_size + 2;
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
			if (capacity + draft->attributes.count * sizeof(s_message_attribute) + 8 > 0x1000)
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
			*(word *)to = size - 2;
			WideCharToMultiByte(CP_UTF8, 0, (const wchar *)source, value_size >> 1, (char *)to + 2, size, 0, 0);
			break;
		}
		case ATTRIBUTE_BLOB:
		{
			byte *to = draft->data + offset;
			*(word *)to = (word)value_size;
			memcpy(to + 2, source, (word)value_size);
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
