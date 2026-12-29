// Online library: the users that a player has blocked: block, unblock, and the steps of the tasks that keep the list in a file and read
// it for the title.
//   blocked_block_user, blocked_unblock_user   what the title calls. They tell the server and note the change in s_player.changes
//   blocked_keeper_run                         brings such notes into the file; made by blocked_start (friends_start.cpp)
//   blocked_get_run                            reads the list for the title; made by blocked_get_start
// Both tasks use the same file, which only one task can have at a time (blocked_file_open).
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#define k_block_change_tag 0x8035              // tag of the memory blocks

// Blocks a user: notes the change for the task that has the file, and tells the server. The change stays noted even if the message cannot be
// sent. k_friends_not_started without that task, k_friends_own_name if `who` is the player, else an error of memory or of the sending. If
// there is no memory for the note the message is not freed, as in the original.
// @retail 0x3b5bd8
HRESULT c_client::blocked_block_user(long player, s_user_id who)
{
	if (this == 0)
		return k_online_not_started;
	s_friends_message *body = 0;
	if (blocked_task == 0)
		return k_friends_not_started;
	if (who.id == online_users[player].id)
		return k_friends_own_name;
	HRESULT result = friends_new_message(k_presence_block, k_request_one_target, &body);
	if (FAILED(result))
		return result;
	body->user_id = players[player].user_id;
	body->target = who.id;
	s_block_change *change;
	if (players[player].changes == 0)
	{
		change = players[player].changes = (s_block_change *)memory_allocate_cleared(sizeof(s_block_change), k_block_change_tag);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	else
	{
		s_block_change *last = players[player].changes;
		while (last->next != 0)
			last = last->next;
		change = last->next = (s_block_change *)memory_allocate_cleared(sizeof(s_block_change), k_block_change_tag);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	change->block = 1;
	change->id = who.id;
	SetEvent(blocked_task->event);
	return friends_send_message(body, k_request_one_target, k_answer_room, blocked_task, k_presence_server, 0);
}

// Unblocks a user: notes the change for the task that has the file, and tells the server. The same results as those of blocked_block_user.
// @retail 0x3b5cf4
HRESULT c_client::blocked_unblock_user(long player, s_user_id who)
{
	if (this == 0)
		return k_online_not_started;
	s_friends_message *body = 0;
	if (blocked_task == 0)
		return k_friends_not_started;
	if (who.id == online_users[player].id)
		return k_friends_own_name;
	HRESULT result = friends_new_message(k_presence_unblock, k_request_one_target, &body);
	if (FAILED(result))
		return result;
	body->user_id = players[player].user_id;
	body->target = who.id;
	s_block_change *change;
	if (players[player].changes == 0)
	{
		change = players[player].changes = (s_block_change *)memory_allocate_cleared(sizeof(s_block_change), k_block_change_tag);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	else
	{
		s_block_change *last = players[player].changes;
		while (last->next != 0)
			last = last->next;
		change = last->next = (s_block_change *)memory_allocate_cleared(sizeof(s_block_change), k_block_change_tag);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	change->block = 0;
	change->id = who.id;
	SetEvent(blocked_task->event);
	return friends_send_message(body, k_request_one_target, k_answer_room, blocked_task, k_presence_server, 0);
}

// Reads the blocked users of a player from the file and copies them for the title: the run of the task that blocked_get_start has made. If
// changes are noted it first lets the other task bring them into the file; as in the original it only looks whether the first player has any.
// 0 while it works, k_online_done at the end, also if the file has no list of the player: nothing is copied then. At the end and after an
// error the task is cleaned up, but not freed.
// @retail 0x3b5e30
HRESULT c_client::blocked_get_run(s_friends_task *task)
{
	HRESULT result = 0;
	long done = 0;
	switch (task->state)
	{
	case k_friends_state_open:
		if (blocked_task != 0 && players[0].changes != 0)
		{
			result = task_continue(blocked_task);
			SetEvent(task->event);
			break;
		}
		else
		{
			result = blocked_file_open(task);
			if (result != 0)
			{
				if (result == k_file_in_use && blocked_task != 0)
					result = task_continue(blocked_task);
				SetEvent(task->event);
				goto finish;
			}
			else
				task->state = k_friends_state_find;
		}
	case k_friends_state_find:
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			break;
		memset(&task->query, 0, sizeof(task->query));
		task->query.key = task->list;
		task->query.data = task->list;
		task->query.data_size = sizeof(s_block_list);
		result = cache_find(blocked_file, &task->query);
		if (FAILED(result))
			goto clean_up;
		if (task->query.found != 0 && task->query.pending != 0)
		{
			result = cache_read(blocked_file, blocked_file_task, &task->query);
			if (FAILED(result))
				goto clean_up;
		}
		task->state = k_friends_state_found;
	case k_friends_state_found:
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			break;
		if (task->query.found != 0)
		{
			s_block_list *list = (s_block_list *)task->list;
			memcpy(task->out, list->entries, sizeof(list->entries));
			*task->out_count = list->count;
		}
		result = blocked_file_close(task);
		if (FAILED(result))
			goto clean_up;
		task->state = k_friends_state_close;
	case k_friends_state_close:
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			break;
		blocked_file_release(task);
		task->state = k_friends_state_done;
	case k_friends_state_done:
		result = k_online_done;
		done = 1;
		break;
	}
finish:
	if (SUCCEEDED(result) && !done)
		result = 0;
	else
clean_up:
		friends_task_clean_up(task);
	return result;
}

// Brings the noted changes of the blocked users into the file, one player after the other: the run of the task that blocked_start has made. The
// states follow in the order idle, open, find, found, saved, then find again for the next player, or close and idle. k_online_idle if there
// is nothing to do and no message to the server is under way, else 0. Errors of the server are not reported. An error of the file is returned
// and ends the work of the task for good; from then on the result is k_online_idle.
// @retail 0x3b5fd4
HRESULT c_client::blocked_keeper_run(s_friends_task *task)
{
	HRESULT result = 0;
	dword i;
	friends_check_requests(task);
	switch (task->state)
	{
	case k_friends_state_saved:
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			goto finish;
		for (i = 0; i < 4; i++)
			if (players[i].changes != 0)
			{
				task->player = i;
				task->state = k_friends_state_find;
				SetEvent(task->event);
				goto done;
			}
		result = blocked_file_close(task);
		if (FAILED(result))
			goto clean_up;
		task->state = k_friends_state_close;
	case k_friends_state_close:
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			goto finish;
		blocked_file_release(task);
		task->state = k_friends_state_idle;
		break;
	case k_friends_state_idle:
		for (i = 0; i < 4; i++)
			if (players[i].changes != 0)
			{
				task->state = k_friends_state_open;
				task->player = i;
				break;
			}
		if (i >= 4)
			break;
	case k_friends_state_open:
		result = blocked_file_open(task);
		if (result != 0)
		{
			SetEvent(task->event);
			goto finish;
		}
		task->state = k_friends_state_find;
	case k_friends_state_find:
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			goto finish;
		memset(&task->query, 0, sizeof(task->query));
		task->query.key = task->list;
		task->query.data = task->list;
		task->query.data_size = sizeof(s_block_list);
		((s_block_list *)task->list)->user_id = players[task->player].user_id;
		result = cache_find(blocked_file, &task->query);
		if (FAILED(result))
			goto clean_up;
		if (task->query.found != 0 && task->query.pending != 0)
		{
			result = cache_read(blocked_file, blocked_file_task, &task->query);
			if (FAILED(result))
				goto clean_up;
		}
		else
			SetEvent(task->event);
		task->state = k_friends_state_found;
		break;
	case k_friends_state_found:
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			goto finish;
		{
			s_block_list *list = (s_block_list *)task->list;
			while (players[task->player].changes != 0)
			{
				s_block_change *change = players[task->player].changes;
				players[task->player].changes = change->next;
				if (change->block)
					blocked_add(list, change->id);
				else
					blocked_remove(list, change->id);
				memory_free(change, k_block_change_tag);
			}
			if (!blocked_list_is_valid(list))
				list->version = 0;
		}
		result = cache_store(blocked_file, blocked_file_task, task->list, task->list, 1);
		if (FAILED(result))
			goto clean_up;
		task->state = k_friends_state_saved;
		break;
	}
	result = 0;
finish:
	if (SUCCEEDED(result))
	{
done:
		result = 0;
		if ((task->requests == 0 && task->state == k_friends_state_idle) || task->state == k_friends_state_done)
			result = k_online_idle;
	}
	else
clean_up:
		friends_task_clean_up(task);
	return result;
}
