// Online library: times and attributes of messages: reading those of a message that has arrived, writing a message that is to be sent.
// For a message to send the title calls messages_draft_new, then messages_draft_set for each attribute; message_server.cpp sends it. For
// one that has arrived it calls messages_get_attribute with the task of messages_details, and messages_download_file for a file. The
// attributes are in both cases a list of s_message_attribute; the data of the larger ones are after it in a message that has arrived,
// and in a block of their own in a draft.
// This has to be a file of its own: the compiler must not see these bodies where they are called.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

#define k_attribute_public             0x80       // an id with a fixed meaning, not one of the title
#define k_attribute_common             0x40       // an id that is the same in all types of messages
#define k_second                       10000000   // times of the kernel count 100 ns
#define k_minute                       600000000
#define k_seconds_to_2003              0x2f422c080 // from 1601, where the time of the kernel begins
#define k_default_minutes              43200      // 30 days
#define k_tag_draft                    0x93       // tag of memory
#define k_draft_head                   (offsetof(s_draft, attributes) + k_attributes_head)     // bytes of an s_draft in front of its first attribute
#define k_default_capacity             0x80       // bytes for the data of the attributes at first

static int64 g_online_message_extra_time = 180000000000;   // five hours in units of 100 ns

#pragma pack(push, 2)
struct s_attribute_keys { word count; word *keys; }; // a key: the id in the low byte, the type in the high byte
CHECK_SIZE(s_attribute_keys, 0x6);
#pragma pack(pop)

// The keys with a fixed meaning, by the type of the message (k_message_from_title and so on); 0 stands for all types.
extern s_attribute_keys g_online_message_keys[8];

// Turns the seconds of the servers, which count from the start of 2003, into a time of the kernel.
// @retail 0x3a8434
qword __stdcall online_time_from_seconds(dword seconds)
{
	return ((qword)seconds + k_seconds_to_2003) * k_second;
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
		summary->flags |= k_message_of_listed_title;
	summary->title_id = message->title_id;
	summary->minutes = message->minutes;
	summary->size = message->size;
	strncpy(summary->name, message->name, sizeof(summary->name) - 1);
}

// Calculates until when the files of a message have to be kept, as a time of the kernel: its life from now on (30 days if `minutes` is 0) and
// five hours more.
// @retail 0x3a84d8
void __stdcall online_message_file_end(word minutes, int64 *expiry)
{
	GetSystemTimeAsFileTime((qword *)expiry);
	if (minutes == 0)
		minutes = k_default_minutes;
	*expiry += (int64)minutes * k_minute;
	*expiry += g_online_message_extra_time;
}

// Returns true if the life of a message has ended; `now` is a time of the kernel. A message with 0 minutes ends right after it was sent.
// @retail 0x3a851f
long __stdcall online_message_is_over(const s_message *message, const int64 *now)
{
	int64 start = online_time_from_seconds(message->time);
	int64 over = *now - (int64)message->minutes * k_minute - start;
	return over > 0 ? 1 : 0;
}

// Returns false if an id with a fixed meaning comes with another type than its own. Ids that are not known are allowed. `kind` is the type of
// the message.
// @retail 0x3a8574
long __stdcall online_message_key_is_valid(byte kind, word key)
{
	if (!(key & k_attribute_public))
		return 1;
	if (key & k_attribute_common)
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

// The cases of the two functions that read an attribute, for every type but a file and k_attribute_bool: sets `source` to where the value
// is, or to 0 if there is nothing to copy anymore, and `length` to its size in bytes. A text is written to `value` at once, and `length`
// counts its characters. `data` holds the larger values.
#define VALUE_CASES(data) \
	case k_attribute_nothing: \
		length = 0; \
		source = 0; \
		break; \
	case k_attribute_byte: \
		length = 1; \
		source = &attribute->offset; \
		break; \
	case k_attribute_word: \
		length = 2; \
		source = &attribute->offset; \
		break; \
	case k_attribute_dword: \
	case k_attribute_dword_11: \
		length = 4; \
		source = (data) + attribute->offset; \
		break; \
	case k_attribute_text: \
	{ \
		byte *text = (data) + attribute->offset; \
		int written = MultiByteToWideChar(CP_UTF8, 0, (char *)text + k_size_field, *(word *)text, (wchar *)value, size >> 1); \
		if (written < 0)          /* never: the function returns 0 if it fails */ \
		{ \
			result = E_FAIL; \
			goto done; \
		} \
		source = 0; \
		length = written; \
		break; \
	} \
	case k_attribute_qword: \
	case k_attribute_qword_7: \
		length = 8; \
		source = (data) + attribute->offset; \
		break; \
	case k_attribute_blob: \
	{ \
		byte *blob = (data) + attribute->offset; \
		length = *(word *)blob; \
		source = blob + k_size_field; \
		break; \
	}

// Reads one attribute of a message whose details have come. `size` is the room in bytes; `*value_size` becomes the size of the value,
// for a text in characters. Only a match on both id and type sets `*value_flags` to the flags of a file or to 0 for other types.
//
// Returns k_online_busy as long as the task with the details runs, k_messages_no_attribute if the message has no such id, k_online_wrong_type
// if the type is another one, k_online_wrong_size if the room is too small. A file only gives its size and flags, with the result
// k_messages_is_file.
//
// A text is a special case. As in the original nothing tells the caller that a text does not fit: its front is written, without a zero, and the
// result is 0, which means success, with `*value_size` 0. If there is not even room for one character, `*value_size` becomes the length of the
// text, and the result is k_online_wrong_size if that is more than `size`.
// @retail 0x3a85d4
HRESULT c_client::messages_get_attribute(s_message_task *task, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	s_message_reply *reply;
	dword file_flags;
	dword status;
	dword reply_size;
	qword total, received;
	if (this == 0)
		return k_online_not_started;
	reply = 0;
	file_flags = 0;
	if (task->state != k_task_finished)
		return k_online_busy;
	HRESULT result = web_request_get_results(&task->request, (byte **)&reply, &reply_size, &received, &total, &status, 0);
	if (FAILED(result))
		return result;
	if (value_size != 0)
		*value_size = 0;
	// the attribute with this id; after the list are the data of the larger values
	result = k_messages_no_attribute;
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
					result = k_online_wrong_type;
					goto done;
				}
				// where the value is and how long it is, by the type
				const void *source;
				dword length;
				long flag;
				switch ((byte)type)            // source 0: nothing to copy anymore
				{
				VALUE_CASES(data)
				case k_attribute_file:
					{
						s_named_file *file = (s_named_file *)(data + attribute->offset);
						length = file->size;
						source = 0;
						file_flags = *(dword *)&file->flags;
						break;
					}
				case k_attribute_bool:
					flag = *(byte *)&attribute->offset != 0;
					length = 4;
					source = &flag;
					break;
				default:
					source = 0;
					length = 0;
					break;
				}
				// copies it if it fits; of a file only the size and the flags are given
				if (attribute->type == k_attribute_file)
					result = k_messages_is_file;
				else if (size >= length)
				{
					if (source != 0)
						memcpy(value, source, length);
					result = 0;
				}
				else
					result = k_online_wrong_size;
				if (value_size != 0)
					*value_size = length;
				if (value_flags != 0)
					*value_flags = file_flags;
				goto done;
			}
		}
	}
done:               // The first matching ID ends the search even if the type or size was wrong.
	return result;
}

// Starts the download of a file that is an attribute of a message, whose details have come, into a buffer of `size` bytes. Of `key` only
// the id counts. Returns k_online_wrong_type for a nonfile attribute or a file sent as a path and k_online_unexpected if the name cannot be converted or is
// empty. After the attribute and size checks it returns the result of storage_download_to_memory.
// @retail 0x3a87b3
HRESULT c_client::messages_download_file(s_message_task *task, word key, void *buffer, dword size, void *event, s_file_task **out)
{
	s_message_reply *reply;
	dword reply_size;
	dword status;
	qword total, received;
	wchar name[k_wide_file_name];
	if (this == 0)
		return k_online_not_started;
	reply = 0;
	if (task->state != k_task_finished)
		return k_online_busy;
	// the message with its attributes
	HRESULT result = web_request_get_results(&task->request, (byte **)&reply, &reply_size, &received, &total, &status, 0);
	if (FAILED(result))
		goto done;
	result = k_messages_no_attribute;
	if (reply->message.size > 0)
	{
		word count = reply->attributes.count;
		byte *data = (byte *)&reply->attributes.items[count].attribute;
		// look for the attribute; it must be a file that was sent as bytes and fits into the buffer
		for (word i = 0; i < count; i++)
		{
			if (reply->attributes.items[i].attribute.id == (byte)key)
			{
				s_message_attribute *attribute = &reply->attributes.items[i].attribute;
				if (attribute->type != k_attribute_file)
				{
					result = k_online_wrong_type;
					goto done;
				}
				s_named_file *file = (s_named_file *)(data + attribute->offset);
				if (file->flags & k_file_is_path)
				{
					result = k_online_wrong_type;
					goto done;
				}
				if (file->size > size)
				{
					result = k_online_wrong_size;
					goto done;
				}
				if (MultiByteToWideChar(0, 0, file->name, -1, name, k_wide_file_name) <= 1)
				{
					result = k_online_unexpected;
					goto done;
				}
				// bring it from the storage server
				result = storage_download_to_memory(k_facility_message, task->user, name, buffer, size, 0, event, out);
				goto done;
			}
		}
	}
done:
	return result;
}

// Copies the downloaded bytes into the caller's buffer and gives its address, the number of bytes copied and the size of the whole file.
// Returns k_e_insufficient_buffer if the copy is shorter than the file. It also returns errors from the request or a file with the wrong packing.
// @retail 0x3a88c7
HRESULT c_client::messages_download_get_result(s_file_task *task, void **data, dword *size, dword *total)
{
	return storage_download_get_result(task, data, size, total, 0, 0);
}

// Begins a message of a type (k_message_..) with room for `limit` attributes and at first `capacity` bytes for their data, or 128 if `capacity`
// is 0. The types for teams and for competitions need their flag k_message_about_.., and users cannot send k_message_type_7, else
// E_INVALIDARG. Returns k_online_no_memory without memory. `*out` is only set if all is well.
// @retail 0x3a88e3
HRESULT c_client::messages_draft_new(byte type, word limit, word capacity, qword context, dword flags, word minutes, s_draft **out)
{
	HRESULT result;
	s_draft *draft = 0;
	if (this == 0)
		return k_online_not_started;
	// may a user send this type, and are its flags right? Equal cases are written apart only for the compiler
	switch (type)
	{
	case k_message_from_title:
		result = 0;
		break;
	case k_message_friend_request:
		result = 0;
		break;
	case k_message_game_invite:
		result = 0;
		break;
	case k_message_team_recruit:
		if (!(flags & k_message_about_team))
		{
			result = E_INVALIDARG;
			goto done;
		}
		result = 0;
		break;
	case k_message_competition_reminder:
		if (!(flags & k_message_about_competition))
		{
			result = E_INVALIDARG;
			goto done;
		}
		result = 0;
		break;
	case k_message_competition_request:
		if (!(flags & k_message_about_competition))
		{
			result = E_INVALIDARG;
			goto done;
		}
		result = 0;
		break;
	case k_message_type_7:
		result = E_INVALIDARG;
		goto done;
	default:
		result = 0;
		break;
	}
	// an empty message
	draft = (s_draft *)memory_allocate(limit * sizeof(s_message_attribute) + k_draft_head, k_tag_draft);
	if (draft == 0)
	{
		result = k_online_no_memory;
		goto done;
	}
	draft->context = context;
	draft->flags = flags;
	draft->task = 0;
	draft->uploaded = 0;
	if (capacity > 0)
		draft->capacity = capacity;
	else
		draft->capacity = k_default_capacity;
	draft->data = (byte *)memory_allocate(draft->capacity, k_tag_draft);
	if (draft->data == 0)
	{
		result = k_online_no_memory;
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
done:               // Validation and allocation errors leave no draft for the caller.
	if (FAILED(result))
	{
		if (draft != 0)
			memory_free(draft, k_friends_body_tag);    // as in the original: a wrong tag, which matters only to a title that counts memory by tags
	}
exit:               // A complete draft skips cleanup because the caller owns it.
	return result;
}

// Frees a message to send. Returns 0, or k_online_not_started.
// @retail 0x3a89dd
HRESULT c_client::messages_draft_free(s_draft *draft)
{
	if (this == 0)
		return k_online_not_started;
	if (draft->data != 0)
		memory_free(draft->data, k_tag_draft);
	memory_free(draft, k_tag_draft);
	return 0;
}

// Adds an attribute to a message. A text must end with 0, and `value_size` is its size in bytes with that. Files are only noted here and
// stored when the message is sent, so the bytes of a file must stay where they are; with the flag k_file_is_path `value` is a path,
// which is copied. A file as bytes must not be empty: later a size of 0 means that there is a path. The memory for the data grows as needed.
// Returns k_messages_too_large if the memory has to grow and the list and the data would have more than 4 KB then, k_online_wrong_size for
// more than 16 files, k_online_no_memory without memory.
//
// Some mistakes of the title are not caught. As in the original the 4 KB are only looked at when the memory has to grow: a message that
// was begun with a larger `capacity` can have more, and the library of the receiver then refuses it. As in the original three more things
// are not tested. The attribute count must fit the announced count. The size of a
// value must fit in a word, including the length word for text and plain bytes. A path must fit its field or it is cut and has no zero.
// A file counts in `upload_count` even if there was no room for its description.
// @retail 0x3a8a17
HRESULT c_client::messages_draft_set(s_draft *draft, word key, dword value_size, const void *value, dword flags)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	word size = 0;
	const void *source;
	s_attached_file file;
	s_message_attribute *item = &draft->attributes.items[draft->attributes.count].attribute;
	*(word *)item = key;

	// a small value goes into the entry; of the others this gives the size and the source
	switch ((byte)(key >> 8))
	{
	case k_attribute_nothing:
		item->offset = 0;
		break;
	case k_attribute_byte:
		item->offset = 0;
		*(byte *)&item->offset = *(byte *)value;
		break;
	case k_attribute_word:
		item->offset = *(word *)value;
		break;
	case k_attribute_dword:
	case k_attribute_dword_11:
		size = 4;
		source = value;
		break;
	case k_attribute_text:
	{
		int length = wcslen((const wchar *)value) + 1;
		size = WideCharToMultiByte(CP_UTF8, 0, (const wchar *)value, length, 0, 0, 0, 0) + k_size_field;
		source = value;
		break;
	}
	case k_attribute_qword:
	case k_attribute_qword_7:
		size = 8;
		source = value;
		break;
	case k_attribute_blob:
		size = value_size + k_size_field;
		source = value;
		goto check;
	case k_attribute_file:
		// notes the file for the upload; the value of the attribute describes it, and gets the name when the message is sent
		if (draft->upload_count >= k_most_files)
		{
			result = k_online_wrong_size;
			goto done;
		}
		draft->uploads[draft->upload_count].task = 0;
		draft->uploads[draft->upload_count].attribute = draft->attributes.count;
		if (flags & k_file_is_path)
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
		file.name_length = k_file_name_size;
		size = sizeof(s_attached_file) + k_file_name_size;
		source = 0;
		break;
	case k_attribute_bool:
		item->offset = 0;
		if (*(long *)value != 0)
			*(byte *)&item->offset = 1;
		else
			*(byte *)&item->offset = 0;
		break;
	}
check:              // A blob joins the other values here once its size is known.
	if (size > 0)
	{
		// more memory if it does not fit
		word left = draft->capacity - draft->attributes.used;
		if (left < size)
		{
			word capacity = draft->capacity - left + size;
			if (capacity + ATTRIBUTE_LIST_SIZE(draft->attributes.count + 1) > k_most_details)   // with this attribute
			{
				result = k_messages_too_large;
				goto done;
			}
			byte *data = (byte *)memory_allocate(capacity, k_tag_draft);
			if (data == 0)
			{
				result = k_online_no_memory;
				goto done;
			}
			memcpy(data, draft->data, draft->attributes.used);
			memory_free(draft->data, k_tag_draft);
			draft->data = data;
			draft->capacity = capacity;
		}

		// the value itself goes after those that are there
		word offset = draft->attributes.used;
		item->offset = offset;
		switch (item->type)
		{
		case k_attribute_text:
		{
			byte *to = draft->data + offset;
			*(word *)to = size - k_size_field;
			// WideCharToMultiByte reads value_size / 2 wide characters. The space it is given includes the size word.
			WideCharToMultiByte(CP_UTF8, 0, (const wchar *)source, value_size >> 1, (char *)to + k_size_field, size, 0, 0);
			break;
		}
		case k_attribute_blob:
		{
			byte *to = draft->data + offset;
			*(word *)to = (word)value_size;
			memcpy(to + k_size_field, source, (word)value_size);
			break;
		}
		case k_attribute_file:
			*(s_attached_file *)(draft->data + offset) = file;
			break;
		default:
			memcpy(draft->data + offset, source, size);
			break;
		}
	}
	// the entry counts from here on
	draft->attributes.count++;
	draft->attributes.used += size;
	result = 0;
done:               // File limits and allocation errors leave the new entry out of the count.
	return result;
}

// Reads back an attribute of a message to send. Sizes and texts that do not fit follow messages_get_attribute. A missing id or a wrong type
// gives the same error but leaves `*value_size` alone.
//
// For a file it gives the bytes, or the path if the size is 0, as it is for a file that was named by a path. As in the original a file that
// is stored already, which happens while the message is sent, is not found among the uploads anymore: nothing sets `source` and `length`
// then, so that it is left to chance what is copied and how much.
// @retail 0x3a8cfa
HRESULT c_client::messages_draft_get(s_draft *draft, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	dword file_flags = 0;
	word count = draft->attributes.count;
	s_message_attribute *attribute = &draft->attributes.items[0].attribute;
	// Stop at the first matching ID, even if its type differs from the one requested.
	for (word i = 0; i < count; attribute++, i++)
	{
		if (attribute->id == (byte)key)
		{
			word type = attribute->type;
			if ((byte)type != (byte)(key >> 8))
			{
				result = k_online_wrong_type;
				goto done;
			}
			// where the value is and how long it is, by the type, as in messages_get_attribute but for a file; `source` 0: nothing to copy anymore
			const void *source;
			dword length;
			long flag;
			switch ((byte)type)
			{
			VALUE_CASES(draft->data)
			case k_attribute_file:
			{
				// the note about the file, which knows its attribute by the place in the list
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
			case k_attribute_bool:
				flag = *(byte *)&attribute->offset != 0;
				length = 4;
				source = &flag;
				break;
			default:
				source = 0;
				length = 0;
				break;
			}
			// copies it if it fits
			if (size >= length)
			{
				if (source != 0)
					memcpy(value, source, length);
				result = 0;
			}
			else
				result = k_online_wrong_size;
			if (value_size != 0)
				*value_size = length;
			if (value_flags != 0)
				*value_flags = file_flags;
			goto done;
		}
	}
	result = k_messages_no_attribute;
done:               // A match skips the missing attribute error even when the value did not fit.
	return result;
}

// Returns the context supplied when the draft was created. It can identify a team or a competition, or be 0 for a game invitation.
// @retail 0x3a9010
qword c_client::messages_draft_get_context(s_draft *draft)
{
	return draft->context;
}

// Returns the flags of a message to send. Its address in the original is that of message_task_get_user, see xonline_lib.h.
dword c_client::messages_draft_get_flags(s_draft *draft)
{
	return draft->flags;
}

// Returns how many attributes of the announced number are still open.
// @retail 0x3a901d
word c_client::messages_draft_free_places(s_draft *draft)
{
	return draft->limit - draft->attributes.count;
}

// Lets the task free the message that it sends, from now on.
// @retail 0x3a9033
void c_client::messages_draft_hand_over(s_message_task *task)
{
	task->draft->flags |= k_draft_of_library;
}

// Returns the size of the attributes in bytes as they are sent, 0 if there are none.
// @retail 0x3a9044
word c_client::messages_draft_size(s_draft *draft)
{
	word size;
	if (draft->attributes.count > 0)
	{
		size = ATTRIBUTE_LIST_SIZE(draft->attributes.count);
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
		word header = ATTRIBUTE_LIST_SIZE(draft->attributes.count);
		memcpy(out, &draft->attributes, header);
		memcpy(out + header, draft->data, draft->attributes.used);
	}
}
