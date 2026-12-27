// Online library: the task that keeps the list of one player up to date, and the news it takes from the server.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#define RETRY_TIME 30000                     // ms after a failure

// kinds of news about friends
#define NEWS_LIST_0 0                        // both are changes of the list
#define NEWS_LIST_1 1
#define NEWS_STATES 2
#define NEWS_INVITATIONS 3
#define NEWS_ANSWERS 4                       // to the user's invitations

// kinds of changes of the list
#define CHANGE_NOTHING 0
#define CHANGE_ASKED_BY_US 1                 // the user's request has arrived, or has failed
#define CHANGE_ASKS_US 2
#define CHANGE_FRIEND 3
#define CHANGE_REMOVED_4 4                   // both take the friend out of the list
#define CHANGE_REMOVED_5 5

#pragma pack(push, 1)
struct s_friends_news             // 0x3e bytes: news about the friends of a user
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
	word kind;                    // 0x28: NEWS_..
	HRESULT result;               // 0x2a
	byte unknown_2e[6];
	word entry_count;             // 0x34
	dword unknown_36;
	dword counter_count;          // 0x3a
};                                // the counters follow, then the entries

struct s_entry_header { dword unknown_00; word size; };

struct s_change_entry             // a change of the list of friends
{
	dword version;
	qword id;                     // 0x4
	word kind;                    // 0xc: CHANGE_..
	HRESULT result;               // 0xe
	word name_size;               // 0x12
	char name[1];                 // 0x14
};

struct s_state_entry              // what a friend does; two blobs at the end
{
	qword id;
	dword title_id;               // 0x8
	dword state;                  // 0xc
	qword session;                // 0x10
	word first_size;              // 0x18
	word second_size;             // 0x1a
	byte data[1];                 // 0x1c
};

struct s_invite_entry             // 0x1c bytes: a friend invites the user
{
	qword id;
	qword session;                // 0x8
	dword title_id;               // 0x10
	qword field_14;
};

struct s_answer_entry { qword id; byte unknown_08[0x10]; word accepted; }; // 0x1a bytes
#pragma pack(pop)

// Clean-up of the task of a player: lets it write the list into the file, then frees both.
// @retail 0x3b661a
void c_client::friends_player_task_end(s_friends_task *task)
{
	if (task->state != FRIENDS_STATE_DONE)
	{
		if (task->state == FRIENDS_STATE_RUNNING || task->state == FRIENDS_STATE_STOP)
			task->state = FRIENDS_STATE_SAVE_OPEN;
		while (task_continue(task) == 0)
			;
	}
	messages_remove_listener(&c_client::friends_message_removed, 0, task->player, task);
	friends_task_clean_up(task);
	players[task->player].flags &= ~PLAYER_BUSY;
	if (players[task->player].friends != 0)
	{
		memory_free_untagged(players[task->player].friends);
		players[task->player].friends = 0;
	}
	players[task->player].task = 0;
	memory_free(task, FRIENDS_TASK_TAG);
}

// Takes the news about friends from the notification server: changes of the list, states, invitations, answers. The counters
// that come with them go to the network library.
// @retail 0x3b7b95
HRESULT c_client::friends_take_news(s_friends_news *notice, qword size)
{
	HRESULT result;
	if (size < sizeof(s_friends_news) || size != notice->size + MESSAGE_HEAD)
	{
		result = ONLINE_WRONG_SIZE;
		goto done;
	}
	result = notice->result;
	if (FAILED(result))
	{
		result = ONLINE_UNEXPECTED;
		goto done;
	}
	{
		s_player *state = friends_find_player(notice->user_id);
		byte *end = (byte *)notice + notice->size + MESSAGE_HEAD;
		byte *data = (byte *)((dword *)(notice + 1) + notice->counter_count);
		if (data > end)
		{
			result = ONLINE_WRONG_SIZE;
			goto done;
		}
		network_store_notices(friends_find_player_index(notice->user_id), (dword *)(notice + 1), notice->counter_count);
		for (word i = 0; i < notice->entry_count; i++)
		{
			s_entry_header *header = (s_entry_header *)data;
			data += sizeof(s_entry_header);
			if (data > end)
			{
				result = ONLINE_WRONG_SIZE;
				goto done;
			}
			byte *next = data + header->size;
			switch (notice->kind)
			{
			case NEWS_LIST_0:
			case NEWS_LIST_1:
				{
					s_change_entry *entry = (s_change_entry *)data;
					byte *name = data + 0x14;
					data += 0x14;
					if (data > end || data > next)
					{
						result = ONLINE_WRONG_SIZE;
						goto done;
					}
					dword name_size = entry->name_size;
					data += name_size;
					if (data > end || data > next)
					{
						result = ONLINE_WRONG_SIZE;
						goto done;
					}
					switch (entry->kind)
					{
					case CHANGE_NOTHING:
						break;
					case CHANGE_ASKED_BY_US:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(state->friends, entry->id, (char *)name, name_size, FRIEND_ASKED_BY_US, entry->version);
						if (state->request_by_name != 0)
							friends_request_by_name_done(state->request_by_name, entry->result);
						break;
					case CHANGE_ASKS_US:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(state->friends, entry->id, (char *)name, name_size, FRIEND_ASKS_US, entry->version);
						break;
					case CHANGE_FRIEND:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(state->friends, entry->id, (char *)name, name_size, 0, entry->version);
						break;
					case CHANGE_REMOVED_4:
					case CHANGE_REMOVED_5:
						if (SUCCEEDED(entry->result))
							result = friends_remove_entry(state->friends, entry->id, entry->version);
						break;
					default:
						result = E_INVALIDARG;
						break;
					}
				}
				break;
			case NEWS_STATES:
				{
					s_state_entry *entry = (s_state_entry *)data;
					byte *blob = data + 0x1c;
					data += 0x1c;
					if (data > end || data > next)
					{
						result = ONLINE_WRONG_SIZE;
						goto done;
					}
					data += entry->second_size + entry->first_size;
					if (data > end || data > next)
					{
						result = ONLINE_WRONG_SIZE;
						goto done;
					}
					if (entry->second_size <= 8 && entry->first_size <= 0x18)
						friends_set_state(state->friends, entry->id, entry->title_id, entry->state, entry->session, entry->second_size, entry->data + entry->first_size, entry->first_size, blob);
				}
				break;
			case NEWS_INVITATIONS:
				{
					s_invite_entry *entry = (s_invite_entry *)data;
					data += sizeof(s_invite_entry);
					if (data > end || data > next)
					{
						result = ONLINE_WRONG_SIZE;
						goto done;
					}
					friends_set_invitation(state->friends, entry->id, entry->title_id, entry->session, entry->field_14);
				}
				break;
			case NEWS_ANSWERS:
				{
					s_answer_entry *entry = (s_answer_entry *)data;
					data += sizeof(s_answer_entry);
					if (data > end || data > next)
					{
						result = ONLINE_WRONG_SIZE;
						goto done;
					}
					if (entry->accepted == 0)
						friends_change_marks(state->friends, entry->id, 0, FRIEND_REFUSED);
					else
						friends_change_marks(state->friends, entry->id, 0, FRIEND_ACCEPTED);
				}
				break;
			}
			if (data != next)
			{
				result = ONLINE_WRONG_SIZE;
				goto done;
			}
		}
		if (data != end)
			result = ONLINE_WRONG_SIZE;
	}
done:
	return result;
}

// Run of the task of one player: asks for news when some wait and tells the title when the list has changed. At the end it
// writes the list into the file.
// @retail 0x3b7e92
HRESULT c_client::friends_player_run(s_friends_task *task)
{
	HRESULT result;
	s_friends_news *data = 0;
	dword status = 0;
	players[task->player].flags |= PLAYER_BUSY;
	if (task->title_names_task != 0 && task_continue(task->title_names_task) == ONLINE_NEWS)
		players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
	switch (task->state)
	{
	case FRIENDS_STATE_SAVE_OPEN:
		result = friends_file_open(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = FRIENDS_STATE_SAVE;
	case FRIENDS_STATE_SAVE:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		{
			s_friends_list *list = players[task->player].friends;
			if (list != 0)
			{
				if (!friends_list_is_valid(list, 0))
					list->version = 0;
				task->list = (s_block_list *)players[task->player].friends;
				players[task->player].friends = 0;
				result = cache_store(friends_file, friends_file_task, task->list, task->list, 1);
				if (FAILED(result))
					goto failed;
			}
		}
		task->state = FRIENDS_STATE_SAVED;
	case FRIENDS_STATE_SAVED:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		if (task->list != 0)
		{
			memory_free_untagged(task->list);
			task->list = 0;
		}
		result = friends_file_close(task);
		if (FAILED(result))
			goto failed;
		task->state = FRIENDS_STATE_SAVE_CLOSE;
	case FRIENDS_STATE_SAVE_CLOSE:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		friends_file_release(task);
		task->state = FRIENDS_STATE_DONE;
	case FRIENDS_STATE_DONE:
		result = ONLINE_DONE;
		goto failed;
	case FRIENDS_STATE_STOP:
		if (task->requests == 0)
		{
			task->state = FRIENDS_STATE_SAVE_OPEN;
			function_2d61cb(task->event);
			break;
		}
	case FRIENDS_STATE_RUNNING:
		if (memcmp(&players[task->player].last_session, &players[task->player].session, 8) != 0)
		{
			friends_forget_our_invitations(players[task->player].friends);
			players[task->player].last_session = players[task->player].session;
			players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
		}
		if (task->requests == 0)
		{
			if (!(players[task->player].flags & PLAYER_NEWS_FETCHED) && !(network_get_first_notice(task->player) & 3))
			{
				players[task->player].flags |= PLAYER_NEWS_FETCHED;
				players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
				function_2d61cb(task->event);
				break;
			}
			if (task->failed_at == 0 || function_3314b0() - task->failed_at >= RETRY_TIME)
			{
				task->failed_at = 0;
				result = friends_fetch_waiting_news(task);
				if (FAILED(result))
				{
					task->failed_at = function_3314b0();
					goto finish;
				}
				if (task->requests != 0)
					function_2d61cb(task->event);
			}
		}
		if (task->requests != 0)
		{
			qword size, total;
			result = task_continue(task->requests->request);
			if (result == 0)
				goto finish;
			if (result == ONLINE_DONE)
			{
				result = web_request_get_results(task->requests->request, (byte **)((void **)&data), 0, &size, &total, &status, 0);
				if (data == 0 || status != HTTP_OK)
				{
					task->failed_at = function_3314b0();
					result = ONLINE_UNEXPECTED;
				}
			}
			else if (FAILED(result))
				task->failed_at = function_3314b0();
			if (SUCCEEDED(result))
			{
				if (SUCCEEDED(friends_take_news(data, size)))
					players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
				else
					task->failed_at = function_3314b0();
			}
			if (task->requests != 0)
			{
				task_close(task->requests->request);
				heap_free(task->requests);
				task->requests = 0;
			}
		}
		if (task->state == FRIENDS_STATE_STOP)
		{
			task->state = FRIENDS_STATE_SAVE_OPEN;
			function_2d61cb(task->event);
			players[task->player].flags &= ~PLAYER_FRIENDS_CHANGED;
			break;
		}
		if (task->failed_at == 0 || function_3314b0() - task->failed_at >= RETRY_TIME)
		{
			result = friends_fetch_waiting_news(task);
			if (FAILED(result))
				goto failed;
		}
	default:
		result = 0;
		goto finish;
	}
	goto ready;
finish:
	if (SUCCEEDED(result))
	{
ready:
		if ((players[task->player].flags & PLAYER_FRIENDS_CHANGED) && (players[task->player].flags & PLAYER_NEWS_FETCHED) && task->state == FRIENDS_STATE_RUNNING)
		{
			players[task->player].flags &= ~PLAYER_FRIENDS_CHANGED;
			result = ONLINE_NEWS;
		}
		else
			result = 0;
		players[task->player].busy = task->state != FRIENDS_STATE_RUNNING;
	}
	else
failed:
		friends_task_clean_up(task);
	return result;
}
