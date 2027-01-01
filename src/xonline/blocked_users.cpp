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

// Notes that a user is to be blocked (`block` 1) or unblocked (0), for the task that has the file, and tells the server with `message`.
__forceinline HRESULT change_blocked(c_client *client, long player, const s_user_id &who, dword message, long block)
{
	s_friends_message *body = 0;
	if (client->blocked_task == 0)
		return k_friends_not_started;
	if (who.id == client->online_users[player].id)
		return k_friends_own_name;
	HRESULT result = client->friends_new_message(message, k_request_one_target, &body);
	if (FAILED(result))
		return result;
	body->user_id = client->players[player].user_id;
	body->target = who.id;
	s_block_change *change;
	if (client->players[player].changes == 0)
	{
		change = client->players[player].changes = (s_block_change *)client->memory_allocate_cleared(sizeof(s_block_change), k_block_change_tag);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	else
	{
		s_block_change *last = client->players[player].changes;
		while (last->next != 0)
			last = last->next;
		change = last->next = (s_block_change *)client->memory_allocate_cleared(sizeof(s_block_change), k_block_change_tag);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	change->block = block;
	change->id = who.id;
	SetEvent(client->blocked_task->event);
	return client->friends_send_message(body, k_request_one_target, k_answer_room, client->blocked_task, k_presence_server, 0);
}

// Blocks a user: notes the change for the task that has the file, and starts to tell the server. The change stays noted even if the message
// cannot be sent. Returns 0 if the message is under way, k_online_not_started without a client, k_friends_not_started without that task,
// k_friends_own_name if `who` is the player, else an error of memory or of the sending. As in the original the message is lost if there is no
// memory for the note: it is neither sent nor freed. blocked_unblock_user does the same.
// @retail 0x3b5bd8
HRESULT c_client::blocked_block_user(long player, s_user_id who)
{
	if (this == 0)
		return k_online_not_started;
	return change_blocked(this, player, who, k_presence_block, 1);
}

// Queues removal from the blocked list before contacting the server and keeps the change even if sending fails.
// @retail 0x3b5cf4
HRESULT c_client::blocked_unblock_user(long player, s_user_id who)
{
	if (this == 0)
		return k_online_not_started;
	return change_blocked(this, player, who, k_presence_unblock, 0);
}

// Makes the query for a list of blocked users: the buffer of the task is the key, whose first bytes are the user, and gets the list.
__forceinline void set_list_query(s_friends_task *task)
{
	memset(&task->query, 0, sizeof(task->query));
	task->query.key = task->list;
	task->query.data = task->list;
	task->query.data_size = sizeof(s_block_list);
}

// Reads the blocked users of a player from the file and copies them for the title: the run of the task that blocked_get_start has made. If
// changes are noted it first lets the other task bring them into the file. As in the original it only waits for the changes of the first
// player: a user whom another player has blocked a moment ago can be missing in the list that the title gets, or one who was unblocked can
// still be in it. Returns 0 while it works, k_online_done at the end, also if the file has no list of the player: nothing is copied then. At
// the end and after an error the task is cleaned up, but not freed.
// @retail 0x3b5e30
HRESULT c_client::blocked_get_run(s_friends_task *task)
{
	HRESULT result = 0;
	long done = 0;
	switch (task->state)
	{
	case k_friends_state_open:
		// lets the other task store the noted changes first, then opens the file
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
		// falls through to the next case
	case k_friends_state_find:
		// looks for the list in the file and starts to read it
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			break;
		set_list_query(task);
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
		// falls through to the next case
	case k_friends_state_found:
		// waits until the list is read, if the file has one, copies it for the title and closes the file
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
		// falls through to the next case
	case k_friends_state_close:
		// waits until the file is closed
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			break;
		blocked_file_release(task);
		task->state = k_friends_state_done;
		// falls through to the next case
	case k_friends_state_done:
		result = k_online_done;
		done = 1;
		break;
	}
finish:             // A busy file leaves the task pending until the next call.
	if (SUCCEEDED(result) && !done)
	{
		result = 0;
		goto over;
	}
clean_up:           // Completion and errors both release the file and any list still held.
	friends_task_clean_up(task);
over:               // A pending task returns here with its work intact.
	return result;
}

// Brings the noted changes of the blocked users into the file, one player after the other: the run of the task that blocked_start has made. The
// states follow in the order idle, open, find, found, saved, then find again for the next player, or close and idle. Returns k_online_idle in
// the state idle as long as no message to the server is under way, else 0. Errors of the server are not reported. An error of the file is
// returned and ends the work of the task for good; from then on the result is k_online_idle.
// @retail 0x3b5fd4
HRESULT c_client::blocked_keeper_run(s_friends_task *task)
{
	HRESULT result = 0;
	dword i;
	friends_check_requests(task);
	switch (task->state)
	{
	case k_friends_state_saved:
		// waits until the list is written, then takes the next player whose list has changes; if there is none it closes the file
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			goto finish;
		for (i = 0; i < k_most_users; i++)
			if (players[i].changes != 0)
			{
				task->player = i;
				task->state = k_friends_state_find;
				SetEvent(task->event);
				goto finish;
			}
		result = blocked_file_close(task);
		if (FAILED(result))
			goto clean_up;
		task->state = k_friends_state_close;
		// falls through to the next case
	case k_friends_state_close:
		// waits until the file is closed
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			goto finish;
		blocked_file_release(task);
		task->state = k_friends_state_idle;
		break;
	case k_friends_state_idle:
		// checks whether a player has changes
		for (i = 0; i < k_most_users; i++)
			if (players[i].changes != 0)
			{
				task->state = k_friends_state_open;
				task->player = i;
				break;
			}
		if (i >= k_most_users)
			break;
		// falls through to the next case
	case k_friends_state_open:
		// opens the file
		result = blocked_file_open(task);
		if (result != 0)
		{
			SetEvent(task->event);
			goto finish;
		}
		task->state = k_friends_state_find;
		// falls through to the next case
	case k_friends_state_find:
		// looks for the player's list in the file and starts to read it
		result = task_continue(blocked_file_task);
		if (result != k_online_done)
			goto finish;
		set_list_query(task);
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
		// waits until the list is read, carries out all changes that were noted, and starts to write it. As in the original the
		// buffer is not cleared if the file has no list of blocked users for this player: the changes then go into the list that
		// the buffer still holds, which can be that of another player, and this is stored as the list of this one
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
				list->version = k_list_no_version;
		}
		result = cache_store(blocked_file, blocked_file_task, task->list, task->list, k_save_now);
		if (FAILED(result))
			goto clean_up;
		task->state = k_friends_state_saved;
		break;
	}
	result = 0;
finish:             // After a file step, distinguish a wait from a keeper with no work left.
	if (SUCCEEDED(result))
	{
		result = 0;
		if ((task->requests == 0 && task->state == k_friends_state_idle) || task->state == k_friends_state_done)
			result = k_online_idle;
		goto over;
	}
clean_up:           // A file error ends the keeper and releases its resources.
	friends_task_clean_up(task);
over:               // An idle keeper returns here too, ready for later changes.
	return result;
}
