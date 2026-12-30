// Online library: friends: look-ups and changes in the lists, start and end of the service, the state of a user, the copy of a list for
// the title. The logon calls friends_init at its start and friends_shut_down at its end; notification_set_state and friends_copy are
// for the title; the rest are helpers of the tasks.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#define k_old_blocked 25                       // this many leave a list of blocked users that is full
#define k_guests_shift 5                       // place of k_friend_guests
#define k_random_id_kind 0x80                  // the upper half of the first byte of random_id is always this

// Finds the friend with this name; upper and lower case are the same. Returns 0 if there is none.
// @retail 0x3b54a1
s_friend_entry *c_client::friends_find_by_name(s_friends_list *list, const char *name)
{
	for (dword i = 0; i < list->count; i++)
		if (_stricmp(list->entries[i].name, name) == 0)
			return &list->entries[i];
	return 0;
}

// Adds a user to the list of blocked users, unless the user is in it already. If the list is full, the first 25, the oldest, are dropped before
// it looks for the user. Always returns 0.
// @retail 0x3b55b7
HRESULT c_client::blocked_add(s_block_list *list, qword id)
{
	dword i;
	if (list->count >= k_most_blocked)
	{
		list->count -= k_old_blocked;
		for (i = 0; i < list->count; i++)
			list->entries[i].id = list->entries[i + k_old_blocked].id;
	}
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return 0;
	list->entries[i].id = id;
	list->count++;
	list->version++;
	return 0;
}

// Removes a user from the list of blocked users. For who is not in it the version becomes 0, so that the next logon takes the list from the
// server. Always returns 0.
// @retail 0x3b5641
HRESULT c_client::blocked_remove(s_block_list *list, qword id)
{
	long found = 0;
	dword i;
	for (i = 0; i < list->count; i++)
	{
		if (list->entries[i].id == id)
		{
			i++;
			found = 1;
			break;
		}
	}
	for (; i < list->count; i++)
		list->entries[i - 1].id = list->entries[i].id;
	if (found == 1)
	{
		list->count--;
		list->version++;
	}
	else
		list->version = k_list_no_version;
	return 0;
}

// Returns true if a list of friends can be right: not more than 100, each with an id and a name, none a guest, none who both has asked and was
// asked. Entries without a version count as wrong unless `allow_unconfirmed` is set, which no caller does; with k_friend_no_version the name may
// be missing then.
// @retail 0x3b56b7
long c_client::friends_list_is_valid(s_friends_list *list, long allow_unconfirmed)
{
	if (list == 0)
		return 0;
	if (list->count > k_most_friends)
		return 0;
	for (dword i = 0; i < list->count; i++)
	{
		const s_friend_entry *entry = &list->entries[i];
		if (entry->id == 0)
			return 0;
		if (!allow_unconfirmed && (entry->version == k_friend_no_version || entry->version == k_friend_no_version_2))
			return 0;
		if (entry->id_flags & k_guest_number_mask)
			return 0;
		if (entry->name[0] == 0 && entry->version != k_friend_no_version)
			return 0;
		if ((entry->state & k_friend_request_bits) == k_friend_request_bits)
			return 0;
	}
	return 1;
}

// Returns true if a list of blocked users can be right: not more than 250, each with an id, none a guest.
// @retail 0x3b572c
long c_client::blocked_list_is_valid(s_block_list *list)
{
	if (list == 0)
		return 0;
	if (list->count > k_most_blocked)
		return 0;
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == 0 || (list->entries[i].id_flags & k_guest_number_mask))
			return 0;
	return 1;
}

// Counts how many guests of a user are on this console.
// @retail 0x3b576b
word c_client::friends_count_guests(qword id)
{
	word count = 0;
	for (dword i = 0; i < k_most_users; i++)
		if (*(qword *)&online_users[i].id == id && (online_users[i].flags & k_guest_number_mask))
			count++;
	return count;
}

// Sets the counters of what a user has seen of messages and requests back to their beginning.
// @retail 0x3b5799
void c_events::forget_seen_counters(long player)
{
	FORGET_SEEN(players[player]);
}

// Clears the state of the friends service and makes the random id and key that go to the server with the question for the lists.
// Always returns 0.
// @retail 0x3b57b9
HRESULT c_client::friends_init()
{
	friends_task = 0;
	blocked_task = 0;
	friends_file = 0;
	friends_file_task = 0;
	blocked_file = 0;
	blocked_file_task = 0;
	sequence = 1;
	for (dword i = 0; i < k_most_users; i++)
	{
		memset(&players[i], 0, sizeof(s_player));
		players[i].flags |= k_player_new;
	}
	XNetRandom(random_id, sizeof(random_id));
	XNetRandom(random_key, sizeof(random_key));
	random_id[0] = (random_id[0] & 0xf) | k_random_id_kind;
	return 0;
}

// Ends all tasks of the friends service and frees the lists of all users. The memory of the tasks stays until the title closes them. As in
// the original the notes of blocked users that are not in the file yet (s_player.changes) are forgotten without being freed: their memory
// is lost, and the file does not get the changes. friends_change_players does the same with those of a player who is gone.
// @retail 0x3b5834
void c_client::friends_shut_down()
{
	// the tasks for all users
	if (friends_task != 0)
	{
		friends_task_clean_up(friends_task);
		friends_task = 0;
	}
	if (blocked_task != 0)
	{
		friends_task_clean_up(blocked_task);
		blocked_task = 0;
	}
	// the two files
	if (blocked_file_task != 0)
	{
		task_close(blocked_file_task);
		blocked_file_task = 0;
	}
	if (blocked_file != 0)
	{
		cache_close(blocked_file);
		blocked_file = 0;
	}
	if (friends_file_task != 0)
	{
		task_close(friends_file_task);
		friends_file_task = 0;
	}
	if (friends_file != 0)
	{
		cache_close(friends_file);
		friends_file = 0;
	}
	// what each user has
	for (dword i = 0; i < k_most_users; i++)
	{
		if (players[i].friends != 0)
		{
			memory_free_untagged(players[i].friends);
			players[i].friends = 0;
		}
		if (players[i].blocked != 0)
		{
			memory_free_untagged(players[i].blocked);
			players[i].blocked = 0;
		}
		if (players[i].task != 0)
		{
			friends_task_clean_up(players[i].task);
			players[i].task = 0;
		}
		events.forget_seen_counters(i);
		if (players[i].messages != 0)
		{
			messages_free_list(i, players[i].messages);
			players[i].messages = 0;
		}
		if (players[i].team != 0)
		{
			memory_free(players[i].team, k_team_tag);
			players[i].team = 0;
		}
	}
	memset(players, 0, sizeof(players));
}

// Reports the state (k_friend_..) and the session of a user to the user's friends, with up to 32 bytes from the title. The number of guests is
// added. A state without k_friend_online becomes "on, but hidden". The report goes out with the next message that keeps the connection alive,
// or at once if the session or k_friend_joinable has changed and there is a connection. Returns 0 even if the network library refuses it because
// there are too many bytes; the new state and session are noted all the same.
// @retail 0x3b594b
HRESULT c_client::notification_set_state(long player, dword state, qword session, dword size, const void *data)
{
	if (this == 0)
		return k_online_not_started;
	if (0 == (state & k_friend_online))           // this way round only for the compiler (docs/STEERED.md)
		state |= k_friend_online | k_friend_hidden;
	state = friends_count_guests(*(qword *)&online_users[player].id) << k_guests_shift | (state & ~k_friend_guests);
	network_set_presence(player, state, &session, size, data, ((players[player].state ^ state) & k_friend_joinable)
		|| memcmp(&players[player].session, &session, k_session_size) != 0);
	players[player].state = state;
	players[player].session = session;
	return 0;
}

// Copies a part of the list of friends for the title: up to `*count` from place `first` on. If fewer are left there it begins
// earlier, so that the last `*count` are copied. The entries with k_friend_no_version at the end are left out. `*count` becomes the number
// of friends that were copied (the rest of `out` is zero), `*first_out` the place of the first one, `*after` how many follow; the last two
// pointers may be null. All three are 0 and `out` stays as it was if no friends task runs for the player, or if k_player_busy is set, as it is
// while that task ends; that is no error.
// A friend who hides looks like one who is off, except with an invitation to the user or a yes to one of the user's; for a friend who is off
// session, title and data are cleared.
// @retail 0x3b5a06
HRESULT c_client::friends_copy(long player, dword first, dword *count, s_friend *out, dword *first_out, dword *after)
{
	if (this == 0)
		return k_online_not_started;
	dword copied = 0;
	if (friends_task_exists(player) && !(players[player].flags & k_player_busy))
	{
		s_friends_list *list = players[player].friends;
		dword total = list->count;
		// without the entries with k_friend_no_version, which are at the end: being removed, or known only from news about their state
		while (total > 0 && list->entries[total - 1].version == k_friend_no_version)
			total--;
		// begin earlier if fewer are left
		if (first + *count > total)
		{
			if (*count >= total)
				first = 0;
			else
				first = total - *count;
		}
		// the entries; of a friend who hides or is off the title sees only what it may
		s_friend *to = out;
		s_friend_entry *entry = &list->entries[first];
		s_friend_entry *end = &list->entries[total];
		while (entry < end)
		{
			if (to >= &out[*count])
				break;
			*to = *entry;
			if (to->state & k_friend_hidden)
			{
				if (!(to->state & (k_friend_invited_us | k_friend_accepted)))
					to->state &= k_friend_own_bits;
				else
					to->state &= ~k_friend_hidden;
			}
			if (!(to->state & k_friend_online))
			{
				to->state &= k_friend_own_bits & ~k_friend_invited_us;
				memset(&to->invitation_data, 0, sizeof(to->invitation_data));
				memset(&to->session, 0, sizeof(to->session));
				to->title_id = 0;
				to->presence_size = 0;
				memset((void *)to->presence, 0, sizeof(to->presence));
			}
			entry++;
			copied++;
			to++;
		}
		// the rest, and the numbers for the title
		if (to < &out[*count])
			memset(to, 0, (*count - copied) * sizeof(s_friend));
		*count = copied;
		if (first_out != 0)
			*first_out = first;
		if (after != 0)
		{
			if (total <= copied + first)
				*after = 0;
			else
				*after = total - copied - first;
		}
	}
	else
	{
		*count = 0;
		if (first_out != 0)
			*first_out = 0;
		if (after != 0)
			*after = 0;
	}
	return 0;
}
