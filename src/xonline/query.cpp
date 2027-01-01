// Online library: searches at the query server. query_start sends the columns that are wanted and the values to search for; the task it makes
// is an ordinary service task. query_get_results then copies the rows to the title. The values have the same types as those of
// matchmaking (match.cpp), but another form in the messages: number, length and bytes, each of the first two a dword.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern s_service_name g_online_query_service;      // no other part uses this service

// tags of the memory blocks
#define k_tag_query_body  0x56
#define k_tag_query_reply 0x57
#define k_tag_query_task  0x8055

#define k_least_reply_size 0x200           // bytes
#define k_query_head_room 300              // bytes, for the head of the answer
#define k_reply_head (3 * sizeof(dword))   // bytes of an s_search_reply in front of its rows
#define k_value_head (2 * sizeof(dword))   // bytes of a value in a message in front of its contents: number and length

// Frees the body and the answer of a search.
// @retail 0x3afd7c
void c_client::query_free(s_service_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, k_tag_query_body);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		memory_free(task->reply, k_tag_query_reply);
		task->reply = 0;
	}
}

// Returns the size of the results in the title's memory, in bytes, for a number of rows with these columns; the size of a text column is in
// characters. Without a client the result is the number k_online_not_started.
// @retail 0x3afdbb
dword c_client::query_results_size(dword rows, dword count, const s_query_column *columns)
{
	if (this == 0)
		return k_online_not_started;
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		switch (columns[i].id & k_query_type)
		{
		case k_query_number:
			size += sizeof(qword);
			break;
		case k_query_text:
			size += columns[i].size * sizeof(wchar);
			break;
		case k_query_bytes:
			size += columns[i].size + sizeof(word);
			break;
		}
	}
	return size * rows;
}

// How many bytes a text takes as UTF-8, without a zero at its end.
#define TEXT_SIZE_WITHOUT_ZERO(text) WideCharToMultiByte(CP_UTF8, 0, text, lstrlenW(text), 0, 0, 0, 0)

// Writes the values to search for into the message: number, length, bytes; texts as UTF-8 without a zero. A value k_query_null is left out, so
// *written may be less than count. Of bytes without an address only number and length are written. Returns the size in bytes.
// @retail 0x3afe14
dword c_client::query_pack_attributes(byte *out, dword count, const s_query_attribute *attributes, dword *written)
{
	byte *start = out;
	*written = count;
	for (dword i = 0; i < count; i++)
	{
		dword id = attributes[i].id;
		switch (id & k_query_type)
		{
		case k_query_number:
			*(dword *)out = id;
			out += sizeof(dword);
			*(dword *)out = sizeof(qword);
			out += sizeof(dword);
			*(qword *)out = attributes[i].value;
			out += sizeof(qword);
			break;
		case k_query_text:
		{
			dword size = TEXT_SIZE_WITHOUT_ZERO(attributes[i].text);
			*(dword *)out = attributes[i].id;
			out += sizeof(dword);
			*(dword *)out = size;
			out += sizeof(dword);
			WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), (char *)out, size, 0, 0);
			out += size;
			break;
		}
		case k_query_bytes:
			*(dword *)out = id;
			out += sizeof(dword);
			*(dword *)out = attributes[i].size;
			out += sizeof(dword);
			if (attributes[i].data != 0)
			{
				memcpy(out, attributes[i].data, attributes[i].size);
				out += attributes[i].size;
			}
			break;
		case k_query_null:
			(*written)--;
			break;
		}
	}
	return out - start;
}

// Returns the most bytes that these values take in the message: for a value k_query_null its head is counted, though it is not written.
// @retail 0x3aff20
dword c_client::query_attributes_size(dword count, const s_query_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		size += k_value_head;
		switch (attributes[i].id & k_query_type)
		{
		case k_query_number:
			size += sizeof(qword);
			break;
		case k_query_text:
			size += TEXT_SIZE_WITHOUT_ZERO(attributes[i].text);
			break;
		case k_query_bytes:
			size += attributes[i].size;
			break;
		}
	}
	return size;
}

// Starts a search; it is sent with the first step of the task. `rows` is the most rows that are wanted. What the first three numbers mean to
// the server is not visible here (the game gives 0xaaaa, 1 and 0). Returns E_OUTOFMEMORY without memory for the task. As in the original it
// is not tested whether there is memory for the body and for the answer: without it the search writes to addresses near 0.
// @retail 0x3aff8b
HRESULT c_client::query_start(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_query_column *columns,
	dword count, const s_query_attribute *attributes, void *event, s_search_task **out)
{
	HRESULT result = 0;
	if (this == 0)
		return k_online_not_started;
	s_search_task *task = (s_search_task *)memory_allocate_cleared(sizeof(s_search_task), k_tag_query_task);
	if (task == 0)
		result = E_OUTOFMEMORY;
	else
	{
		task->tag = k_tag_query_task;
		dword columns_size = column_count * sizeof(s_query_column);
		task->body_size = query_attributes_size(count, attributes) + columns_size + sizeof(s_search_body) - sizeof(s_query_column);
		s_search_body *body = (s_search_body *)memory_allocate_cleared(task->body_size, k_tag_query_body);
		body->title_id = title_id;
		body->field_4 = field_4;
		body->field_8 = field_8;
		body->field_c = field_c;
		body->rows = rows;
		body->column_count = column_count;
		memcpy(body->columns, columns, columns_size);
		query_pack_attributes((byte *)&body->columns[column_count], count, attributes, &body->attribute_count);
		task->reply_size = query_results_size(rows, column_count, columns) + rows * column_count * k_value_head + k_reply_head;
		task->reply_size = (task->reply_size > k_least_reply_size ? task->reply_size : k_least_reply_size) + k_query_head_room;
		s_search_reply *reply = (s_search_reply *)memory_allocate_cleared(task->reply_size, k_tag_query_reply);
		service_task_init(task, &g_online_query_service, event);
		task->reply = reply;
		task->body = body;
		task->close = &c_client::query_free;
		*out = task;
	}
	return result;
}

// Copies the rows of the answer into the title's buffer. On entry, *size is the buffer size in bytes. On return it gives
// the space needed for all the rows requested. If the buffer is too small, returns k_e_insufficient_buffer without
// setting *total or *rows, even if the search failed. Without a client it returns k_online_not_started and sets nothing.
// With enough space, a failed search returns its error and sets *rows to 0. It leaves *total unchanged.
// On success, *total is the number of rows the server finds and *rows is the number in the answer.
//
// The rows follow one another, and in each the columns in their order: a number takes 8 bytes, a text its column with zeros after it (none if it
// fills the column), bytes their column with a word for the length in front. Bytes that are cut to their column keep their full length in the word,
// as far as it fits into 16 bits. The lengths in the answer are not tested here.
// @retail 0x3b00d5
HRESULT c_client::query_get_results(s_search_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	if (this == 0)
		return k_online_not_started;
	s_search_body *body = (s_search_body *)task->body;
	dword needed = query_results_size(body->rows, body->column_count, body->columns);
	if (*size < needed)
	{
		*size = needed;
		return k_e_insufficient_buffer;
	}
	*size = needed;
	memset(out, 0, needed);
	if (FAILED(task->result))
		*rows = 0;
	else
	{
		s_search_reply *reply = (s_search_reply *)task->reply;
		*total = reply->total;
		*rows = reply->rows;
		const byte *from = ((s_search_reply *)task->reply)->data;
		byte *to = out;
		for (dword i = 0; i < reply->rows; i++)
		{
			for (dword j = 0; j < body->column_count; j++)
			{
				from += sizeof(dword);            // not looked at; presumably the number of the column
				dword length = *(dword *)from;
				from += sizeof(dword);
				switch (body->columns[j].id & k_query_type)
				{
				case k_query_number:
					*(qword *)to = *(qword *)from;
					from += sizeof(qword);
					to += sizeof(qword);
					break;
				case k_query_text:
					MultiByteToWideChar(CP_UTF8, 0, (const char *)from, length, (wchar *)to, body->columns[j].size);
					from += length;
					to += body->columns[j].size * sizeof(wchar);
					break;
				case k_query_bytes:
					*(word *)to = (word)length;
					to += sizeof(word);
					memcpy(to, from, length < body->columns[j].size ? length : body->columns[j].size);
					to += body->columns[j].size;
					from += length;
					break;
				}
			}
		}
	}
	return task->result;
}

// Starts a query with the requested columns, search attributes and row limit. See query_start.
// @retail 0x3b0254
extern "C" HRESULT __stdcall XOnlineQuerySearch(dword field_4, dword field_8, dword field_c, dword rows, dword column_count,
	const s_query_column *columns,
	dword count, const s_query_attribute *attributes, void *event, s_search_task **out)
{
	return g_online_client->query_start(field_4, field_8, field_c, rows, column_count, columns, count, attributes, event, out);
}

// Copies the rows that were found into the buffer of the title, see query_get_results (public entry).
// @retail 0x3b0263
extern "C" HRESULT __stdcall XOnlineQuerySearchGetResults(s_search_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	return g_online_client->query_get_results(task, total, rows, size, out);
}
