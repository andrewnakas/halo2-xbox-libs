// Online library: searches at the query server: attributes packed, results unpacked.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern s_service_name g_online_query_service;

// Frees the message and the answer of a search.
// @retail 0x3afd7c
void c_client::query_free(s_service_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, 0x56);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		memory_free(task->reply, 0x57);
		task->reply = 0;
	}
}

// The size of the results in memory, for a number of rows with these columns.
// @retail 0x3afdbb
dword c_client::query_results_size(dword rows, dword count, const s_query_column *columns)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		switch (columns[i].id & QUERY_TYPE)
		{
		case QUERY_NUMBER:
			size += 8;
			break;
		case QUERY_TEXT:
			size += columns[i].size * 2;
			break;
		case QUERY_BYTES:
			size += columns[i].size + 2;
			break;
		}
	}
	return size * rows;
}

// Writes the values to search for into the message: number, length, bytes; texts as UTF-8.
// @retail 0x3afe14
dword c_client::query_pack_attributes(byte *out, dword count, const s_query_attribute *attributes, dword *written)
{
	byte *start = out;
	*written = count;
	for (dword i = 0; i < count; i++)
	{
		dword id = attributes[i].id;
		switch (id & QUERY_TYPE)
		{
		case QUERY_NUMBER:
			*(dword *)out = id;
			out += 4;
			*(dword *)out = 8;
			out += 4;
			*(qword *)out = attributes[i].value;
			out += 8;
			break;
		case QUERY_TEXT:
		{
			dword size = WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), 0, 0, 0, 0);
			*(dword *)out = attributes[i].id;
			out += 4;
			*(dword *)out = size;
			out += 4;
			WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), (char *)out, size, 0, 0);
			out += size;
			break;
		}
		case QUERY_BYTES:
			*(dword *)out = id;
			out += 4;
			*(dword *)out = attributes[i].size;
			out += 4;
			if (attributes[i].data != 0)
			{
				memcpy(out, attributes[i].data, attributes[i].size);
				out += attributes[i].size;
			}
			break;
		case QUERY_NULL:
			(*written)--;
			break;
		}
	}
	return out - start;
}

// The size of these values in the message.
// @retail 0x3aff20
dword c_client::query_attributes_size(dword count, const s_query_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		size += 8;
		switch (attributes[i].id & QUERY_TYPE)
		{
		case QUERY_NUMBER:
			size += 8;
			break;
		case QUERY_TEXT:
			size += WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), 0, 0, 0, 0);
			break;
		case QUERY_BYTES:
			size += attributes[i].size;
			break;
		}
	}
	return size;
}

// Starts a search.
// @retail 0x3aff8b
HRESULT c_client::query_start(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_query_column *columns, dword count, const s_query_attribute *attributes, void *event, s_search_task **out)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_search_task *task = (s_search_task *)memory_allocate_cleared(sizeof(s_search_task), 0x8055);
	if (task == 0)
		result = E_OUTOFMEMORY;
	else
	{
		task->tag = 0x8055;
		dword columns_size = column_count * sizeof(s_query_column);
		task->body_size = query_attributes_size(count, attributes) + columns_size + 0x1c;
		s_search_body *body = (s_search_body *)memory_allocate_cleared(task->body_size, 0x56);
		body->title_id = title_id;
		body->field_4 = field_4;
		body->field_8 = field_8;
		body->field_c = field_c;
		body->rows = rows;
		body->column_count = column_count;
		memcpy(body->columns, columns, columns_size);
		query_pack_attributes((byte *)&body->columns[column_count], count, attributes, &body->attribute_count);
		task->reply_size = query_results_size(rows, column_count, columns) + rows * column_count * 8 + 12;
		task->reply_size = (task->reply_size > 0x200 ? task->reply_size : 0x200) + 300;
		s_search_reply *reply = (s_search_reply *)memory_allocate_cleared(task->reply_size, 0x57);
		service_task_init(task, &g_online_query_service, event);
		task->reply = reply;
		task->body = body;
		task->close = &c_client::query_free;
		*out = task;
	}
	return result;
}

// Unpacks the rows of the answer into the buffer of the title. Too small a buffer only gives the size that is needed.
// @retail 0x3b00d5
HRESULT c_client::query_get_results(s_search_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_search_body *body = (s_search_body *)task->body;
	dword needed = query_results_size(body->rows, body->column_count, body->columns);
	if (*size < needed)
	{
		*size = needed;
		return E_BUFFER_TOO_SMALL;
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
		const byte *data = ((s_search_reply *)task->reply)->data;
		byte *to = out;
		for (dword i = 0; i < reply->rows; i++)
		{
			for (dword j = 0; j < body->column_count; j++)
			{
				data += 4;
				dword length = *(dword *)data;
				data += 4;
				switch (body->columns[j].id & QUERY_TYPE)
				{
				case QUERY_NUMBER:
					*(qword *)to = *(qword *)data;
					data += 8;
					to += 8;
					break;
				case QUERY_TEXT:
					MultiByteToWideChar(CP_UTF8, 0, (const char *)data, length, (wchar *)to, body->columns[j].size);
					data += length;
					to += body->columns[j].size * 2;
					break;
				case QUERY_BYTES:
					*(word *)to = (word)length;
					to += 2;
					memcpy(to, data, length < body->columns[j].size ? length : body->columns[j].size);
					to += body->columns[j].size;
					data += length;
					break;
				}
			}
		}
	}
	return task->result;
}

// Public entry: starts a search.
// @retail 0x3b0254
HRESULT __stdcall XOnlineQuerySearch(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_query_column *columns, dword count, const s_query_attribute *attributes, void *event, s_search_task **out)
{
	return g_online_client->query_start(field_4, field_8, field_c, rows, column_count, columns, count, attributes, event, out);
}

// Public entry: the rows that were found.
// @retail 0x3b0263
HRESULT __stdcall XOnlineQuerySearchGetResults(s_search_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	return g_online_client->query_get_results(task, total, rows, size, out);
}
