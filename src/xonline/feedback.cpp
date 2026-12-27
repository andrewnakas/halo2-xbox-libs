// Online library: feedback about other users. Begin with feedback_send, which makes a task and sends the message; feedback_run
// waits for the answer. What was sent already is remembered for each player. What the numbers of the kinds mean does not show here.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define FEEDBACK_HEAD 0x16                   // size of the message without its text
#define FEEDBACK_ANSWER_SIZE 0x9c            // room for the answer
#define FEEDBACK_TAG 0x37                    // tags of the memory blocks
#define FEEDBACK_TASK_TAG 0x8036
#define SENT_USERS 20                        // are remembered for each user
#define MOST_TEXT 255                        // bytes of UTF-8

#pragma pack(push, 1)
struct s_feedback                 // the message
{
	qword from;
	qword about;                  // 0x8
	dword title_id;               // 0x10
	byte kind;                    // 0x14
	byte length;                  // 0x15: of the text
	char text[1];                 // 0x16: UTF-8
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_feedback_text { const wchar *text; };   // 0 = without a text

struct s_feedback_task            // 0x18 bytes
{
	HRESULT (c_client::*run)(s_feedback_task *);
	void (c_client::*cleanup)(s_feedback_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword status;                 // 0x10: HTTP status
	s_feedback *body;             // 0x14
};
#pragma pack(pop)

// Forgets about whom a player has sent feedback. Always 0.
// @retail 0x3b8c8c
HRESULT c_client::feedback_forget_sent(long player)
{
	sent_lists[player].next = 0;
	for (dword i = 0; i < SENT_USERS; i++)
	{
		sent_lists[player].sent[i].id = 0;
		sent_lists[player].sent[i].kinds = 0;
	}
	return 0;
}

// Notes that a player sends feedback of this kind about a user; 0 if he did so before. The last 20 users are remembered, and
// for each a byte of kinds, so that kinds above 7 always count as new.
// @retail 0x3b8cbb
long c_client::feedback_note_sent(long player, s_user_id about, dword kind)
{
	dword i;
	for (i = 0; i < SENT_USERS; i++)
		if (sent_lists[player].sent[i].id == about.id)
			break;
	if (i == SENT_USERS)
	{
		i = sent_lists[player].next;
		sent_lists[player].sent[i].id = about.id;
		sent_lists[player].sent[i].kinds = 0;
		sent_lists[player].next = (byte)(sent_lists[player].next + 1) % SENT_USERS;
	}
	if (i < SENT_USERS && (sent_lists[player].sent[i].kinds & (1 << kind)))
		return 0;
	sent_lists[player].sent[i].kinds |= 1 << kind;
	return 1;
}

// Run: waits for the web request. 0 while it is under way, ONLINE_DONE at the end or if there was nothing to send. E_FAIL if there is
// no answer or its status is not 200.
// @retail 0x3b8d80
HRESULT c_client::feedback_run(s_feedback_task *task)
{
	HRESULT result;
	if (task->request == 0)
	{
		result = ONLINE_DONE;
		goto done;
	}
	result = task_continue(task->request);
	if (result != 0)
	{
		if (SUCCEEDED(result))
		{
			byte *data = 0;
			dword size = 0;
			dword status = 0;
			qword done, total;
			result = web_request_get_results(task->request, &data, &size, &done, &total, &status, 0);
			task->status = status;
			if (data == 0 || status != HTTP_OK)
				result = E_FAIL;
		}
		if (task->request != 0)
		{
			task_close(task->request);
			task->request = 0;
		}
		if (FAILED(result))
			goto done;
	}
	if (result != ONLINE_DONE)
		result = 0;
done:
	return result;
}

// Clean-up of the task: gives up the request if it is still under way, and frees the message and the task.
// @retail 0x3b8e19
void c_client::feedback_end(s_feedback_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
	if (task->body != 0)
		memory_free(task->body, FEEDBACK_TAG);
	memory_free(task, FEEDBACK_TASK_TAG);
}

// Makes the task with memory for its message of `size` bytes, or without one if that is 0. E_OUTOFMEMORY without memory. If only that
// for the message is missing the task is freed, but `*out` still points at it, and feedback_send closes it once more: a mistake of
// the original.
// @retail 0x3b8e55
HRESULT c_client::feedback_make_task(s_feedback_task **out, dword size, void *event)
{
	HRESULT result = 0;
	*out = (s_feedback_task *)memory_allocate_cleared(sizeof(s_feedback_task), FEEDBACK_TASK_TAG);
	if (*out == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	task_init(*out);
	(*out)->run = &c_client::feedback_run;
	(*out)->cleanup = &c_client::feedback_end;
	(*out)->event = event;
	(*out)->body = 0;
	if (size > 0)
	{
		(*out)->body = (s_feedback *)memory_allocate_cleared(size, FEEDBACK_TAG);
		if ((*out)->body == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
	}
	(*out)->request = 0;
	(*out)->status = 0;
	goto done;
failed:
	if (*out != 0)
	{
		if ((*out)->body != 0)
			memory_free((*out)->body, FEEDBACK_TAG);
		memory_free(*out, FEEDBACK_TASK_TAG);
	}
done:
	return result;
}

// Sends feedback about a user, with a text of up to 255 bytes of UTF-8, or without one. What was sent before is not sent again; the
// task is then finished at once. An error if there is no memory or if the request cannot be started; the feedback counts as sent
// all the same.
// @retail 0x3b8efe
HRESULT c_client::feedback_send(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0;
	dword length = 0;
	s_feedback_task *task = 0;
	*out = 0;
	if (feedback_note_sent(player, about, kind) == 1)
	{
		size = FEEDBACK_HEAD;
		if (text->text != 0)
		{
			length = WideCharToMultiByte(CP_UTF8, 0, text->text, lstrlenW(text->text) + 1, 0, 0, 0, 0);
			if (length > MOST_TEXT)
				length = MOST_TEXT;
			size = length + FEEDBACK_HEAD;
		}
	}
	result = feedback_make_task(&task, size, event);
	if (FAILED(result))
		goto failed;
	if (size == 0)
		function_2d61cb(event);
	else
	{
		s_feedback *body = task->body;
		body->title_id = title_id;
		body->from = online_users[player].id;
		body->about = about.id;
		body->kind = (byte)kind;
		body->length = 0;
		if (text->text != 0)
		{
			int count = wcslen(text->text) + 1;
			body->length = (byte)length;
			WideCharToMultiByte(CP_UTF8, 0, text->text, count, body->text, length, 0, 0);
		}
		dword reply_size = FEEDBACK_ANSWER_SIZE;
		result = web_request_send(SERVICE_FEEDBACK, 0, "/fbserver/fbserver.ashx", 0, &reply_size, 0, 0, (const byte *)task->body, size, REQUEST_TIMEOUT, event, 0, &task->request);
	}
	if (SUCCEEDED(result))
	{
		*out = task;
		goto done;
	}
failed:
	if (task != 0)
		task_close(task);
done:
	return result;
}
