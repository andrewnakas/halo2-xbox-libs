// Online library: start of all tasks of the friends service, those for blocked users too; the lists after a logon, a change of the
// players. friends_make_task makes the tasks with the record s_friends_task. The logon calls friends_lists_start, whose task
// (friends_lists_run) fetches new players' lists, skipping guests, and friends_change_players when other users come. The title starts friends_start,
// then friends_enumerate_start for each player, and blocked_start and blocked_get_start; the run of the first task is here, those of the
// others are in friends_player_task.cpp and blocked_users.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"
#include "layout_checks.h"

// results for a user in the reply with the lists; with all three the list of messages is read again
#define k_reply_user_error ((HRESULT)0x80151200)          // becomes the result of the user, unless that is an error already
#define k_reply_user_note 0x1512f0                        // the same
#define k_reply_fetch_messages 0x1512f1                   // nothing else

#define k_lists_reply_size 0x128c              // most for one user: head, 100 friends with their names, 250 blocked users
#define k_lists_reply_head 0x10                // of it counted in its size: from result to blocked_count

// s_reply_friend.kind
#define k_reply_friend 0
#define k_reply_asked_by_us 1
#define k_reply_asks_us 2


#pragma pack(push, 4)
struct s_random_key { dword words[4]; };
CHECK_SIZE(s_random_key, 0x10);
#pragma pack(pop)

#pragma pack(push, 1)
struct s_reply_friend             // one friend in the reply of the server
{
	qword id;
	word name_size;               // 0x8
	byte kind;                    // 0xa: k_reply_friend and the two after it
};                                // the name follows
CHECK_SIZE(s_reply_friend, 0xb);

struct s_lists_body : s_message_head   // asks for the lists of a user; the name follows
{
	qword user_id;                // 0x20
	word name_size;               // 0x28
	s_console_address own_address;    // 0x2a
	dword random_id_0;            // 0x4e
	dword random_id_1;            // 0x52
	s_random_key random_key;      // 0x56
	dword friends_version;        // 0x66
	dword blocked_version;        // 0x6a
	byte unknown_6e[8];           // 0x6e: 0
	dword title_id;               // 0x76
	byte unknown_7a[0x98 - 0x7a]; // 0x7a: 0
};
CHECK_SIZE(s_lists_body, 0x98);

struct s_lists_reply : s_message_head   // the lists of one user
{
	HRESULT result;               // 0x20
	dword friends_version;        // 0x24
	word friend_count;            // 0x28
	dword blocked_version;        // 0x2a
	word blocked_count;           // 0x2e
	byte data[1];                 // 0x30
};
CHECK_SIZE(s_lists_reply, 0x31);
#pragma pack(pop)

// Frees the messages under way that are finished (run function of the task that owns them). Returns 0 while any are left, k_online_idle if
// none are, or the error of the first that has failed; that one is freed too, and the task can go on.
// @retail 0x3b5e0c
HRESULT c_client::friends_sender_run(s_friends_task *task)
{
	HRESULT result = friends_check_requests(task);
	if (FAILED(result))
		return result;
	return task->requests != 0 ? 0 : k_online_idle;
}

// Takes the list of friends from the answer of the server: `count` entries from `*data` on, which is moved after them, and sorts
// it. Returns k_online_wrong_size if there are more than 100, if a name has more than 16 bytes or if they go beyond `end`;
// k_online_unexpected if something else is wrong with them. The list is not to be used then.
// @retail 0x3b66b5
HRESULT c_client::friends_take_list(s_friends_list *list, word count, dword version, byte **data, byte *end)
{
	if (count > k_most_friends)
		return k_online_wrong_size;
	list->version = version;
	list->count = count;
	memset(list->entries, 0, sizeof(list->entries));
	for (dword i = 0; i < count; i++)
	{
		s_reply_friend *entry = (s_reply_friend *)*data;
		*data += sizeof(s_reply_friend);
		if (*data > end)
			return k_online_wrong_size;
		list->entries[i].id = entry->id;
		if (entry->kind == k_reply_friend)
			list->entries[i].state = 0;
		else if (entry->kind == k_reply_asked_by_us)
			list->entries[i].state = k_friend_asked_by_us;
		else if (entry->kind == k_reply_asks_us)
			list->entries[i].state = k_friend_asks_us;
		else
			return k_online_unexpected;
		if (entry->name_size > k_name_size || *data + entry->name_size > end)
			return k_online_wrong_size;
		memcpy(list->entries[i].name, *data, entry->name_size);
		*data += entry->name_size;
		list->entries[i].version = version;
	}
	if (!friends_list_is_valid(list, 0))
		return k_online_unexpected;
	friends_sort(list);
	return 0;
}

// True for a player whose lists have to be fetched.
#define NEEDS_LISTS(player) ((player).user_id != 0 && !((player).flags & k_player_lists_fetched))

// Lets the tasks of both files go on, that of the friends first, for friends_lists_run; goes to `finish` while either is under way, or with
// an error.
#define CONTINUE_BOTH_FILES() \
	result = task_continue(friends_file_task); \
	if (result != k_online_done) \
		goto finish; \
	result = task_continue(blocked_file_task); \
	if (result != k_online_done) \
		goto finish

// The next two are steps of friends_lists_run. FIND_LIST asks the file for the saved list of player `i`; that leaves its version in the head
// of the empty list, which is the key.
#define FIND_LIST(member, file) \
	memset(&task->query, 0, sizeof(task->query)); \
	task->query.key = players[i].member; \
	result = cache_find(file, &task->query); \
	if (FAILED(result)) \
		goto clean_up;

// STORE_LIST frees the list of player `i` if the server has the same one. Else it starts to write it, which ends the loop over the players;
// the list is freed when it is stored.
#define STORE_LIST(member, file, file_task) \
	if (players[i].member->version == k_list_not_changed) \
	{ \
		memory_free_untagged(players[i].member); \
		players[i].member = 0; \
	} \
	else \
	{ \
		task->list = players[i].member; \
		players[i].member = 0; \
		result = cache_store(file, file_task, task->list, task->list, k_save_now); \
		if (FAILED(result)) \
			goto clean_up; \
		break; \
	}

// For friends_lists_run. Marks the user's messages for another read. A result other than k_reply_fetch_messages replaces the user's
// result unless it is already an error. A player whose user is no longer in the task is passed over.
__forceinline void note_user_result(c_client *client, s_friends_task *task, const s_player *player, const s_lists_reply *reply)
{
	dword j;
	for (j = 0; j < k_most_users; j++)
		if (task->users[j].id == player->user_id && !(task->users[j].flags & k_guest_number_mask))
			break;
	if (j < k_most_users)
	{
		client->players[j].flags |= k_player_read_messages;
		if (reply->result != k_reply_fetch_messages)
		{
			if (SUCCEEDED(task->users[j].result))
				task->users[j].result = reply->result;
			client->user_marks[j] |= k_user_noted_by_presence;
		}
	}
}

// For friends_lists_run: writes the question for the lists of player `i` to `body`, with the versions of the saved ones. Returns where the next question
// can begin.
__forceinline s_lists_body *write_question(c_client *client, const s_friends_task *task, s_lists_body *body, dword i)
{
	dword length = strlen(task->users[i].name) + 1;
	memset(body, 0, length + sizeof(s_lists_body));
	body->type = k_presence_fetch_lists;
	body->size = length + sizeof(s_lists_body) - k_message_head;
	body->sequence = client->sequence++;
	client->network_poll_logon(body->online_id, 0);
	client->players[i].sequence = body->sequence;
	body->user_id = client->players[i].user_id;
	body->title_id = client->title_id;
	body->name_size = (word)length;
	XNetGetTitleXnAddr(&body->own_address);
	body->random_id_0 = client->random_id_0;
	body->random_id_1 = client->random_id_1;
	body->random_key = *(s_random_key *)client->random_key;
	body->friends_version = client->players[i].friends->version;
	body->blocked_version = client->players[i].blocked->version;
	memcpy(body + 1, task->users[i].name, length);
	return (s_lists_body *)((byte *)(body + 1) + length);
}

// Ends friends_lists_run with an error.
#define END_WITH(error) \
	{ \
		result = error; \
		goto clean_up; \
	}

// Fetches the lists of friends and blocked users after a logon: takes the versions of the saved lists from the files, asks the server for the
// lists of all new players at once, and saves those that have changed. The states follow in the order open, find, reply, saved (once, and
// again after each list that is written), close, done. Returns 0 while it works, k_online_done at the end. After an error the task is cleaned
// up, but not freed; the lists that the players still have stay in memory then.
// @retail 0x3b7462
HRESULT c_client::friends_lists_run(s_friends_task *task)
{
	HRESULT result = 0;
	dword i;
	switch (task->state)           // the first state is k_friends_state_open, further below
	{
	case k_friends_state_saved:
		// waits until the last list is stored, then stores the next one; when none is left it closes both files
		CONTINUE_BOTH_FILES();
		if (task->list != 0)
		{
			memory_free_untagged(task->list);
			task->list = 0;
		}
		// the next list that has changed, or has no version yet, is written; one that has not is freed. The list of friends of a player who
		// has a friends task, be it at an end or not, is left alone
		for (i = 0; i < k_most_users; i++)
		{
			if (players[i].friends != 0 && !friends_task_exists(i))
			{
				STORE_LIST(friends, friends_file, friends_file_task)
			}
			if (players[i].blocked != 0)
			{
				STORE_LIST(blocked, blocked_file, blocked_file_task)
			}
		}
		if (task->list != 0)
			goto still_running;
		result = friends_file_close(task);
		if (FAILED(result))
			goto clean_up;
		result = blocked_file_close(task);
		if (FAILED(result))
			goto clean_up;
		task->state = k_friends_state_close;
		// falls through to the next case
	case k_friends_state_close:
		// waits until both files are closed
		CONTINUE_BOTH_FILES();
		friends_file_release(task);
		blocked_file_release(task);
		task->state = k_friends_state_done;
		// falls through to the next case
	case k_friends_state_done:
		result = k_online_done;
		goto clean_up;
	case k_friends_state_reply:
		{
			// waits for the answer, takes the lists out of it, and goes on to store them
			s_lists_reply *data = 0;
			dword status = 0;
			dword count = 0;
			qword size, total;
			s_lists_reply *reply;
			result = task_continue(task->requests->request);
			if (result == 0)
				goto still_running;
			if (FAILED(result))
				goto clean_up;
			if (result != k_online_done)
				goto finish;
			result = web_request_get_results(task->requests->request, (byte **)&data, 0, &size, &total, &status, 0);
			if (FAILED(result))
				goto clean_up;
			if (data == 0 || status != k_http_ok)
				END_WITH(E_FAIL)
			for (i = 0; i < k_most_users; i++)
				if (NEEDS_LISTS(players[i]))
					count++;
			// one reply for each player who was asked for, one after the other
			reply = data;
			for (dword k = 0, offset = 0; k < count; k++)
			{
				s_player *player;
				byte *cursor, *end;
				offset += k_message_head;
				if (offset > size || reply->size < k_lists_reply_head)
					END_WITH(k_online_wrong_size)
				offset += reply->size;
				if (offset > size)
					END_WITH(k_online_wrong_size)
				player = friends_find_player_by_sequence(reply->sequence);
				if (player == 0)
					END_WITH(k_online_wrong_size)
				cursor = reply->data;
				end = cursor + reply->size - k_lists_reply_head;
				// some results are for the user, any other error ends the task
				if (FAILED(reply->result) || reply->result == k_reply_user_note || reply->result == k_reply_fetch_messages)
				{
					switch (reply->result)
					{
					case k_reply_user_error:
					case k_reply_user_note:
					case k_reply_fetch_messages:
						note_user_result(this, task, player, reply);
						break;
					default:
						result = reply->result;
						goto finish;
					}
				}
				// a list comes only if the saved one has another version
				if (player->friends->version != reply->friends_version)
				{
					result = friends_take_list(player->friends, reply->friend_count, reply->friends_version, &cursor, end);
					if (FAILED(result))
						goto clean_up;
				}
				else if (player->friends->version != k_list_no_version)
					player->friends->version = k_list_not_changed;
				if (player->blocked->version != reply->blocked_version)
				{
					result = blocked_take_list(player->blocked, reply->blocked_count, reply->blocked_version, &cursor, end);
					if (FAILED(result))
						goto clean_up;
					if (cursor != end)
						END_WITH(k_online_wrong_size)
				}
				else if (player->blocked->version != k_list_no_version)
					player->blocked->version = k_list_not_changed;
				player->flags |= k_player_lists_fetched;
				reply = (s_lists_reply *)((byte *)reply + reply->size + k_message_head);
			}
			task_close(task->requests->request);
			heap_free(task->requests);
			task->requests = 0;
			SetEvent(task->event);
			task->state = k_friends_state_saved;
			goto still_running;
		}
	case k_friends_state_open:
		// the beginning: opens both files; if another task has one of them, it is tried again at the next call
		result = friends_file_open(task);
		if (result != 0)
		{
			SetEvent(task->event);
			goto finish;
		}
		result = blocked_file_open(task);
		if (result != 0)
		{
			SetEvent(task->event);
			goto finish;
		}
		task->state = k_friends_state_find;
		// falls through to the next case
	case k_friends_state_find:
		{
			// waits until both files are open, then asks the server
			CONTINUE_BOTH_FILES();
			// the versions of the saved lists; the lists themselves are not read
			for (i = 0; i < k_most_users; i++)
				if (NEEDS_LISTS(players[i]))
				{
					FIND_LIST(friends, friends_file)
					FIND_LIST(blocked, blocked_file)
				}
			// one question for each player, all in one request
			s_lists_body *body = (s_lists_body *)task->body;
			for (i = 0; i < k_most_users; i++)
				if (NEEDS_LISTS(players[i]))
					body = write_question(this, task, body, i);
			// sends it; the answer is taken in the state reply
			s_open_request *request = (s_open_request *)heap_allocate(sizeof(s_open_request), k_open_request_tag);
			if (request == 0)
			{
				result = E_OUTOFMEMORY;
				goto finish;
			}
			request->body = 0;
			request->on_heap = 1;
			result = web_request_send(k_service_presence, online_presence_method(k_presence_fetch_lists),
				g_online_presence_paths[k_presence_server], task->answer, &task->answer_size, 0, 0, (const byte *)task->body, task->body_size,
				k_request_timeout, task->event, k_from_own_heap, &request->request);
			if (SUCCEEDED(result))
			{
				request->next = task->requests;
				task->requests = request;
				task->state = k_friends_state_reply;
				goto still_running;
			}
			heap_free(request);
		}
		break;
	default:
		goto still_running;
	}
	// Both completion and failure go through `clean_up`. At `finish` any success means the task is still running.
finish:
	if (SUCCEEDED(result))
		goto still_running;
clean_up:
	friends_task_clean_up(task);
	goto done;
still_running:      // A pending file operation or a request just sent needs another call.
	result = 0;
done:               // Cleanup leaves the final result intact.
	return result;
}

// Makes a friends task and sets its run and cleanup functions according to its kind (k_friends_task_..).
// The state starts at 0. The caller sets it if needed. The sender leaves it at 0. No caller asks for k_friends_task_request.
// Returns E_OUTOFMEMORY if the allocation fails.
// @retail 0x3b82cc
HRESULT c_client::friends_make_task(s_friends_task **out, void *event, dword kind, long player)
{
	*out = (s_friends_task *)memory_allocate_cleared(sizeof(s_friends_task), k_friends_task_tag);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->event = event;
	switch (kind)
	{
	case k_friends_task_request:
		(*out)->run = &c_client::friends_request_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case k_friends_task_lists:
		(*out)->run = &c_client::friends_lists_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case k_friends_task_sender:
		(*out)->run = &c_client::friends_sender_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case k_friends_task_of_user:
		(*out)->run = &c_client::friends_player_run;
		(*out)->cleanup = &c_client::friends_player_task_end;
		break;
	case k_friends_task_block_list:
		(*out)->run = &c_client::blocked_keeper_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case k_friends_task_get_blocked:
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

// Makes the task that fetches the lists after a logon, with memory for the lists of each new player. Without a new player it is done at once.
// `users` has to stay until the task ends: it reads the names of the players there, and enters what the server says about a user, unless that
// one has an error already. Returns E_OUTOFMEMORY without memory; the lists that were made so far stay with the players. As in the original the
// task itself is lost if there is no memory for its lists or for the request: it is cleaned up but not freed, and `*out` is 0, so that nobody
// can close it. If the task ends before it sets k_player_lists_fetched for a player, another attempt for that player clears the old
// pointers before it allocates new lists.
// @retail 0x3b839a
HRESULT c_client::friends_lists_start(s_user *users, void *event, s_friends_task **out)
{
	HRESULT result;
	s_friends_task *task = (s_friends_task *)out;   // this value has no meaning; the next call sets it
	dword count = 0;
	*out = 0;
	result = friends_make_task(&task, event, k_friends_task_lists, 0);
	if (FAILED(result))
		goto failed;
	task->state = k_friends_state_open;
	task->users = users;
	// the empty lists of each new player, and the size of the question for each
	for (dword i = 0; i < k_most_users; i++)
		if (task->users[i].id != 0 && !(task->users[i].flags & k_guest_number_mask) && !(players[i].flags & k_player_lists_fetched))
		{
			memset(&players[i], 0, sizeof(players[i]));
			players[i].user_id = task->users[i].id;
			players[i].flags |= k_player_new;
			count++;
			players[i].friends = (s_friends_list *)memory_allocate_cleared(sizeof(s_friends_list), k_friends_list_tag);
			if (players[i].friends == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].friends->user_id = task->users[i].id;
			players[i].blocked = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), k_block_list_tag);
			if (players[i].blocked == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].blocked->user_id = task->users[i].id;
			players[i].messages = (s_message_list *)memory_allocate_cleared(sizeof(s_message_list), k_message_list_tag);
			if (players[i].messages == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].flags |= k_player_messages_loading;
			events.players[i].loading = 1;
			task->body_size += strlen(users[i].name) + 1 + sizeof(s_lists_body);
		}
	// room for the request and the answer
	if (count > 0)
	{
		task->body = (s_lists_body *)memory_allocate(task->body_size, k_friends_body_tag);
		if (task->body == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
		task->answer_size = count * k_lists_reply_size + k_answer_room;
		task->answer = (byte *)memory_allocate(task->answer_size, k_friends_body_tag);
		if (task->answer == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
	}
	else
		task->state = k_friends_state_done;
	*out = task;
failed:
	if (FAILED(result))
		friends_task_clean_up(task);
	return result;
}

// Brings s_player up to date when the users have changed: moves what is known about those who stay to their new places, frees what is known
// about the others, and makes the task that tells the server who is gone and fetches the lists of the new ones. The friends task of a user who
// moves to another place ends; the title has to start it again. With an error `*out` is 0 and the users are moved anyway, unless it was the
// memory for the task or for its message that was missing. The changes of the blocked users that were still to be written (s_player.changes)
// are lost for those who are gone, see friends_shut_down.
// @retail 0x3b8568
HRESULT c_client::friends_change_players(const s_user *unused_old_users, s_user *users, void *event, s_leave_task **out)
{
	HRESULT result;
	*out = 0;
	s_leave_task *task = (s_leave_task *)memory_allocate_cleared(sizeof(s_leave_task), k_friends_task_tag);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task_init(task);
	task->run = &c_client::friends_leave_run;
	task->cleanup = &c_client::friends_leave_end;
	task->event = event;
	task->body = (s_leave_body *)memory_allocate_cleared(k_most_users * sizeof(s_leave_body), k_friends_body_tag);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->count = 0;
	{
		dword i, j;
		s_player old[k_most_users];
		// all four places start empty; what was known is kept aside
		memcpy(old, players, sizeof(old));
		for (i = 0; i < k_most_users; i++)
		{
			memset(&players[i], 0, sizeof(players[i]));
			players[i].flags |= k_player_new;
		}
		for (i = 0; i < k_most_users; i++)
		{
			qword id = old[i].user_id;
			if (id == 0)
				continue;
			if (old[i].messages != 0 && old[i].messages->event_number != 0)
			{
				network_remove_notice_event(i, old[i].messages->event_number);
				old[i].messages->event_number = 0;
			}
			// Who stays takes the rest along to the new place. If that is another one, the task for the friends ends, and the task for the
			// messages learns the new number.
			for (j = 0; j < k_most_users; j++)
				if (id == users[j].id && !(users[j].flags & k_guest_number_mask))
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
			// for a departing player, free the lists and team data and prepare the message that friends_leave_run sends
			if (old[i].messages != 0)
			{
				messages_free_list(i, old[i].messages);
				old[i].messages = 0;
			}
			if (old[i].team != 0)
			{
				memory_free(old[i].team, k_team_tag);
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
			s_leave_body *body;
			body = &task->body[task->count];
			body->type = k_presence_leave;
			body->size = sizeof(s_leave_body) - k_message_head;
			body->sequence = sequence++;
			network_poll_logon(body->online_id, 0);
			body->user_id = id;
			task->count++;
next:               // A player who stayed skips the departure notice.
			;
		}
	}
	// With all the moves settled, request lists for the new lineup.
	result = friends_lists_start(users, event, &task->lists_task);
	if (SUCCEEDED(result))
	{
		*out = task;
		SetEvent(task->event);
		task = 0;
	}
done:               // A failed start leaves the task here to close.
	if (task != 0)
		friends_leave_end(task);
	return result;
}

// Makes the task that owns the messages of the friends service; without it most functions about friends return k_friends_not_started.
// Returns E_OUTOFMEMORY without memory.
// @retail 0x3b87be
HRESULT c_client::friends_start(void *event, s_friends_task **out)
{
	if (this == 0)
		return k_online_not_started;
	*out = 0;
	HRESULT result = friends_make_task(&friends_task, event, k_friends_task_sender, 0);
	if (SUCCEEDED(result))
		*out = friends_task;
	return result;
}

// Makes the task that keeps the list of one player up to date. Reads the list from the file and waits for that, and lets the other
// friends tasks run meanwhile if one of them has the file; the states of an earlier logon are cleared. Returns k_friends_not_started before
// friends_start, E_FAIL if the file has no list of this player; after an error nothing is left of the task. That the player has no such task
// yet is not checked.
// @retail 0x3b87f3
HRESULT c_client::friends_enumerate_start(long player, void *event, s_friends_task **out)
{
	HRESULT result;
	dword i;
	s_friends_list *list;
	if (this == 0)
		return k_online_not_started;
	*out = 0;
	s_friends_task *task = 0;
	if (friends_task == 0)
	{
		result = k_friends_not_started;
		goto done;
	}
	result = friends_make_task(&task, event, k_friends_task_of_user, player);
	if (FAILED(result))
		goto failed;
	// the file: the tasks that may have it run on until it is free
	while ((result = friends_file_open(task)) == k_file_in_use)
	{
		if (friends_task != 0)
		{
			result = task_continue(friends_task);
			if (FAILED(result))
				goto failed;
		}
		for (i = 0; i < k_most_users; i++)
			if (players[i].task != 0)
			{
				result = task_continue(players[i].task);
				if (FAILED(result))
					goto failed;
				if (result == k_online_news)
					players[i].flags |= k_player_friends_changed;
			}
	}
	if (FAILED(result))
		goto failed;
	RUN_TO_END(friends_file_task);
	if (FAILED(result))
		goto failed;
	// the list of the player
	players[player].friends = (s_friends_list *)memory_allocate_cleared(sizeof(s_friends_list), k_friends_list_tag);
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
	RUN_TO_END(friends_file_task);
	if (FAILED(result))
		goto failed;
	// what does not count anymore: after a new logon all but the friend requests, else what has ended while no task ran
	list = players[player].friends;
	if (players[player].flags & k_player_new)
	{
		players[player].flags &= ~(k_player_new | k_player_invites_over);
		for (i = 0; i < list->count; i++)
		{
			list->entries[i].state &= k_friend_request_bits;
			list->entries[i].title_id = 0;
			memset(&list->entries[i].session, 0, sizeof(list->entries[i].session));
			memset(&list->entries[i].invitation_data, 0, sizeof(list->entries[i].invitation_data));
			memset(&list->entries[i].invited_session, 0, sizeof(list->entries[i].invited_session));
		}
		friends_sort(list);
	}
	else if (players[player].flags & k_player_invites_over)
	{
		players[player].flags &= ~k_player_invites_over;
		friends_forget_our_invitations(list);
	}
	for (i = 0; i < list->count; i++)
		if (memcmp(&players[player].session, g_online_no_session, k_session_size) != 0
			&& memcmp(&list->entries[i].session, &players[player].session, k_session_size) == 0)
			list->entries[i].state &= ~k_friend_invite_bits;
	friends_file_close(task);
	RUN_TO_END(friends_file_task);
	if (FAILED(result))
		goto failed;
	friends_file_release(task);
	// what the task needs to ask for news, and who wakes it
	players[player].flags &= ~(k_player_friends_changed | k_player_news_fetched);
	task->state = k_friends_state_running;
	SetEvent(event);
	task->body_size = sizeof(s_news_request);
	task->body = (s_news_request *)memory_allocate(task->body_size, k_friends_body_tag);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	task->answer_size = k_friends_news_room;
	task->answer = (byte *)memory_allocate(task->answer_size, k_friends_body_tag);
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
failed:             // A failed start closes any task it has already made.
	if (task != 0)
	{
		task->state = k_friends_state_done;
		friends_player_task_end(task);
	}
done:               // Only a successful start leaves a new task with the player.
	return result;
}

// Makes the task that reads the blocked users of a player for the title. `blocked` has room for 250 records of 16 bytes and is
// cleared, `*count` is set to 0; both are filled in when the task has read the file. The second parameter is not used. Returns E_OUTOFMEMORY
// without memory.
// @retail 0x3b8b4f
HRESULT c_client::blocked_get_start(long player, long, void *event, s_friends_task **out, void *blocked, dword *count)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	*out = 0;
	*count = 0;
	memset(blocked, 0, k_most_blocked * sizeof(s_blocked));
	s_friends_task *task = 0;
	result = friends_make_task(&task, event, k_friends_task_get_blocked, player);
	if (FAILED(result))
		goto done;
	task->state = k_friends_state_open;
	task->out = blocked;
	task->out_count = count;
	task->list = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), k_block_list_tag);
	if (task->list == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	((s_block_list *)task->list)->user_id = players[player].user_id;
	SetEvent(event);
	*out = task;
	task = 0;
done:
	if (task != 0)
		friends_task_end(task);
	return result;
}

// Makes the task that keeps the blocked users of all players in the file. Without it blocked_block_user and blocked_unblock_user do
// nothing. Returns E_OUTOFMEMORY without memory.
// @retail 0x3b8c0b
HRESULT c_client::blocked_start(void *event, s_friends_task **out)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_friends_task *task = 0;
	*out = 0;
	result = friends_make_task(&task, event, k_friends_task_block_list, 0);
	if (FAILED(result))
		goto done;
	task->state = k_friends_state_idle;
	task->list = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), k_block_list_tag);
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
