// Online library: the task that keeps the list of one player up to date, and the news it takes from the server. The task is made by
// friends_enumerate_start (friends_start.cpp). friends_player_run is its run; it hands the answers to friends_take_news. When
// friends_enumerate_finish asks for the end it writes the list into the file, and friends_player_task_end frees the task.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"
#include "layout_checks.h"

#define k_retry_time 30000                     // ms after a failure

// the data of the title in the news about a friend come in two parts
#define k_most_first_data 0x18
#define k_most_second_data 8

// kinds of changes of the list
#define k_change_nothing 0
#define k_change_asked_by_us 1                 // the user's request has arrived, or has failed
#define k_change_asks_us 2
#define k_change_friend 3
#define k_change_removed_4 4                   // this one and the next both take the friend out of the list
#define k_change_removed_5 5

#pragma pack(push, 1)
struct s_friends_news             // 0x3e bytes: news about the friends of a user; s_peer_news has the same head
{
	dword type;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte online_id[k_online_id_size];    // 0xc: as in s_news_request, which asks for this; nothing here reads it
	qword user_id;                // 0x20
	word kind;                    // 0x28: k_news_..
	HRESULT result;               // 0x2a
	byte request_limits_slot[6];  // 0x2e: most and room in s_news_request. The reply reader skips both.
	word entry_count;             // 0x34
	dword unused_36;
	dword counter_count;          // 0x3a: in dwords
};                                // the counters follow (see player_events.cpp), then the entries
CHECK_SIZE(s_friends_news, 0x3e);

struct s_entry_header { dword type_slot; word size; };    // as in s_peer_entry_head. The reader uses only the size in bytes.
CHECK_SIZE(s_entry_header, 0x6);

struct s_change_entry             // a change of the list of friends
{
	dword version;
	qword id;                     // 0x4
	word kind;                    // 0xc: k_change_..
	HRESULT result;               // 0xe
	word name_size;               // 0x12
	char name[1];                 // 0x14
};
CHECK_SIZE(s_change_entry, 0x15);

struct s_state_entry              // what a friend does; the data of the friend's title are in two parts at the end
{
	qword id;
	dword title_id;               // 0x8
	dword state;                  // 0xc
	qword session;                // 0x10
	word first_size;              // 0x18
	word second_size;             // 0x1a
	byte data[1];                 // 0x1c
};
CHECK_SIZE(s_state_entry, 0x1d);

struct s_invite_entry             // 0x1c bytes: a friend invites the user
{
	qword id;
	qword session;                // 0x8
	dword title_id;               // 0x10
	qword invitation_data;        // 0x14: goes into s_friend.invitation_data
};
CHECK_SIZE(s_invite_entry, 0x1c);

struct s_answer_entry { qword id; byte unused_08[0x10]; word accepted; };  // a friend's answer to the user
CHECK_SIZE(s_answer_entry, 0x1a);
#pragma pack(pop)

#define k_change_head 0x14                     // sizes of these entries without their names and data
#define k_state_head 0x1c

// Lets the task of a player write the list into the file, waits for that, then frees both (cleanup function of the task). If the title has not
// ended the task before, news that is on its way is given up. As in the original this goes by the place that the player of the task had: if
// the users have changed since, it frees the list of friends of the player who has the place now, and takes that player for one without a
// friends task.
// @retail 0x3b661a
void c_client::friends_player_task_end(s_friends_task *task)
{
	if (task->state != k_friends_state_done)
	{
		if (task->state == k_friends_state_running || task->state == k_friends_state_stop)
			task->state = k_friends_state_save_open;
		while (task_continue(task) == 0)
			;
	}
	messages_remove_listener(&c_client::friends_message_removed, 0, task->player, task);
	friends_task_clean_up(task);
	players[task->player].flags &= ~k_player_busy;
	if (players[task->player].friends != 0)
	{
		memory_free_untagged(players[task->player].friends);
		players[task->player].friends = 0;
	}
	players[task->player].task = 0;
	memory_free(task, k_friends_task_tag);
}

// Leaves friends_take_news if what was just read goes beyond the reply (`end`) or beyond its own entry (`next`).
#define CHECK_BOUNDS() \
	if (data > end || data > next) \
	{ \
		result = k_online_wrong_size; \
		goto done; \
	}

// True if the server may be asked for news: nothing has failed, or that was at least 30 seconds ago.
#define MAY_FETCH_NEWS(task) ((task)->failed_at == 0 || GetTickCount() - (task)->failed_at >= k_retry_time)

// Takes the news about friends from the notification server: changes of the list, states, invitations, answers. The counters that come with them
// go to the network library. Returns k_online_wrong_size if the sizes do not fit; the entries in front of that place are used anyway, and so is
// one whose size is larger than what is in it, but not one that goes beyond its size. Returns k_online_unexpected if the server reports an
// error. An unknown change of the list gives E_INVALIDARG, but that and an error of friends_set_entry are forgotten if a good change follows. A
// state with too much data is passed over, and an error of friends_set_state is not noticed. As in the original nothing tests whether the user
// that the answer of the server names is one of the four on this console.
// @retail 0x3b7b95
HRESULT c_client::friends_take_news(s_friends_news *notice, qword size)
{
	HRESULT result;
	if (size < sizeof(s_friends_news) || size != notice->size + k_message_head)
	{
		result = k_online_wrong_size;
		goto done;
	}
	result = notice->result;
	if (FAILED(result))
	{
		result = k_online_unexpected;
		goto done;
	}
	{
		// the head: whose news it is, and the counters; the entries are after them
		s_player *player = friends_find_player(notice->user_id);
		byte *end = (byte *)notice + notice->size + k_message_head;
		byte *data = (byte *)((dword *)(notice + 1) + notice->counter_count);
		if (data > end)
		{
			result = k_online_wrong_size;
			goto done;
		}
		network_store_notices(friends_find_player_index(notice->user_id), (dword *)(notice + 1), notice->counter_count);
		for (word i = 0; i < notice->entry_count; i++)
		{
			s_entry_header *header = (s_entry_header *)data;
			data += sizeof(s_entry_header);
			if (data > end)
			{
				result = k_online_wrong_size;
				goto done;
			}
			byte *next = data + header->size;
			// each case reads one entry and must end at `next`
			switch (notice->kind)
			{
			case k_news_list_0:
			case k_news_list_1:
				// a change of the list, with the name of the friend after it
				{
					s_change_entry *entry = (s_change_entry *)data;
					byte *name = data + k_change_head;
					data += k_change_head;
					CHECK_BOUNDS()
					dword name_size = entry->name_size;
					data += name_size;
					CHECK_BOUNDS()
					switch (entry->kind)
					{
					case k_change_nothing:
						break;
					case k_change_asked_by_us:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(player->friends, entry->id, (char *)name, name_size, k_friend_asked_by_us, entry->version);
						if (player->request_by_name != 0)
							friends_request_by_name_done(player->request_by_name, entry->result);
						break;
					case k_change_asks_us:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(player->friends, entry->id, (char *)name, name_size, k_friend_asks_us, entry->version);
						break;
					case k_change_friend:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(player->friends, entry->id, (char *)name, name_size, 0, entry->version);
						break;
					case k_change_removed_4:
					case k_change_removed_5:
						if (SUCCEEDED(entry->result))
							result = friends_remove_entry(player->friends, entry->id, entry->version);
						break;
					default:
						result = E_INVALIDARG;
						break;
					}
				}
				break;
			case k_news_states:
				// what a friend does, with the data of the friend's title after it, in two parts
				{
					s_state_entry *entry = (s_state_entry *)data;
					byte *first_data = data + k_state_head;
					data += k_state_head;
					CHECK_BOUNDS()
					data += entry->second_size + entry->first_size;
					CHECK_BOUNDS()
					if (entry->second_size <= k_most_second_data && entry->first_size <= k_most_first_data)   // the second goes in front
						friends_set_state(player->friends, entry->id, entry->title_id, entry->state, entry->session, entry->second_size,
							entry->data + entry->first_size, entry->first_size, first_data);
				}
				break;
			case k_news_invitations:
				// a friend invites the user to a session
				{
					s_invite_entry *entry = (s_invite_entry *)data;
					data += sizeof(s_invite_entry);
					CHECK_BOUNDS()
					friends_set_invitation(player->friends, entry->id, entry->title_id, entry->session, entry->invitation_data);
				}
				break;
			case k_news_answers:
				// a friend has taken or refused the user's invitation
				{
					s_answer_entry *entry = (s_answer_entry *)data;
					data += sizeof(s_answer_entry);
					CHECK_BOUNDS()
					if (entry->accepted == 0)
						friends_change_marks(player->friends, entry->id, 0, k_friend_refused);
					else
						friends_change_marks(player->friends, entry->id, 0, k_friend_accepted);
				}
				break;
			}
			if (data != next)
			{
				result = k_online_wrong_size;
				goto done;
			}
		}
		// The last entry must also end exactly at the end of the reply.
		if (data != end)
			result = k_online_wrong_size;
	}
done:               // A failed check in the header or any entry ends the whole list.
	return result;
}

// Asks for news when some is waiting and tells the title when the list has changed (run function of the task of one player). When the task is to stop
// it writes the list into the file. The states, k_friends_state_.., follow in the order running, stop, save_open, save, saved, save_close, done.
// Returns k_online_news the first time no list changes are waiting at the server, even if the list has not changed. After that it returns
// k_online_news when news has come, though it may have changed nothing, and for new title names. Returns 0 while there is nothing to report
// or the file is being written.
// Returns k_online_done when the task ends. After a bad answer the task waits 30 seconds before it asks again.
// A file error or a failure to send a request ends the task. The function returns the error and cleans up the task without freeing it.
// @retail 0x3b7e92
HRESULT c_client::friends_player_run(s_friends_task *task)
{
	HRESULT result;
	s_friends_news *data = 0;
	dword status = 0;
	players[task->player].flags |= k_player_busy;
	if (task->title_names_task != 0 && task_continue(task->title_names_task) == k_online_news)
		players[task->player].flags |= k_player_friends_changed;
	switch (task->state)
	{
	// the end, in five states: open the file, store the list in it, free the list, close the file, clean up
	case k_friends_state_save_open:
		result = friends_file_open(task);
		if (result != 0)   // with k_file_in_use the event brings us back
		{
			SetEvent(task->event);
			goto finish;
		}
		task->state = k_friends_state_save;
		// falls through to the next case
	case k_friends_state_save:
		result = task_continue(friends_file_task);
		if (result != k_online_done)
			goto finish;
		{
			s_friends_list *list = players[task->player].friends;
			if (list != 0)
			{
				if (!friends_list_is_valid(list, 0))
					list->version = k_list_no_version;
				task->list = players[task->player].friends;   // freed when it is stored
				players[task->player].friends = 0;
				result = cache_store(friends_file, friends_file_task, task->list, task->list, k_save_now);
				if (FAILED(result))
					goto clean_up;
			}
		}
		task->state = k_friends_state_saved;
		// falls through to the next case
	case k_friends_state_saved:
		result = task_continue(friends_file_task);
		if (result != k_online_done)
			goto finish;
		if (task->list != 0)
		{
			memory_free_untagged(task->list);
			task->list = 0;
		}
		result = friends_file_close(task);
		if (FAILED(result))
			goto clean_up;
		task->state = k_friends_state_save_close;
		// falls through to the next case
	case k_friends_state_save_close:
		result = task_continue(friends_file_task);
		if (result != k_online_done)
			goto finish;
		friends_file_release(task);
		task->state = k_friends_state_done;
		// falls through to the next case
	case k_friends_state_done:
		result = k_online_done;
		goto clean_up;
	case k_friends_state_stop:
		// a request under way is still finished, with the code of the next case
		if (task->requests == 0)
		{
			task->state = k_friends_state_save_open;
			SetEvent(task->event);
			break;
		}
		// falls through to the next case
	case k_friends_state_running:
		// in another session the invitations to the last one do not count anymore
		if (memcmp(&players[task->player].last_session, &players[task->player].session, k_session_size) != 0)
		{
			friends_forget_our_invitations(players[task->player].friends);
			players[task->player].last_session = players[task->player].session;
			players[task->player].flags |= k_player_friends_changed;
		}
		// With no request in progress, tell the title once when neither kind of list change is waiting at the server.
		// Otherwise ask for any news that is waiting, subject to the delay after a failure.
		if (task->requests == 0)
		{
			if (!(players[task->player].flags & k_player_news_fetched)
				&& !(network_get_first_notice(task->player) & (NEWS_BIT(k_news_list_0) | NEWS_BIT(k_news_list_1))))
			{
				players[task->player].flags |= k_player_news_fetched;
				players[task->player].flags |= k_player_friends_changed;
				SetEvent(task->event);
				break;
			}
			if (MAY_FETCH_NEWS(task))
			{
				task->failed_at = 0;
				result = friends_fetch_waiting_news(task);
				if (FAILED(result))
				{
					task->failed_at = GetTickCount();
					goto finish;
				}
				if (task->requests != 0)
					SetEvent(task->event);
			}
		}
		// a request under way: its answer
		if (task->requests != 0)
		{
			qword size, total;
			result = task_continue(task->requests->request);
			if (result == 0)
				goto finish;
			if (result == k_online_done)
			{
				result = web_request_get_results(task->requests->request, (byte **)&data, 0, &size, &total, &status, 0);
				if (data == 0 || status != k_http_ok)
				{
					task->failed_at = GetTickCount();
					result = k_online_unexpected;
				}
			}
			else if (FAILED(result))
				task->failed_at = GetTickCount();
			if (SUCCEEDED(result))
			{
				if (SUCCEEDED(friends_take_news(data, size)))
					players[task->player].flags |= k_player_friends_changed;
				else
					task->failed_at = GetTickCount();
			}
			if (task->requests != 0)
			{
				task_close(task->requests->request);
				heap_free(task->requests);
				task->requests = 0;
			}
		}
		// the request has ended: the end, if it was asked for, else the next request at once
		if (task->state == k_friends_state_stop)
		{
			task->state = k_friends_state_save_open;
			SetEvent(task->event);
			players[task->player].flags &= ~k_player_friends_changed;
			break;
		}
		if (MAY_FETCH_NEWS(task))
		{
			result = friends_fetch_waiting_news(task);
			if (FAILED(result))
				goto clean_up;
		}
		// falls through to the next case
	default:
		result = 0;
		goto finish;
	}
	result = 0;
finish:             // A successful step can report news only while the task is in the running state.
	if (SUCCEEDED(result))
	{
		// the title gets one report for all changes since the last time
		if ((players[task->player].flags & k_player_friends_changed) && (players[task->player].flags & k_player_news_fetched)
			&& task->state == k_friends_state_running)
		{
			players[task->player].flags &= ~k_player_friends_changed;
			result = k_online_news;
		}
		else
			result = 0;
		players[task->player].busy = task->state != k_friends_state_running;
		goto over;
	}
clean_up:           // Final closure and errors end the task and release its resources.
	friends_task_clean_up(task);
over:               // The news and busy checks skip cleanup while the task is running.
	return result;
}
