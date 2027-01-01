// Online library: feedback about other users. feedback_send makes a task. What was sent already is remembered for each player.
// feedback_run waits for the answer or ends at once for a known user and kind. What the numbers of the kinds mean does not show here.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

#define k_feedback_method 0                    // of k_service_feedback
#define k_feedback_head 0x16                   // size of the message without its text
#define k_feedback_answer_size 0x9c            // room for the answer
#define k_feedback_tag 0x37                    // tags of the memory blocks
#define k_feedback_task_tag 0x8036
#define k_most_feedback_text 255                        // bytes of UTF-8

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
CHECK_SIZE(s_feedback, 0x17);
#pragma pack(pop)

#pragma pack(push, 4)
struct s_feedback_text { const wchar *text; };   // 0 = without a text
CHECK_SIZE(s_feedback_text, 0x4);

struct s_feedback_task            // 0x18 bytes
{
	HRESULT (c_client::*run)(s_feedback_task *);
	void (c_client::*cleanup)(s_feedback_task *);
	void *event;                  // 0x8
	s_request *request;           // 0xc
	dword status;                 // 0x10: HTTP status
	s_feedback *body;             // 0x14
};
CHECK_SIZE(s_feedback_task, 0x18);
#pragma pack(pop)

// Forgets about whom a player has sent feedback. Always returns 0.
// @retail 0x3b8c8c
HRESULT c_client::feedback_forget_sent(long player)
{
	sent_lists[player].next = 0;
	for (dword i = 0; i < k_sent_users; i++)
	{
		sent_lists[player].sent[i].id = 0;
		sent_lists[player].sent[i].kinds = 0;
	}
	return 0;
}

// Notes that a player sends feedback of this kind about a user. Returns 1, or 0 if that is noted already. 20 users are remembered, of which the
// one who came in first makes room for a new one, and for each a byte of kinds, so that kinds above 7 always count as new.
// @retail 0x3b8cbb
long c_client::feedback_note_sent(long player, s_user_id about, dword kind)
{
	dword i;
	for (i = 0; i < k_sent_users; i++)
		if (sent_lists[player].sent[i].id == about.id)
			break;
	if (i == k_sent_users)
	{
		i = sent_lists[player].next;
		sent_lists[player].sent[i].id = about.id;
		sent_lists[player].sent[i].kinds = 0;
		sent_lists[player].next = (byte)(sent_lists[player].next + 1) % k_sent_users;
	}
	if (i < k_sent_users && (sent_lists[player].sent[i].kinds & (1 << kind)))
		return 0;
	sent_lists[player].sent[i].kinds |= 1 << kind;
	return 1;
}

// Waits for the feedback request. Returns 0 while it runs and k_online_done on success or if there is nothing to send.
// Returns the request error on failure. After a successful request it gives E_FAIL if the reply buffer pointer is 0 or the HTTP status is other
// than 200. It does not check the number of bytes in the buffer.
// @retail 0x3b8d80
HRESULT c_client::feedback_run(s_feedback_task *task)
{
	HRESULT result;
	if (task->request == 0)
	{
		result = k_online_done;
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
			if (data == 0 || status != k_http_ok)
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
	if (result != k_online_done)
		result = 0;
done:
	return result;
}

// Gives up the request if it is still under way, and frees the message and the task (cleanup function of the task).
// @retail 0x3b8e19
void c_client::feedback_end(s_feedback_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
	if (task->body != 0)
		memory_free(task->body, k_feedback_tag);
	memory_free(task, k_feedback_task_tag);
}

// Makes the task with memory for its message of `size` bytes, or without one if that is 0. Returns E_OUTOFMEMORY without memory. As in the
// original, if only the memory for the message is missing, the task is freed but `*out` still points at it: feedback_send then closes the
// task once more, so that it is freed twice.
// @retail 0x3b8e55
HRESULT c_client::feedback_make_task(s_feedback_task **out, dword size, void *event)
{
	HRESULT result = 0;
	*out = (s_feedback_task *)memory_allocate_cleared(sizeof(s_feedback_task), k_feedback_task_tag);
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
		(*out)->body = (s_feedback *)memory_allocate_cleared(size, k_feedback_tag);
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
			memory_free((*out)->body, k_feedback_tag);
		memory_free(*out, k_feedback_task_tag);
	}
done:
	return result;
}

// Sends feedback about a user. `text` must point to a record. Set text->text to 0 to omit the text.
// The limit is 255 bytes of UTF-8 including the final zero. Longer text is cut at 255 bytes without a final zero.
// Without a client it returns k_online_not_started and leaves *out untouched.
// feedback_note_sent records the feedback before the task is made. If it already knows the feedback, nothing is sent
// and the task ends on its first run. Allocation and request startup errors leave the feedback recorded as sent.
// @retail 0x3b8efe
HRESULT c_client::feedback_send(long player, s_user_id about, dword kind, const s_feedback_text *text, void *event, s_feedback_task **out)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	dword size = 0;
	dword length = 0;
	s_feedback_task *task = 0;
	*out = 0;
	// how large the request gets; 0 = nothing to send
	if (feedback_note_sent(player, about, kind) == 1)
	{
		size = k_feedback_head;
		if (text->text != 0)
		{
			length = WideCharToMultiByte(CP_UTF8, 0, text->text, lstrlenW(text->text) + 1, 0, 0, 0, 0);
			if (length > k_most_feedback_text)
				length = k_most_feedback_text;
			size = length + k_feedback_head;
		}
	}
	// the task
	result = feedback_make_task(&task, size, event);
	if (FAILED(result))
		goto failed;
	if (size == 0)
		SetEvent(event);
	else
	{
		// the request, with the text as UTF-8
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
		dword reply_size = k_feedback_answer_size;
		result = web_request_send(k_service_feedback, k_feedback_method, "/fbserver/fbserver.ashx", 0, &reply_size, 0, 0,
			(const byte *)task->body, size, k_request_timeout, event, k_from_title, &task->request);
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
