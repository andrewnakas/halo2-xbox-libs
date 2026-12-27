// Online library: messages between users. Reading one attribute of a message that has arrived (a value, or a file that has to be
// downloaded), and writing a message: creating it, freeing it, setting an attribute.
// @flags /O1 /Oi
#include "xl.h"

#define ONLINE_WRONG_SIZE            0x80150001 // a buffer, a list or an answer is too small
#define ONLINE_NOT_STARTED           0x80150005 // there is no client
#define ONLINE_UNEXPECTED            0x80150007
#define ONLINE_NO_MEMORY             0x80150008
#define ONLINE_BUSY                  0x80150009 // a request has not ended yet
#define ONLINE_WRONG_TYPE            0x8015000c // the attribute has another type
#define MESSAGES_IS_FILE             0x80155a02 // the attribute has to be downloaded
#define MESSAGES_NO_ATTRIBUTE        0x80155a03
#define MESSAGES_TOO_LARGE           0x80155a08 // more than 4 KB of attributes
#define E_FAIL                       0x80004005
#define E_INVALIDARG                 0x80070057

// the types of messages
#define MESSAGE_FROM_TITLE           1          // the text or the file of a title
#define MESSAGE_FRIEND_REQUEST       2
#define MESSAGE_GAME_INVITE          3
#define MESSAGE_TEAM_RECRUIT         4
#define MESSAGE_COMPETITION_REMINDER 5
#define MESSAGE_COMPETITION_REQUEST  6
#define MESSAGE_TYPE_7               7          // cannot be sent by a user
#define MESSAGE_ABOUT_TEAM           0x40       // flag: the context is a team
#define MESSAGE_ABOUT_COMPETITION    0x80       // flag: the context is a competition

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

#define FILE_IS_PATH                 2          // flag of a file: the title gives a path, not the bytes
#define FILE_NAME_SIZE               0x44
#define MOST_FILES                   16         // of a message
#define TASK_FINISHED                2          // state of a task
#define TAG_DRAFT                    0x93       // tag of memory
#define CP_UTF8                      0xfde9

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	char *strncpy(char *, const char *, unsigned int);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
}

#pragma pack(push, 1)
struct s_attribute { byte id; byte type; word offset; };       // the offset is the value itself for small types

struct s_message_reply            // the reply with one message
{
	byte unknown_00[0x46];
	word message_size;            // 0x46: of the attributes
	byte unknown_48[0x10];
	word count;                   // 0x58
	word used;                    // bytes behind the attributes
	s_attribute attributes[1];    // 0x5c, then the data they refer to
};

// an attached file as the message describes it
struct s_named_file { dword size; byte flags; byte unknown_05[7]; char name[1]; };

// the same without the name
struct s_attached_file { dword size; dword flags; dword name_length; };

struct s_upload                   // 0x10c bytes: a file sent with an attribute
{
	dword task;                   // the upload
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
	dword uploaded_low;
	dword uploaded_high;
	dword flags;                  // 0x14
	byte *data;                   // 0x18: of the attributes
	word capacity;                // 0x1c: of the data
	word limit;                   // 0x1e: how many attributes the title has announced
	word minutes;                 // how long the message is kept
	word upload_count;            // 0x22
	s_upload uploads[MOST_FILES]; // 0x24
	byte type;                    // 0x10e4
	word count;                   // 0x10e5
	word used;                    // 0x10e7: bytes of the data
	union { word key; s_attribute attribute; } items[1]; // 0x10e9
};
#pragma pack(pop)

// the task that has read a message
struct s_message_task { byte unknown_00[0x10]; long state; dword user; dword unknown_18; dword request; };

struct c_client
{
	HRESULT messages_get_attribute(s_message_task *task, word key, dword size, void *value, dword *value_size, dword *value_flags);
	HRESULT messages_download_file(s_message_task *task, word key, void *buffer, dword size, dword event, dword out);
	HRESULT messages_download_get_result(dword task, dword data, dword size, dword total);
	HRESULT messages_draft_new(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out);
	HRESULT messages_draft_free(s_draft *draft);
	HRESULT messages_draft_set(s_draft *draft, word key, dword size, const void *value, dword flags);

	HRESULT web_request_get_results(void *request, s_message_reply **data, dword *size, qword *start, qword *end, dword *status, long);
	void *memory_allocate(dword size, dword tag);
	void memory_free(void *, dword tag);
	HRESULT storage_download_to_memory(long, dword, const wchar *name, void *buffer, dword size, long, dword, dword);
	HRESULT storage_download_get_result(dword task, dword data, dword size, dword total, long created, long written);
};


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
	HRESULT result = web_request_get_results(&task->request, &reply, &reply_size, &start, &end, &status, 0);
	if (FAILED(result))
		return result;
	if (value_size != 0)
		*value_size = 0;
	result = MESSAGES_NO_ATTRIBUTE;
	if (reply->message_size > 0)
	{
		word count = reply->count;
		byte *data = (byte *)&reply->attributes[count];
		for (word i = 0; i < count; i++)
		{
			if (reply->attributes[i].id == (byte)key)
			{
				s_attribute *attribute = &reply->attributes[i];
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
HRESULT c_client::messages_download_file(s_message_task *task, word key, void *buffer, dword size, dword event, dword out)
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
	HRESULT result = web_request_get_results(&task->request, &reply, &reply_size, &start, &end, &status, 0);
	if (FAILED(result))
		goto done;
	result = MESSAGES_NO_ATTRIBUTE;
	if (reply->message_size > 0)
	{
		word count = reply->count;
		byte *data = (byte *)&reply->attributes[count];
		for (word i = 0; i < count; i++)
		{
			if (reply->attributes[i].id == (byte)key)
			{
				s_attribute *attribute = &reply->attributes[i];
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
HRESULT c_client::messages_download_get_result(dword task, dword data, dword size, dword total)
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
	draft = (s_draft *)memory_allocate(limit * sizeof(s_attribute) + 0x10e9, TAG_DRAFT);
	if (draft == 0)
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	draft->context = context;
	draft->flags = flags;
	draft->task = 0;
	draft->uploaded_low = 0;
	draft->uploaded_high = 0;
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
	draft->count = 0;
	draft->used = 0;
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
	s_attribute *item = &draft->items[draft->count].attribute;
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
		draft->uploads[draft->upload_count].attribute = draft->count;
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
		word left = draft->capacity - draft->used;
		if (left < size)
		{
			word capacity = draft->capacity - left + size;
			if (capacity + draft->count * sizeof(s_attribute) + 8 > 0x1000)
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
			memcpy(data, draft->data, draft->used);
			memory_free(draft->data, TAG_DRAFT);
			draft->data = data;
			draft->capacity = capacity;
		}
		word offset = draft->used;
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
	draft->count++;
	draft->used += size;
	result = 0;
done:
	return result;
}
