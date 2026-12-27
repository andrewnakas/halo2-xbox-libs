// Online library: asks the server whether texts such as the names of a team are allowed.
// @flags /O1 /Oi
#include "xonline_lib.h"

#pragma pack(push, 4)
struct s_name_task
{
	name_callback run;            // 0x0
	void (c_client::*cleanup)(s_name_task *);
	void *event;                  // 0x8
	dword state;                  // 0xc: 0 the request runs, 1 it is over
	s_request request;            // 0x10
	dword request_open;           // 0x160: has to be closed
	word count;                   // 0x164: of the names
	word unknown_166;
	byte data[1];                 // 0x168: the request, then room for the reply
};

struct s_name_request { dword title_id; word language; word count; byte names[1]; }; // each name: its length (2 bytes), then the text in UTF-8
#pragma pack(pop)

extern const char *g_online_text_check_path;

// A result for each text.
// @retail 0x3a596e
HRESULT c_client::text_check_get_results(s_name_task *task, long, HRESULT *results)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (task->state != 1)
		return ONLINE_BUSY;

	byte *data;
	dword size;
	qword start, end;
	dword status;
	HRESULT result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
	if (SUCCEEDED(result))
	{
		memcpy(results, data + 2, *(word *)data * 4);
		if (result == ONLINE_DONE)
			result = 0;
	}
	return result;
}

// @retail 0x3a59e0
void c_client::text_check_free(s_name_task *task)
{
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	memory_free(task, 0xa7);
}

// Waits for the reply. The result is 1 if one of the texts was refused.
// @retail 0x3a5a13
HRESULT c_client::text_check_continue(s_name_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = task_continue(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			byte *data;
			dword size;
			qword start, end;
			dword status;
			result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == 200)
				{
					if (size < 2)
						result = ONLINE_BAD_REPLY;
					else
					{
						word count = *(word *)data;
						if (count != task->count || size < count * sizeof(long) + 2)
							result = ONLINE_BAD_REPLY;
						else
						{
							result = ONLINE_DONE;
							for (word i = 0; i < count; i++)
								if (((long *)(data + 2))[i] < 0)
								{
									result = 1;
									break;
								}
						}
					}
				}
				else
					result = ONLINE_UNEXPECTED;
			}
		}
		task->request.result = result;
		task->state = 1;
		break;
	case 1:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Memory for the task, its request and its reply, in one block.
// @retail 0x3a5aea
HRESULT c_client::text_check_allocate(word count, dword request_size, dword reply_size, name_callback run, void *event, s_name_task **out, void **request, void **reply)
{
	*out = (s_name_task *)memory_allocate(request_size + reply_size + 0x168, 0xa7);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::text_check_free;
	(*out)->event = event;
	(*out)->state = 1;
	memset(&(*out)->request, 0, sizeof(s_request));
	(*out)->request_open = 0;
	(*out)->count = count;
	*request = (*out)->data;
	*reply = (byte *)*request + request_size;
	return 0;
}

// Asks the server whether texts, such as the name of a team, are allowed.
// @retail 0x3a5b82
HRESULT c_client::text_check_start(word count, const wchar **names, word language, void *event, s_name_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;

	s_name_task *task;
	s_name_request *request;
	byte *reply;
	dword size = 0;
	word i;
	for (i = 0; i < count; i++)
		size += WideCharToMultiByte(CP_UTF8, 0, names[i], -1, 0, 0, 0, 0);
	*out = 0;
	size += count * 2 + 8;
	dword reply_size = count * 4 + 0x102;
	HRESULT result = text_check_allocate(count, size, reply_size, &c_client::text_check_continue, event, &task, (void **)&request, (void **)&reply);
	if (SUCCEEDED(result))
	{
		request->title_id = title_id;
		request->language = language;
		request->count = count;
		byte *name = request->names;
		dword left = size - 8;
		for (i = 0; i < count; i++)
		{
			left -= 2;
			int length = WideCharToMultiByte(CP_UTF8, 0, names[i], -1, (char *)name + 2, left, 0, 0);
			left -= length;
			*(word *)name = (word)length;
			name += length + 2;
		}
		result = web_request_init(SERVICE_TEXTS, 0, g_online_text_check_path, reply, reply_size, 0, 0, (const byte *)request, size, 30000, event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = 0;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		text_check_free(task);
	return result;
}
