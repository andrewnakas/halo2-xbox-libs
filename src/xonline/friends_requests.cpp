// Online library: friends: messages to the presence servers, their list in a task, and the end of the tasks.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#pragma pack(push, 1)
struct s_news_request             // 0x34 bytes: asks for one kind of news about the friends of a user
{
	dword message;
	dword size;
	dword sequence;               // 0x8
	byte address[20];             // 0xc
	qword user_id;                // 0x20
	word kind;                    // 0x28: 0 and 1 changes of the list, 2 states, 3 invitations, 4 answers to invitations
	dword field_2a;
	word field_2e;
	dword field_30;
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_presence_reply           // what friends_request_run copies; nothing in the game asks for it
{
	byte unknown_00[0x28];
	dword field_28;
	dword field_2c;
	dword field_30;
	dword field_34[9];
	dword field_58;
	dword field_5c;
	dword field_60[4];
};

struct s_reply_copy
{
	byte unknown_00[0xc];
	dword field_c;
	dword field_10;
	dword field_14;
	dword field_18[9];
	dword field_3c;
	dword field_40;
	dword field_44[4];
};
#pragma pack(pop)

// The next notification for a user.
// @retail 0x3b4763
long c_client::notification_get(long player, long out, long flags)
{
	if (this == 0)
		return 0;
	return events.events_get_notice(player, (s_notice *)out, (dword *)flags);
}

// Asks the notification server for one kind of news about the friends of a user.
// @retail 0x3b4777
HRESULT c_client::friends_fetch_news(long player, word kind, s_friends_task *task)
{
	HRESULT result;
	s_open_request *item = 0;
	if (task->body != 0 && task->body_size == sizeof(s_news_request) && task->answer != 0)
	{
		item = (s_open_request *)heap_allocate(sizeof(s_open_request), OPEN_REQUEST_TAG);
		if (item == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
		item->body = 0;
		item->on_heap = 1;
		s_news_request *body = (s_news_request *)task->body;
		body->message = PRESENCE_FETCH_NEWS;
		body->size = 0x14;
		body->sequence = sequence++;
		network_poll_logon(body->address, 0);
		body->user_id = players[player].user_id;
		body->kind = kind;
		body->field_2a = 0;
		body->field_2e = 0x14;
		body->field_30 = 0x800;
		result = web_request_send(SERVICE_PRESENCE, 2, g_online_presence_paths[NOTIFICATION_SERVER], task->answer, &task->answer_size, 0, 0, (const byte *)task->body, task->body_size, 30000, task->event, 1, &item->request);
		if (FAILED(result))
			goto failed;
		item->next = task->requests;
		task->requests = item;
		goto done;
	}
	result = ONLINE_UNEXPECTED;
failed:
	if (item != 0)
		heap_free(item);
done:
	if (result == E_NO_BUFFERS)
		result = FRIENDS_NO_BUFFERS;
	return result;
}

// Run of a friends task of kind 0, which the game never makes: waits for one request and copies parts of the answer.
// @retail 0x3b4896
HRESULT c_client::friends_request_run(s_friends_task *task)
{
	HRESULT result = 0;
	byte *data = 0;
	dword status = 0;
	qword done, total;
	if (task->requests == 0)
		goto done;
	result = task_continue(task->requests->request);
	if (result == 0)
		goto done;
	if (result == ONLINE_DONE)
	{
		result = web_request_get_results(task->requests->request, &data, 0, &done, &total, &status, 0);
		if (data == 0 || status != HTTP_OK)
		{
			task->failed_at = function_3314b0();
			result = ONLINE_UNEXPECTED;
		}
	}
	if (SUCCEEDED(result))
	{
		s_presence_reply *reply = (s_presence_reply *)data;
		s_reply_copy *copy = task->copy;
		if (copy != 0)
		{
			copy->field_c = reply->field_28;
			copy->field_10 = reply->field_2c;
			copy->field_14 = reply->field_30;
			memcpy(copy->field_18, reply->field_34, sizeof(copy->field_18));
			copy->field_3c = reply->field_58;
			copy->field_40 = reply->field_5c;
			memcpy(copy->field_44, reply->field_60, sizeof(copy->field_44));
		}
	}
	if (task->requests != 0)
	{
		if (task->requests->body != 0)
			memory_free(task->requests->body, FRIENDS_BODY_TAG);
		task_close(task->requests->request);
		memory_free(task->requests, OPEN_REQUEST_TAG);
		task->requests = 0;
	}
done:
	return result;
}

// Asks the friends task of a user to end; its next runs write the list into the file.
// @retail 0x3b499a
HRESULT c_client::friends_enumerate_finish(s_friends_task *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	task->state = FRIENDS_STATE_STOP;
	function_2d61cb(task->event);
	return 0;
}

// The name of a title that a friend plays.
// @retail 0x3b49bd
HRESULT c_client::friends_get_title_name(long title_id, long language, long size, long out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	return title_name_get(title_id, language, size, (wchar *)out);
}

// Sends a message and puts the request into the list of the task. If that fails the message is freed.
// @retail 0x3b4c15
HRESULT c_client::friends_send_message(s_message_head *body, dword size, dword answer_size, s_friends_task *task, dword server, long on_heap)
{
	HRESULT result;
	s_open_request *item;
	if (task == 0)
	{
		result = 6;
		goto done;
	}
	item = (s_open_request *)(on_heap ? heap_allocate(sizeof(s_open_request), OPEN_REQUEST_TAG) : memory_allocate(sizeof(s_open_request), OPEN_REQUEST_TAG));
	if (item == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	item->body = body;
	item->on_heap = on_heap;
	result = web_request_send(SERVICE_PRESENCE, online_friends_method(server, body->type), g_online_presence_paths[server], 0, &answer_size, 0, 0, (const byte *)body, size, 30000, task->event, on_heap, &item->request);
	if (SUCCEEDED(result))
	{
		item->next = task->requests;
		task->requests = item;
	}
	else
	{
		if (on_heap)
		{
			heap_free(item);
			heap_free(body);
		}
		else
		{
			memory_free(item, OPEN_REQUEST_TAG);
			memory_free(body, FRIENDS_BODY_TAG);
		}
		if (result == E_NO_BUFFERS)
			result = FRIENDS_NO_BUFFERS;
	}
done:
	return result;
}

// Run: tells the server which users are gone, and runs the task that fetches the lists of the new ones.
// @retail 0x3b4e51
HRESULT c_client::friends_leave_run(s_leave_task *task)
{
	HRESULT result = 0;
	dword answer_size = 0;
	dword status = 0;
	if (task->request == 0 && task->body != 0 && task->count > 0)
	{
		answer_size = 0x100;
		result = web_request_send(SERVICE_PRESENCE, online_presence_method(PRESENCE_LEAVE), g_online_presence_paths[PRESENCE_SERVER], 0, &answer_size, 0, 0, (const byte *)task->body, task->count * 40, 30000, task->event, 1, &task->request);
	}
	if (task->request != 0)
	{
		result = task_continue(task->request);
		if (result == ONLINE_DONE)
		{
			result = web_request_get_results(task->request, 0, 0, 0, 0, &status, 0);
			if (SUCCEEDED(result) && status != HTTP_OK)
			{
				result = E_FAIL;
				goto done;
			}
			task_close(task->request);
			task->request = 0;
			memory_free(task->body, FRIENDS_BODY_TAG);
			task->body = 0;
		}
	}
	if (FAILED(result))
		goto done;
	if (task->lists_task != 0)
	{
		result = task_continue(task->lists_task);
		if (result == ONLINE_DONE)
		{
			task_close(task->lists_task);
			task->lists_task = 0;
		}
	}
	if (FAILED(result))
		goto done;
	if (task->request == 0 && task->lists_task == 0)
		result = ONLINE_DONE;
	else
		result = 0;
done:
	return result;
}

// Clean-up of this task.
// @retail 0x3b4f6f
void c_client::friends_leave_end(s_leave_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
	if (task->body != 0)
	{
		memory_free(task->body, FRIENDS_BODY_TAG);
		task->body = 0;
	}
	if (task->lists_task != 0)
	{
		task_close(task->lists_task);
		task->lists_task = 0;
	}
	memory_free(task, FRIENDS_TASK_TAG);
}

// Looks at all open requests of a task and frees those that are finished, up to the first that has failed.
// @retail 0x3b51b7
HRESULT c_client::friends_check_requests(s_friends_task *task)
{
	HRESULT result = 0;
	dword status = 0;
	s_open_request *before = 0;
	s_open_request *item = task->requests;
	while (item != 0)
	{
		result = task_continue(item->request);
		if (result == 0)
		{
			before = item;
			item = item->next;
		}
		else
		{
			if (result == ONLINE_DONE)
			{
				result = web_request_get_results(item->request, 0, 0, 0, 0, &status, 0);
				if (SUCCEEDED(result) && status != HTTP_OK)
					result = E_FAIL;
			}
			s_open_request *old = item;
			item = item->next;
			if (before == 0)
				task->requests = item;
			else
				before->next = item;
			task_close(old->request);
			if (old->on_heap)
			{
				if (old->body != 0)
					heap_free(old->body);
				heap_free(old);
			}
			else
			{
				if (old->body != 0)
					memory_free(old->body, FRIENDS_BODY_TAG);
				memory_free(old, OPEN_REQUEST_TAG);
			}
			if (FAILED(result))
				break;
		}
	}
	return result;
}

// Cancels the requests of a task, closes its files and frees its memory; the task itself stays.
// @retail 0x3b529e
void c_client::friends_task_clean_up(s_friends_task *task)
{
	if (task == 0)
		return;
	while (task->requests != 0)
	{
		task_close(task->requests->request);
		s_open_request *old = task->requests;
		task->requests = old->next;
		if (old->on_heap)
		{
			if (old->body != 0)
				heap_free(old->body);
			heap_free(old);
		}
		else
		{
			if (old->body != 0)
				memory_free(old->body, FRIENDS_BODY_TAG);
			memory_free(old, OPEN_REQUEST_TAG);
		}
	}
	friends_file_release(task);
	blocked_file_release(task);
	if (task->title_names_task != 0)
	{
		task_close(task->title_names_task);
		task->title_names_task = 0;
	}
	if (task->list != 0)
	{
		memory_free_untagged(task->list);
		task->list = 0;
	}
	if (task->body != 0)
	{
		memory_free(task->body, FRIENDS_BODY_TAG);
		task->body = 0;
		task->body_size = 0;
	}
	if (task->answer != 0)
	{
		memory_free(task->answer, FRIENDS_BODY_TAG);
		task->answer = 0;
		task->answer_size = 0;
	}
	if (task->kind == FRIENDS_TASK_OF_USER && task->event_number != 0)
	{
		network_remove_notice_event(task->player, task->event_number);
		task->event_number = 0;
	}
	task->state = FRIENDS_STATE_DONE;
}

// Clean-up of a friends task: frees the task too.
// @retail 0x3b5395
void c_client::friends_task_end(s_friends_task *task)
{
	if (task == blocked_task)
		blocked_task = 0;
	else if (task == friends_task)
		friends_task = 0;
	friends_task_clean_up(task);
	memory_free(task, FRIENDS_TASK_TAG);
}

// Asks for the news that wait at the server, one kind at a time; the states come last.
// @retail 0x3b54e0
HRESULT c_client::friends_fetch_waiting_news(s_friends_task *task)
{
	HRESULT result;
	byte waiting = network_get_first_notice(task->player); // one bit for each kind of news
	if (waiting & 1)
		result = friends_fetch_news(task->player, 0, task);
	else if (waiting & 2)
		result = friends_fetch_news(task->player, 1, task);
	else if (waiting & 8)
		result = friends_fetch_news(task->player, 3, task);
	else if (waiting & 0x10)
		result = friends_fetch_news(task->player, 4, task);
	else if (waiting & 4)
		result = friends_fetch_news(task->player, 2, task);
	else
		result = 0;
	return result;
}
