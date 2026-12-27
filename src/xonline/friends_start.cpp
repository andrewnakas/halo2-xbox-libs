// Online library: start of all tasks of the friends service, those for blocked users too; the lists after a logon, a change of the
// players. friends_make_task makes every one of them. The logon calls friends_lists_start, whose task (friends_lists_run) fetches the
// lists of all users, and friends_change_players when other users come. The title starts friends_start, then friends_enumerate_start
// for each player (friends_player_task.cpp), and blocked_start and blocked_get_start (blocked_users.cpp).
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

// results for a user in the reply with the lists; with all three the list of messages is read again
#define REPLY_USER_ERROR 0x80151200          // becomes the result of the user
#define REPLY_USER_NOTE 0x1512f0             // the same
#define REPLY_FETCH_MESSAGES 0x1512f1        // nothing else

#define LISTS_REPLY_SIZE 0x128c              // most for one user: head, 100 friends with their names, 250 blocked users
#define LISTS_REPLY_HEAD 0x10                // of it counted in its size: from result to blocked_count

// s_reply_friend.kind
#define REPLY_FRIEND 0
#define REPLY_ASKED_BY_US 1
#define REPLY_ASKS_US 2

#define LIST_NOT_CHANGED -1                  // the version of a list that need not be stored

#pragma pack(push, 4)
struct s_random_key { dword words[4]; };
#pragma pack(pop)

#pragma pack(push, 1)
struct s_reply_friend             // one friend in the reply of the server
{
	qword id;
	word name_size;               // 0x8
	byte kind;                    // 0xa: REPLY_..
};                                // the name follows

struct s_lists_body               // asks for the lists of a user; the name follows
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
	word name_size;               // 0x28
	byte own_address[0x24];       // 0x2a
	dword random_id_0;            // 0x4e
	dword random_id_1;            // 0x52
	s_random_key random_key;      // 0x56
	dword friends_version;        // 0x66
	dword blocked_version;        // 0x6a
	byte unknown_6e[8];
	dword title_id;               // 0x76
	byte unknown_7a[0x98 - 0x7a];
};

struct s_lists_reply              // the lists of one user
{
	dword message;
	dword size;                   // 0x4: of the part behind the address
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	HRESULT result;               // 0x20
	dword friends_version;        // 0x24
	word friend_count;            // 0x28
	dword blocked_version;        // 0x2a
	word blocked_count;           // 0x2e
	byte data[1];                 // 0x30
};
#pragma pack(pop)

// Run of the task that owns the messages under way: frees those that are finished. 0 while any are left, ONLINE_IDLE if none are, or
// the error of the first that has failed; that one is freed too, and the task can go on.
// @retail 0x3b5e0c
HRESULT c_client::friends_sender_run(s_friends_task *task)
{
	HRESULT result = friends_check_requests(task);
	if (FAILED(result))
		return result;
	return task->requests != 0 ? 0 : ONLINE_IDLE;
}

// Takes the list of friends from the answer of the server: `count` entries from `*data` on, which is moved behind them, and sorts
// it. ONLINE_WRONG_SIZE if there are more than 100 or if they go beyond `end`, ONLINE_UNEXPECTED if something else is wrong with them;
// the list is not to be used then.
// @retail 0x3b66b5
HRESULT c_client::friends_take_list(s_friends_list *list, word count, dword version, byte **data, byte *end)
{
	if (count > MOST_FRIENDS)
		return ONLINE_WRONG_SIZE;
	list->version = version;
	list->count = count;
	memset(list->entries, 0, sizeof(list->entries));
	for (dword i = 0; i < count; i++)
	{
		s_reply_friend *entry = (s_reply_friend *)*data;
		*data += sizeof(s_reply_friend);
		if (*data > end)
			return ONLINE_WRONG_SIZE;
		list->entries[i].id = entry->id;
		if (entry->kind == REPLY_FRIEND)
			list->entries[i].state = 0;
		else if (entry->kind == REPLY_ASKED_BY_US)
			list->entries[i].state = FRIEND_ASKED_BY_US;
		else if (entry->kind == REPLY_ASKS_US)
			list->entries[i].state = FRIEND_ASKS_US;
		else
			return ONLINE_UNEXPECTED;
		if (entry->name_size > NAME_SIZE || *data + entry->name_size > end)
			return ONLINE_WRONG_SIZE;
		memcpy(list->entries[i].name, *data, entry->name_size);
		*data += entry->name_size;
		list->entries[i].version = version;
	}
	if (!friends_list_is_valid(list, 0))
		return ONLINE_UNEXPECTED;
	friends_sort(list);
	return 0;
}

// Run after a logon: takes the versions of the saved lists from the files, asks the server for the lists of all players at
// once, and saves those that have changed. The states follow in the order open, find, reply, saved, close, done.
// 0 while it works, ONLINE_DONE at the end. After an error the task is cleaned up, but not freed; the lists that are in memory then
// stay there.
// @retail 0x3b7462
HRESULT c_client::friends_lists_run(s_friends_task *task)
{
	HRESULT result = 0;
	dword i;
	switch (task->state)
	{
	case FRIENDS_STATE_SAVED:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		if (task->list != 0)
		{
			memory_free_untagged(task->list);
			task->list = 0;
		}
		for (i = 0; i < 4; i++)
		{
			if (players[i].friends != 0 && !friends_task_exists(i))
			{
				if (players[i].friends->version == LIST_NOT_CHANGED)
				{
					memory_free_untagged(players[i].friends);
					players[i].friends = 0;
				}
				else
				{
					task->list = players[i].friends;   // freed when it is stored
					players[i].friends = 0;
					result = cache_store(friends_file, friends_file_task, task->list, task->list, 1);
					if (FAILED(result))
						goto failed;
					break;
				}
			}
			if (players[i].blocked != 0)
			{
				if (players[i].blocked->version == LIST_NOT_CHANGED)
				{
					memory_free_untagged(players[i].blocked);
					players[i].blocked = 0;
				}
				else
				{
					task->list = players[i].blocked;
					players[i].blocked = 0;
					result = cache_store(blocked_file, blocked_file_task, task->list, task->list, 1);
					if (FAILED(result))
						goto failed;
					break;
				}
			}
		}
		if (task->list != 0)
			goto zero;
		result = friends_file_close(task);
		if (FAILED(result))
			goto failed;
		result = blocked_file_close(task);
		if (FAILED(result))
			goto failed;
		task->state = FRIENDS_STATE_CLOSE;
	case FRIENDS_STATE_CLOSE:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		friends_file_release(task);
		blocked_file_release(task);
		task->state = FRIENDS_STATE_DONE;
	case FRIENDS_STATE_DONE:
		result = ONLINE_DONE;
		goto failed;
	case FRIENDS_STATE_REPLY:
		{
			s_lists_reply *data = 0;
			dword status = 0;
			dword count = 0;
			qword size, total;
			s_lists_reply *reply;
			result = task_continue(task->requests->request);
			if (result == 0)
				goto zero;
			if (FAILED(result))
				goto failed;
			if (result != ONLINE_DONE)
				goto finish;
			result = web_request_get_results(task->requests->request, (byte **)&data, 0, &size, &total, &status, 0);
			if (FAILED(result))
				goto failed;
			if (data == 0 || status != HTTP_OK)
			{
				result = E_FAIL;
				goto failed;
			}
			for (i = 0; i < 4; i++)
				if (players[i].user_id != 0 && !(players[i].flags & PLAYER_LISTS_FETCHED))
					count++;
			reply = data;
			for (dword k = 0, offset = 0; k < count; k++)
			{
				s_player *player;
				byte *cursor, *end;
				dword j;
				offset += MESSAGE_HEAD;
				if (offset > size || reply->size < LISTS_REPLY_HEAD)
				{
					result = ONLINE_WRONG_SIZE;
					goto failed;
				}
				offset += reply->size;
				if (offset > size)
				{
					result = ONLINE_WRONG_SIZE;
					goto failed;
				}
				player = friends_find_player_by_sequence(reply->sequence);
				if (player == 0)
				{
					result = ONLINE_WRONG_SIZE;
					goto failed;
				}
				cursor = reply->data;
				end = cursor + reply->size - LISTS_REPLY_HEAD;
				if (FAILED(reply->result) || reply->result == REPLY_USER_NOTE || reply->result == REPLY_FETCH_MESSAGES)
				{
					switch (reply->result)
					{
					case REPLY_USER_ERROR:
					case REPLY_USER_NOTE:
					case REPLY_FETCH_MESSAGES:
						for (j = 0; j < 4; j++)
							if (task->users[j].id == player->user_id && !(task->users[j].flags & GUEST_NUMBER))
								break;
						if (j < 4)
						{
							players[j].flags |= PLAYER_READ_MESSAGES;
							if (reply->result != REPLY_FETCH_MESSAGES)
							{
								if (SUCCEEDED(task->users[j].result))
									task->users[j].result = reply->result;
								user_marks[j] |= USER_NOTED_BY_PRESENCE;
							}
						}
						break;
					default:
						result = reply->result;
						goto finish;
					}
				}
				if (player->friends->version != reply->friends_version)
				{
					result = friends_take_list(player->friends, reply->friend_count, reply->friends_version, &cursor, end);
					if (FAILED(result))
						goto failed;
				}
				else if (player->friends->version != 0)
					player->friends->version = LIST_NOT_CHANGED;
				if (player->blocked->version != reply->blocked_version)
				{
					result = blocked_take_list(player->blocked, reply->blocked_count, reply->blocked_version, &cursor, end);
					if (FAILED(result))
						goto failed;
					if (cursor != end)
					{
						result = ONLINE_WRONG_SIZE;
						goto failed;
					}
				}
				else if (player->blocked->version != 0)
					player->blocked->version = LIST_NOT_CHANGED;
				player->flags |= PLAYER_LISTS_FETCHED;
				reply = (s_lists_reply *)((byte *)reply + reply->size + MESSAGE_HEAD);
			}
			task_close(task->requests->request);
			heap_free(task->requests);
			task->requests = 0;
			function_2d61cb(task->event);
			task->state = FRIENDS_STATE_SAVED;
			goto zero;
		}
	case FRIENDS_STATE_OPEN:
		result = friends_file_open(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		result = blocked_file_open(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = FRIENDS_STATE_FIND;
	case FRIENDS_STATE_FIND:
		{
			result = task_continue(friends_file_task);
			if (result != ONLINE_DONE)
				goto finish;
			result = task_continue(blocked_file_task);
			if (result != ONLINE_DONE)
				goto finish;
			for (i = 0; i < 4; i++)
				if (players[i].user_id != 0 && !(players[i].flags & PLAYER_LISTS_FETCHED))
				{
					memset(&task->query, 0, sizeof(task->query));
					task->query.key = players[i].friends;
					result = cache_find(friends_file, &task->query);
					if (FAILED(result))
						goto failed;
					memset(&task->query, 0, sizeof(task->query));
					task->query.key = players[i].blocked;
					result = cache_find(blocked_file, &task->query);
					if (FAILED(result))
						goto failed;
				}
			s_lists_body *body = (s_lists_body *)task->body;
			for (i = 0; i < 4; i++)
				if (players[i].user_id != 0 && !(players[i].flags & PLAYER_LISTS_FETCHED))
				{
					dword length = strlen(task->users[i].name) + 1;
					memset(body, 0, length + sizeof(s_lists_body));
					body->message = PRESENCE_FETCH_LISTS;
					body->size = length + sizeof(s_lists_body) - MESSAGE_HEAD;
					body->sequence = sequence++;
					network_poll_logon(body->address, 0);
					players[i].sequence = body->sequence;
					body->user_id = players[i].user_id;
					body->title_id = title_id;
					body->name_size = (word)length;
					network_get_own_address((s_network_address *)&body->own_address);
					body->random_id_0 = random_id_0;
					body->random_id_1 = random_id_1;
					body->random_key = *(s_random_key *)random_key;
					body->friends_version = players[i].friends->version;
					body->blocked_version = players[i].blocked->version;
					memcpy(body + 1, task->users[i].name, length);
					body = (s_lists_body *)((byte *)(body + 1) + length);
				}
			s_open_request *request = (s_open_request *)heap_allocate(sizeof(s_open_request), OPEN_REQUEST_TAG);
			if (request == 0)
			{
				result = E_OUTOFMEMORY;
				goto finish;
			}
			request->body = 0;
			request->on_heap = 1;
			result = web_request_send(SERVICE_PRESENCE, online_presence_method(PRESENCE_FETCH_LISTS), g_online_presence_paths[PRESENCE_SERVER], task->answer, &task->answer_size, 0, 0, (const byte *)task->body, task->body_size, REQUEST_TIMEOUT, task->event, 1, &request->request);
			if (SUCCEEDED(result))
			{
				request->next = task->requests;
				task->requests = request;
				task->state = FRIENDS_STATE_REPLY;
				goto zero;
			}
			heap_free(request);
		}
		break;
	default:
		goto zero;
	}
finish:
	if (SUCCEEDED(result))
zero:
		result = 0;
	else
failed:
		friends_task_clean_up(task);
	return result;
}

// Makes a task of one of the six kinds (FRIENDS_TASK_..) for a player. The caller sets its state. E_OUTOFMEMORY without memory.
// @retail 0x3b82cc
HRESULT c_client::friends_make_task(s_friends_task **out, void *event, dword kind, long player)
{
	*out = (s_friends_task *)memory_allocate_cleared(sizeof(s_friends_task), FRIENDS_TASK_TAG);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->event = event;
	switch (kind)
	{
	case FRIENDS_TASK_REQUEST:
		(*out)->run = &c_client::friends_request_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_LISTS:
		(*out)->run = &c_client::friends_lists_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_SENDER:
		(*out)->run = &c_client::friends_sender_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_OF_USER:
		(*out)->run = &c_client::friends_player_run;
		(*out)->cleanup = &c_client::friends_player_task_end;
		break;
	case FRIENDS_TASK_BLOCK_LIST:
		(*out)->run = &c_client::blocked_keeper_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_GET_BLOCKED:
		(*out)->run = &c_client::blocked_get_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	}
	(*out)->kind = kind;
	(*out)->player = player;
	(*out)->requests = 0;
	(*out)->friends_open = 0;
	(*out)->blocked_open = 0;
	(*out)->title_names_task = 0;
	(*out)->failed_at = 0;
	(*out)->copy = 0;
	return 0;
}

// Makes the task that fetches the lists after a logon, with memory for the lists of each new player. Without a new player it is done
// at once. E_OUTOFMEMORY without memory: `*out` is 0 then, and the task is cleaned up but not freed, as in the original; the lists
// that were made stay until friends_shut_down.
// @retail 0x3b839a
HRESULT c_client::friends_lists_start(s_user *users, void *event, s_friends_task **out)
{
	HRESULT result;
	s_friends_task *task = (s_friends_task *)out;   // the value is only for the compiler; the next call sets it
	dword count = 0;
	*out = 0;
	result = friends_make_task(&task, event, FRIENDS_TASK_LISTS, 0);
	if (FAILED(result))
		goto failed;
	task->state = FRIENDS_STATE_OPEN;
	task->users = users;
	for (dword i = 0; i < 4; i++)
		if (task->users[i].id != 0 && !(task->users[i].flags & GUEST_NUMBER) && !(players[i].flags & PLAYER_LISTS_FETCHED))
		{
			memset(&players[i], 0, sizeof(players[i]));
			players[i].user_id = task->users[i].id;
			players[i].flags |= PLAYER_NEW;
			count++;
			players[i].friends = (s_friends_list *)memory_allocate_cleared(sizeof(s_friends_list), FRIENDS_LIST_TAG);
			if (players[i].friends == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].friends->user_id = task->users[i].id;
			players[i].blocked = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), BLOCK_LIST_TAG);
			if (players[i].blocked == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].blocked->user_id = task->users[i].id;
			players[i].messages = (s_message_list *)memory_allocate_cleared(sizeof(s_message_list), MESSAGE_LIST_TAG);
			if (players[i].messages == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].flags |= PLAYER_MESSAGES_LOADING;
			events.players[i].loading = 1;
			task->body_size += strlen(users[i].name) + 1 + sizeof(s_lists_body);
		}
	if (count > 0)
	{
		task->body = (s_lists_body *)memory_allocate(task->body_size, FRIENDS_BODY_TAG);
		if (task->body == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
		task->answer_size = count * LISTS_REPLY_SIZE + ANSWER_ROOM;
		task->answer = (byte *)memory_allocate(task->answer_size, FRIENDS_BODY_TAG);
		if (task->answer == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
	}
	else
		task->state = FRIENDS_STATE_DONE;
	*out = task;
failed:
	if (FAILED(result))
		friends_task_clean_up(task);
	return result;
}

// After a change of the users: moves what is known about those who stay to their new places, frees the rest, and makes the task
// that tells the server who is gone and fetches the lists of the new ones. The friends task of a user who moves to another place ends;
// the title has to start it again. The first parameter is not used. With an error `*out` is 0 and the users are moved all the same,
// unless it was the memory for the task that was missing.
// @retail 0x3b8568
HRESULT c_client::friends_change_players(long, s_user *users, void *event, s_leave_task **out)
{
	HRESULT result;
	*out = 0;
	s_leave_task *task = (s_leave_task *)memory_allocate_cleared(sizeof(s_leave_task), FRIENDS_TASK_TAG);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task_init(task);
	task->run = &c_client::friends_leave_run;
	task->cleanup = &c_client::friends_leave_end;
	task->event = event;
	task->body = (s_leave_body *)memory_allocate_cleared(4 * sizeof(s_leave_body), FRIENDS_BODY_TAG);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->count = 0;
	{
		dword i, j;
		s_player old[4];
		memcpy(old, players, sizeof(old));
		for (i = 0; i < 4; i++)
		{
			memset(&players[i], 0, sizeof(players[i]));
			players[i].flags |= PLAYER_NEW;
		}
		for (i = 0; i < 4; i++)
		{
			qword id = old[i].user_id;
			if (id == 0)
				continue;
			if (old[i].messages != 0 && old[i].messages->event_number != 0)
			{
				network_remove_notice_event(i, old[i].messages->event_number);
				old[i].messages->event_number = 0;
			}
			for (j = 0; j < 4; j++)
				if (id == users[j].id && !(users[j].flags & GUEST_NUMBER))
				{
					players[j] = old[i];
					if (i != j)
					{
						if (old[i].task != 0)
							friends_task_clean_up(old[i].task);
						if (old[i].messages != 0 && old[i].messages->task != 0)
							message_task_set_user(old[i].messages->task, i, j);
					}
					goto next;
				}
			if (old[i].messages != 0)
			{
				messages_free_list(i, old[i].messages);
				old[i].messages = 0;
			}
			if (old[i].team != 0)
			{
				memory_free(old[i].team, TEAM_TAG);
				old[i].team = 0;
			}
			if (old[i].task != 0)
				friends_task_clean_up(old[i].task);
			if (old[i].friends != 0)
			{
				memory_free_untagged(old[i].friends);
				old[i].friends = 0;
			}
			if (old[i].blocked != 0)
			{
				memory_free_untagged(old[i].blocked);
				old[i].blocked = 0;
			}
			s_leave_body *body = &task->body[task->count];
			body->message = PRESENCE_LEAVE;
			body->size = sizeof(s_leave_body) - MESSAGE_HEAD;
			body->sequence = sequence++;
			network_poll_logon(body->address, 0);
			body->user_id = id;
			task->count++;
next:
			;
		}
	}
	result = friends_lists_start(users, event, &task->lists_task);
	if (SUCCEEDED(result))
	{
		*out = task;
		function_2d61cb(task->event);
		task = 0;
	}
done:
	if (task != 0)
		friends_leave_end(task);
	return result;
}

// Makes the task that owns the messages of the friends service; without it most functions about friends return FRIENDS_NOT_STARTED.
// E_OUTOFMEMORY without memory.
// @retail 0x3b87be
HRESULT c_client::friends_start(void *event, s_friends_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*out = 0;
	HRESULT result = friends_make_task(&friends_task, event, FRIENDS_TASK_SENDER, 0);
	if (SUCCEEDED(result))
		*out = friends_task;
	return result;
}

// Makes the task that keeps the list of one player up to date. Reads the list from the file and waits for that, and lets the other
// friends tasks run meanwhile if one of them has the file; the states of an earlier logon are cleared. FRIENDS_NOT_STARTED before
// friends_start, E_FAIL if the file has no list of this player; after an error nothing is left of the task.
// @retail 0x3b87f3
HRESULT c_client::friends_enumerate_start(long player, void *event, s_friends_task **out)
{
	HRESULT result;
	dword i;
	s_friends_list *list;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*out = 0;
	s_friends_task *task = 0;
	if (friends_task == 0)
	{
		result = FRIENDS_NOT_STARTED;
		goto done;
	}
	result = friends_make_task(&task, event, FRIENDS_TASK_OF_USER, player);
	if (FAILED(result))
		goto failed;
	while ((result = friends_file_open(task)) == 1)
	{
		if (friends_task != 0)
		{
			result = task_continue(friends_task);
			if (FAILED(result))
				goto failed;
		}
		for (i = 0; i < 4; i++)
			if (players[i].task != 0)
			{
				result = task_continue(players[i].task);
				if (FAILED(result))
					goto failed;
				if (result == ONLINE_NEWS)
					players[i].flags |= PLAYER_FRIENDS_CHANGED;
			}
	}
	if (FAILED(result))
		goto failed;
	do
		result = task_continue(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	players[player].friends = (s_friends_list *)memory_allocate_cleared(sizeof(s_friends_list), FRIENDS_LIST_TAG);
	if (players[player].friends == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	players[player].friends->user_id = players[player].user_id;
	memset(&task->query, 0, sizeof(task->query));
	task->query.key = players[player].friends;
	task->query.data = players[player].friends;
	task->query.data_size = sizeof(s_friends_list);
	result = cache_find(friends_file, &task->query);
	if (FAILED(result))
		goto failed;
	if (task->query.found != 0)
	{
		if (task->query.pending != 0)
		{
			result = cache_read(friends_file, friends_file_task, &task->query);
			if (FAILED(result))
				goto failed;
		}
	}
	else
	{
		result = E_FAIL;
		goto failed;
	}
	do
		result = task_continue(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	list = players[player].friends;
	if (players[player].flags & PLAYER_NEW)
	{
		players[player].flags &= ~(PLAYER_NEW | PLAYER_INVITES_OVER);
		for (i = 0; i < list->count; i++)
		{
			list->entries[i].state &= FRIEND_REQUEST_BITS;
			list->entries[i].title_id = 0;
			memset(&list->entries[i].session, 0, 8);
			memset(&list->entries[i].field_20, 0, 8);
			memset(&list->entries[i].invited_session, 0, 8);
		}
		friends_sort(list);
	}
	else if (players[player].flags & PLAYER_INVITES_OVER)
	{
		players[player].flags &= ~PLAYER_INVITES_OVER;
		friends_forget_our_invitations(list);
	}
	for (i = 0; i < list->count; i++)
		if (memcmp(&players[player].session, g_online_no_session, 8) != 0 && memcmp(&list->entries[i].session, &players[player].session, 8) == 0)
			list->entries[i].state &= ~FRIEND_INVITE_BITS;
	friends_file_close(task);
	do
		result = task_continue(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	friends_file_release(task);
	players[player].flags &= ~(PLAYER_FRIENDS_CHANGED | PLAYER_NEWS_FETCHED);
	task->state = FRIENDS_STATE_RUNNING;
	function_2d61cb(event);
	task->body_size = sizeof(s_news_request);
	task->body = (s_lists_body *)memory_allocate(task->body_size, FRIENDS_BODY_TAG);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	task->answer_size = FRIENDS_NEWS_ROOM;
	task->answer = (byte *)memory_allocate(task->answer_size, FRIENDS_BODY_TAG);
	if (task->answer == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	result = title_names_start(event, (s_title_names_task **)&task->title_names_task);
	if (FAILED(result))
		goto failed;
	messages_add_listener(&c_client::friends_message_removed, 0, player, task);
	if (event != 0)
		task->event_number = network_add_notice_event(player, event);
	*out = task;
	players[player].task = task;
	goto done;
failed:
	if (task != 0)
	{
		task->state = FRIENDS_STATE_DONE;
		friends_player_task_end(task);
	}
done:
	return result;
}

// Makes the task that reads the blocked users of a player for the title. `blocked` has room for 250 records of 16 bytes and is
// cleared, `*count` is set to 0; both are filled in when the task has read the file. The second parameter is not used. E_OUTOFMEMORY
// without memory.
// @retail 0x3b8b4f
HRESULT c_client::blocked_get_start(long player, long, void *event, s_friends_task **out, void *blocked, dword *count)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*out = 0;
	*count = 0;
	memset(blocked, 0, MOST_BLOCKED * sizeof(s_blocked));
	s_friends_task *task = 0;
	result = friends_make_task(&task, event, FRIENDS_TASK_GET_BLOCKED, player);
	if (FAILED(result))
		goto done;
	task->state = FRIENDS_STATE_OPEN;
	task->out = blocked;
	task->out_count = count;
	task->list = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), BLOCK_LIST_TAG);
	if (task->list == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	((s_block_list *)task->list)->user_id = players[player].user_id;
	function_2d61cb(event);
	*out = task;
	task = 0;
done:
	if (task != 0)
		friends_task_end(task);
	return result;
}

// Makes the task that keeps the blocked users of all players in the file. Without it nobody can be blocked. E_OUTOFMEMORY without
// memory.
// @retail 0x3b8c0b
HRESULT c_client::blocked_start(void *event, s_friends_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_friends_task *task = 0;
	*out = 0;
	result = friends_make_task(&task, event, FRIENDS_TASK_BLOCK_LIST, 0);
	if (FAILED(result))
		goto done;
	task->state = FRIENDS_STATE_IDLE;
	task->list = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), BLOCK_LIST_TAG);
	if (task->list == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	*out = task;
	blocked_task = task;
	task = 0;
done:
	if (task != 0)
		friends_task_end(task);
	return result;
}
