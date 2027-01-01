// Online library: friends: messages to the presence servers, their list in a task, and the end of the tasks. friends_send_message
// puts a message into the list of a task, friends_check_requests looks for its answer; friends_fetch_waiting_news asks for the news of
// one user, which friends_player_task.cpp takes. friends_task_clean_up ends the work of a friends task, and friends_task_end frees the task,
// too (only the task of a player has a clean-up of its own); friends_leave_run is the task after a change of the users.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"
#include "layout_checks.h"

#define k_most_news 20                         // entries in one reply with news

#pragma pack(push, 4)
struct s_reply_parts              // seven parts of an answer. Nothing reads the copy that is made of them, so what they are does not show; the
{                                 // sizes would fit three numbers, an s_console_address (0x24 bytes), a session (8 bytes) and its key (16 bytes)
	dword part_1;
	dword part_2;                 // 0x4
	dword part_3;                 // 0x8
	dword part_4[9];              // 0xc
	dword part_5;                 // 0x30
	dword part_6;                 // 0x34
	dword part_7[4];              // 0x38
};
CHECK_SIZE(s_reply_parts, 0x48);

struct s_presence_reply           // the answer that friends_request_run waits for; nothing in the game asks for it
{
	byte reply_prefix[0x28];      // the client copies only the seven parts that follow
	s_reply_parts parts;          // 0x28
};
CHECK_SIZE(s_presence_reply, 0x70);

struct s_reply_copy               // the parts in the buffer of the task
{
	byte unused_00[0xc];          // the copy starts at parts
	s_reply_parts parts;          // 0xc
};
CHECK_SIZE(s_reply_copy, 0x54);
#pragma pack(pop)

// Frees an entry of the list of requests with its message; both come from the same place. The request itself must be closed already.
__forceinline void free_open_request(c_client *client, s_open_request *old)
{
	if (old->on_heap)
	{
		if (old->body != 0)
			client->heap_free(old->body);
		client->heap_free(old);
	}
	else
	{
		if (old->body != 0)
			client->memory_free(old->body, k_friends_body_tag);
		client->memory_free(old, k_open_request_tag);
	}
}

// Takes the next notice for a user out of the queue. Returns 1 if it gives one, else 0. Without a client it leaves `flags` alone.
// Otherwise `flags` says whether more notices wait, some were lost or the title has to wait for the list (see player_events.cpp).
// @retail 0x3b4763
long c_client::notification_get(long player, s_notice *out, dword *flags)
{
	if (this == 0)
		return 0;
	return events.events_get_notice(player, out, flags);
}

// Asks the notification server for one kind of news (k_news_..) about the friends of a user, and puts the request in front of the list
// of the task. The task needs its buffers for that, else the result is k_online_unexpected. Returns k_friends_no_buffers if the network has no
// memory left.
// @retail 0x3b4777
HRESULT c_client::friends_fetch_news(long player, word kind, s_friends_task *task)
{
	HRESULT result;
	s_open_request *item = 0;
	if (task->body != 0 && task->body_size == sizeof(s_news_request) && task->answer != 0)
	{
		item = (s_open_request *)heap_allocate(sizeof(s_open_request), k_open_request_tag);
		if (item == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
		item->body = 0;
		item->on_heap = 1;
		s_news_request *body = (s_news_request *)task->body;
		body->type = k_presence_fetch_news;
		body->size = sizeof(s_news_request) - k_message_head;
		body->sequence = sequence++;
		network_poll_logon(body->online_id, 0);
		body->user_id = players[player].user_id;
		body->kind = kind;
		body->result = 0;
		body->most = k_most_news;
		body->room = k_friends_news_room;
		result = web_request_send(k_service_presence, k_presence_method_news, g_online_presence_paths[k_notification_server], task->answer,
			&task->answer_size, 0, 0, (const byte *)task->body, task->body_size, k_request_timeout, task->event, k_from_own_heap, &item->request);
		if (FAILED(result))
			goto failed;
		item->next = task->requests;
		task->requests = item;
		goto done;
	}
	result = k_online_unexpected;
failed:
	if (item != 0)
		heap_free(item);
done:
	if (result == k_e_no_buffers)
		result = k_friends_no_buffers;
	return result;
}

// Waits for one request, copies parts of the answer and frees the request: the run of a friends task of the kind k_friends_task_request, which
// the game never makes. Returns 0 while it runs or if there is no request, then the error of the request, or k_online_unexpected if it ends
// without an answer or with another status than 200.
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
	if (result == k_online_done)
	{
		result = web_request_get_results(task->requests->request, &data, 0, &done, &total, &status, 0);
		if (data == 0 || status != k_http_ok)
		{
			task->failed_at = GetTickCount();
			result = k_online_unexpected;
		}
	}
	// copies the parts, then frees the request
	if (SUCCEEDED(result))
	{
		s_presence_reply *reply = (s_presence_reply *)data;
		s_reply_copy *copy = task->copy;
		if (copy != 0)
		{
			copy->parts.part_1 = reply->parts.part_1;
			copy->parts.part_2 = reply->parts.part_2;
			copy->parts.part_3 = reply->parts.part_3;
			memcpy(copy->parts.part_4, reply->parts.part_4, sizeof(copy->parts.part_4));
			copy->parts.part_5 = reply->parts.part_5;
			copy->parts.part_6 = reply->parts.part_6;
			memcpy(copy->parts.part_7, reply->parts.part_7, sizeof(copy->parts.part_7));
		}
	}
	if (task->requests != 0)
	{
		if (task->requests->body != 0)
			memory_free(task->requests->body, k_friends_body_tag);
		task_close(task->requests->request);
		memory_free(task->requests, k_open_request_tag);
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
		return k_online_not_started;
	task->state = k_friends_state_stop;
	SetEvent(task->event);
	return 0;
}

// Copies the name of a title that a friend plays; `size` is the room at `out`, at least one character. The text is empty as long as the name
// is not known; that is no error.
// @retail 0x3b49bd
HRESULT c_client::friends_get_title_name(dword title_id, dword language, dword size, wchar *out)
{
	if (this == 0)
		return k_online_not_started;
	return title_name_get(title_id, (word)language, size, out);
}

// Sends a message to one of the servers (k_presence_server, k_notification_server) and puts the request in front of the list of the
// task, which then owns the message. If the sending fails the message is freed, and the result is k_friends_no_buffers if the network
// has no memory left. As in the original the message is lost if there is no memory for the entry of the list: neither this function
// nor any caller frees it then. The same goes for a call without a task, whose result is even a success code; but all callers make
// sure that there is one. `on_heap` says that the message is from the heap of the library.
// @retail 0x3b4c15
HRESULT c_client::friends_send_message(s_message_head *body, dword size, dword answer_size, s_friends_task *task, dword server, long on_heap)
{
	HRESULT result;
	s_open_request *item;
	if (task == 0)
	{
		result = ERROR_INVALID_HANDLE;   // the plain number of Win32, which does not count as an error in an HRESULT
		goto done;
	}
	item = (s_open_request *)(on_heap ? heap_allocate(sizeof(s_open_request), k_open_request_tag)
		: memory_allocate(sizeof(s_open_request), k_open_request_tag));
	if (item == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	item->body = body;
	item->on_heap = on_heap;
	result = web_request_send(k_service_presence, online_friends_method(server, body->type), g_online_presence_paths[server], 0, &answer_size,
		0, 0, (const byte *)body, size, k_request_timeout, task->event, on_heap, &item->request);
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
			memory_free(item, k_open_request_tag);
			memory_free(body, k_friends_body_tag);
		}
		if (result == k_e_no_buffers)
			result = k_friends_no_buffers;
	}
done:
	return result;
}

// Tells the server which users are gone, and runs the task that fetches the lists of the new ones (run function of the task that
// friends_change_players has made). Returns 0 while one of them is under way, k_online_done when both have ended; an error of either ends it.
// A request without an error whose status is not 200 counts as one, too: E_FAIL.
// @retail 0x3b4e51
HRESULT c_client::friends_leave_run(s_leave_task *task)
{
	HRESULT result = 0;
	dword answer_size = 0;
	dword status = 0;
	// the message about the users who are gone
	if (task->request == 0 && task->body != 0 && task->count > 0)
	{
		answer_size = k_answer_room;
		result = web_request_send(k_service_presence, online_presence_method(k_presence_leave), g_online_presence_paths[k_presence_server], 0,
			&answer_size, 0, 0, (const byte *)task->body, task->count * sizeof(s_leave_body), k_request_timeout, task->event, k_from_own_heap,
			&task->request);
	}
	if (task->request != 0)
	{
		result = task_continue(task->request);
		if (result == k_online_done)
		{
			result = web_request_get_results(task->request, 0, 0, 0, 0, &status, 0);
			if (SUCCEEDED(result) && status != k_http_ok)
			{
				result = E_FAIL;
				goto done;
			}
			task_close(task->request);
			task->request = 0;
			memory_free(task->body, k_friends_body_tag);
			task->body = 0;
		}
	}
	if (FAILED(result))
		goto done;
	// the lists of the new ones
	if (task->lists_task != 0)
	{
		result = task_continue(task->lists_task);
		if (result == k_online_done)
		{
			task_close(task->lists_task);
			task->lists_task = 0;
		}
	}
	if (FAILED(result))
		goto done;
	if (task->request == 0 && task->lists_task == 0)
		result = k_online_done;
	else
		result = 0;
done:
	return result;
}

// Closes the departure request, frees its body, closes the list task and frees the parent task.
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
		memory_free(task->body, k_friends_body_tag);
		task->body = 0;
	}
	if (task->lists_task != 0)
	{
		task_close(task->lists_task);
		task->lists_task = 0;
	}
	memory_free(task, k_friends_task_tag);
}

// Looks at all open requests of a task and frees those that are finished. It stops at the first that has failed and returns its error, or
// E_FAIL if it has none but its status is not 200; else the result is not negative and says nothing about the rest of the list.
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
			if (result == k_online_done)
			{
				result = web_request_get_results(item->request, 0, 0, 0, 0, &status, 0);
				if (SUCCEEDED(result) && status != k_http_ok)
					result = E_FAIL;
			}
			s_open_request *old = item;
			item = item->next;
			if (before == 0)
				task->requests = item;
			else
				before->next = item;
			task_close(old->request);
			free_open_request(this, old);
			if (FAILED(result))
				break;
		}
	}
	return result;
}

// Cancels the requests of a task, closes its files and frees its memory; the task itself stays, and so does a list that a player has.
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
		free_open_request(this, old);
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
		memory_free(task->body, k_friends_body_tag);
		task->body = 0;
		task->body_size = 0;
	}
	if (task->answer != 0)
	{
		memory_free(task->answer, k_friends_body_tag);
		task->answer = 0;
		task->answer_size = 0;
	}
	if (task->kind == k_friends_task_of_user && task->event_number != 0)
	{
		network_remove_notice_event(task->player, task->event_number);
		task->event_number = 0;
	}
	task->state = k_friends_state_done;
}

// Cleans up and frees a friends task, and makes the client forget it if it is one of the client's two lasting tasks (cleanup function of the
// task).
// @retail 0x3b5395
void c_client::friends_task_end(s_friends_task *task)
{
	if (task == blocked_task)
		blocked_task = 0;
	else if (task == friends_task)
		friends_task = 0;
	friends_task_clean_up(task);
	memory_free(task, k_friends_task_tag);
}

// Asks for the news that waits at the server, one kind at a time; the states come last. Returns 0 if none waits or if the request has begun, which
// task->requests tells, or an error if it cannot be sent.
// @retail 0x3b54e0
HRESULT c_client::friends_fetch_waiting_news(s_friends_task *task)
{
	HRESULT result;
	byte waiting = network_get_first_notice(task->player);
	if (waiting & NEWS_BIT(k_news_list_0))
		result = friends_fetch_news(task->player, k_news_list_0, task);
	else if (waiting & NEWS_BIT(k_news_list_1))
		result = friends_fetch_news(task->player, k_news_list_1, task);
	else if (waiting & NEWS_BIT(k_news_invitations))
		result = friends_fetch_news(task->player, k_news_invitations, task);
	else if (waiting & NEWS_BIT(k_news_answers))
		result = friends_fetch_news(task->player, k_news_answers, task);
	else if (waiting & NEWS_BIT(k_news_states))
		result = friends_fetch_news(task->player, k_news_states, task);
	else
		result = 0;
	return result;
}
