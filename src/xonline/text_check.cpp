// Online library: asks the server whether texts are allowed. teams_requests.cpp does that with the texts of a new team: text_check_start,
// then task_continue until the task has ended, then text_check_get_results.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

// s_text_check.state
#define k_check_runs      0
#define k_check_over      1

#define k_task_head_size  offsetof(s_text_check, data)   // bytes of an s_text_check in front of data
#define k_request_head    8       // bytes of an s_text_check_request in front of the texts

#pragma pack(push, 4)
struct s_text_check
{
	text_check_callback run;            // 0x0
	void (c_client::*cleanup)(s_text_check *);
	void *event;                  // 0x8
	dword state;                  // 0xc: k_check_..
	s_request request;            // 0x10
	dword request_open;           // 0x160: has to be closed
	word count;                   // 0x164: of the texts
	word pad_166;
	byte data[1];                 // 0x168: the request, then room for the reply
};
CHECK_SIZE(s_text_check, 0x16c);

struct s_text_check_request             // what goes to the server
{
	dword title_id;
	word language;                // 0x4
	word count;                   // 0x6
	byte texts[1];                // 0x8: each one: its length with the zero (2 bytes), then the text in UTF-8 with a zero
};
CHECK_SIZE(s_text_check_request, 0xc);
#pragma pack(pop)

#pragma pack(push, 2)
struct s_text_check_answer              // what comes back
{
	word count;
	HRESULT results[1];           // 0x2: for each text; an error: it is refused
};
CHECK_SIZE(s_text_check_answer, 6);
#pragma pack(pop)

extern const char *g_online_text_check_path;

// Gives a result for each text, below 0 = refused; `results` has room for as many as were asked for. Returns k_online_busy while the task
// runs, its error if it has failed, 0 if all texts are allowed, k_check_refused if not. The number of texts that the caller gives is not used.
// @retail 0x3a596e
HRESULT c_client::text_check_get_results(s_text_check *task, long, HRESULT *results)
{
	if (this == 0)
		return k_online_not_started;
	if (task->state != k_check_over)
		return k_online_busy;

	s_text_check_answer *answer;
	dword size;
	qword received, total;
	dword status;
	HRESULT result = web_request_get_results(&task->request, (byte **)&answer, &size, &received, &total, &status, 0);
	if (SUCCEEDED(result))
	{
		memcpy(results, answer->results, answer->count * sizeof(HRESULT));
		if (result == k_online_done)
			result = 0;
	}
	return result;
}

// Ends the request and frees the task (cleanup function of the task).
// @retail 0x3a59e0
void c_client::text_check_free(s_text_check *task)
{
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	memory_free(task, k_text_check_tag);
}

// Waits for the reply. Returns 0 while the request runs, then k_online_done if all texts are allowed, k_check_refused if one is not,
// k_online_bad_reply if the answer does not fit, or the error of the request, or if it has none k_online_unexpected if there is no answer or
// its status is not 200.
// @retail 0x3a5a13
HRESULT c_client::text_check_continue(s_text_check *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_check_runs:
		// wait for the answer
		result = task_continue(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			s_text_check_answer *answer;
			dword size;
			qword received, total;
			dword status;
			result = web_request_get_results(&task->request, (byte **)&answer, &size, &received, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				if (answer != 0 && status == k_http_ok)
				{
					if (size < sizeof(answer->count))
						result = k_online_bad_reply;
					else
					{
						// it must have one result for each text
						word count = answer->count;
						if (count != task->count || size < count * sizeof(HRESULT) + sizeof(answer->count))
							result = k_online_bad_reply;
						else
						{
							// one text that is not allowed is enough
							result = k_online_done;
							for (word i = 0; i < count; i++)
								if (FAILED(answer->results[i]))
								{
									result = k_check_refused;
									break;
								}
						}
					}
				}
				else
					result = k_online_unexpected;
			}
		}
		task->request.result = result;
		task->state = k_check_over;
		break;
	case k_check_over:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Allocates memory for the task, its request and its reply, in one block; sizes in bytes. Fills in the task and says where request and reply
// are. Fails with E_OUTOFMEMORY.
// @retail 0x3a5aea
HRESULT c_client::text_check_allocate(word count, dword request_size, dword reply_size, text_check_callback run, void *event, s_text_check **out,
	void **request, void **reply)
{
	*out = (s_text_check *)memory_allocate(request_size + reply_size + k_task_head_size, k_text_check_tag);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::text_check_free;
	(*out)->event = event;
	(*out)->state = k_check_over;       // until the request is made
	memset(&(*out)->request, 0, sizeof(s_request));
	(*out)->request_open = 0;
	(*out)->count = count;
	*request = (*out)->data;
	*reply = (byte *)*request + request_size;
	return 0;
}

// Starts to ask the server whether `count` texts are allowed. `language` is passed on. Fails with E_OUTOFMEMORY or the error of
// web_request_init; then *out is 0. Without a client it returns k_online_not_started and leaves *out alone.
// @retail 0x3a5b82
HRESULT c_client::text_check_start(word count, const wchar **texts, word language, void *event, s_text_check **out)
{
	if (this == 0)
		return k_online_not_started;

	s_text_check *task;
	s_text_check_request *request;
	byte *reply;
	dword size = 0;
	word i;
	for (i = 0; i < count; i++)
		size += WideCharToMultiByte(CP_UTF8, 0, texts[i], -1, 0, 0, 0, 0);
	*out = 0;
	size += count * sizeof(word) + k_request_head;                            // each text has its length in front
	dword reply_size = count * sizeof(HRESULT) + k_answer_room + sizeof(word);   // the results have their number in front
	HRESULT result = text_check_allocate(count, size, reply_size, &c_client::text_check_continue, event, &task, (void **)&request, (void **)&reply);
	if (SUCCEEDED(result))
	{
		request->title_id = title_id;
		request->language = language;
		request->count = count;
		byte *text = request->texts;
		dword left = size - k_request_head;
		for (i = 0; i < count; i++)
		{
			left -= sizeof(word);
			int length = WideCharToMultiByte(CP_UTF8, 0, texts[i], -1, (char *)text + sizeof(word), left, 0, 0);
			left -= length;
			*(word *)text = (word)length;
			text += length + sizeof(word);
		}
		result = web_request_init(k_service_texts, k_texts_method, g_online_text_check_path, reply, reply_size, 0, 0, (const byte *)request,
			size, k_request_timeout, event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = k_check_runs;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		text_check_free(task);
	return result;
}
