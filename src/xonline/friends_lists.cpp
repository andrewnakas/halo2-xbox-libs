// Online library: friends: look-ups and changes in the lists, start and end of the service, the state of a user, the copy of a list for
// the title. The logon calls friends_init at its start and friends_shut_down at its end; notification_set_state and friends_copy are
// for the title; the rest are helpers of the tasks.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#define OLD_BLOCKED 25                       // so many leave a list of blocked users that is full
#define GUESTS_SHIFT 5                       // place of FRIEND_GUESTS
#define RANDOM_ID_KIND 0x80                  // the upper half of the first byte of random_id is always this

// The friend with this name, 0 if there is none; upper and lower case are the same.
// @retail 0x3b54a1
s_friend_entry *c_client::friends_find_by_name(s_friends_list *list, const char *name)
{
	for (dword i = 0; i < list->count; i++)
		if (_stricmp(list->entries[i].name, name) == 0)
			return &list->entries[i];
	return 0;
}

// Adds a user to the list of blocked users, if he is not in it yet. If the list is full the first 25, the oldest, are dropped, also
// when he is in it. Always 0.
// @retail 0x3b55b7
HRESULT c_client::blocked_add(s_block_list *list, qword id)
{
	dword i;
	if (list->count >= MOST_BLOCKED)
	{
		list->count -= OLD_BLOCKED;
		for (i = 0; i < list->count; i++)
			list->entries[i].id = list->entries[i + OLD_BLOCKED].id;
	}
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return 0;
	list->entries[i].id = id;
	list->count++;
	list->version++;
	return 0;
}

// Removes a user from the list. If he is not in it the version becomes 0, so that the next logon takes the list from the server.
// Always 0.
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
		list->version = 0;
	return 0;
}

// True if a list of friends can be right: not more than 100, each with an id and a name, none a guest, none who both has asked and
// was asked. Entries without a version count as wrong unless `allow_unconfirmed` is set; no caller sets it.
// @retail 0x3b56b7
long c_client::friends_list_is_valid(s_friends_list *list, long allow_unconfirmed)
{
	if (list == 0)
		return 0;
	if (list->count > MOST_FRIENDS)
		return 0;
	for (dword i = 0; i < list->count; i++)
	{
		const s_friend_entry *entry = &list->entries[i];
		if (entry->id == 0)
			return 0;
		if (!allow_unconfirmed && (entry->version == FRIEND_NO_VERSION || entry->version == FRIEND_NO_VERSION_2))
			return 0;
		if (entry->id_flags & GUEST_NUMBER)
			return 0;
		if (entry->name[0] == 0 && entry->version != FRIEND_NO_VERSION)
			return 0;
		if ((entry->state & FRIEND_REQUEST_BITS) == FRIEND_REQUEST_BITS)
			return 0;
	}
	return 1;
}

// True if a list of blocked users can be right: not more than 250, each with an id, none a guest.
// @retail 0x3b572c
long c_client::blocked_list_is_valid(s_block_list *list)
{
	if (list == 0)
		return 0;
	if (list->count > MOST_BLOCKED)
		return 0;
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == 0 || (list->entries[i].id_flags & GUEST_NUMBER))
			return 0;
	return 1;
}

// How many guests of a user are on this console.
// @retail 0x3b576b
word c_client::friends_count_guests(qword id)
{
	word count = 0;
	for (dword i = 0; i < 4; i++)
		if (*(qword *)&online_users[i].id == id && (online_users[i].flags & GUEST_NUMBER))
			count++;
	return count;
}

// Sets the counters of what a user has seen of messages and requests back to their beginning.
// @retail 0x3b5799
void c_events::forget_seen_counters(long player)
{
	players[player].seen[0] = NOTHING_SEEN;
	players[player].seen[1] = NOTHING_SEEN;
	players[player].seen[2] = NOTHING_SEEN;
	players[player].seen[3] = NOTHING_SEEN;
}

// Clears the state of the friends service and makes the random id and key that go to the server with the question for the lists.
// Always 0.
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
	for (dword i = 0; i < 4; i++)
	{
		memset(&players[i], 0, sizeof(s_player));
		players[i].flags |= PLAYER_NEW;
	}
	network_random_bytes(random_id, sizeof(random_id));
	network_random_bytes(random_key, sizeof(random_key));
	random_id[0] = (random_id[0] & 0xf) | RANDOM_ID_KIND;
	return 0;
}

// Ends all tasks of the friends service and frees the lists of all users.
// @retail 0x3b5834
void c_client::friends_shut_down()
{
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
	for (dword i = 0; i < 4; i++)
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
			memory_free(players[i].team, TEAM_TAG);
			players[i].team = 0;
		}
	}
	memset(players, 0, sizeof(players));
}

// Reports the state of a user (FRIEND_..) and his session to his friends, with up to 32 bytes from the title; `data` is their
// address. The number of his guests is added. A state without FRIEND_ONLINE becomes "on, but hidden". It goes out with the next
// message that keeps the connection alive, or at once if the session or FRIEND_JOINABLE has changed. Returns 0 even if the network
// library refuses it because there are too many bytes.
// @retail 0x3b594b
HRESULT c_client::notification_set_state(long player, dword state, qword session, long size, long data)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (0 == (state & FRIEND_ONLINE))           // this way round only for the compiler
		state |= FRIEND_ONLINE | FRIEND_HIDDEN;
	state = friends_count_guests(*(qword *)&online_users[player].id) << GUESTS_SHIFT | (state & ~FRIEND_GUESTS);
	network_set_presence(player, state, &session, size, data, ((players[player].state ^ state) & FRIEND_JOINABLE) || memcmp(&players[player].session, &session, 8) != 0);
	players[player].state = state;
	players[player].session = session;
	return 0;
}

// Copies a part of the list of friends for the title: up to `*count` from place `first` on. If fewer are left there it begins
// earlier, so that the last `*count` are copied. The entries without a version at the end are left out. `*count` becomes the number
// of friends that were copied (the rest of `out` is zero), `*first_out` the place of the first one, `*after` how many follow. All are
// 0 if no friends task runs for the player or if it is not in its steady state; that is no error.
// A friend who hides looks as if he were off, unless he has invited the user or accepted an invitation; for a friend who is off
// session, title and data are cleared.
// @retail 0x3b5a06
HRESULT c_client::friends_copy(long player, dword first, dword *count, s_friend *out, dword *first_out, dword *after)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword copied = 0;
	if (friends_task_exists(player) && !(players[player].flags & PLAYER_BUSY))
	{
		s_friends_list *list = players[player].friends;
		dword total = list->count;
		while (total > 0 && list->entries[total - 1].version == FRIEND_NO_VERSION)
			total--;
		if (first + *count > total)
		{
			if (*count >= total)
				first = 0;
			else
				first = total - *count;
		}
		s_friend *to = out;
		s_friend_entry *entry = &list->entries[first];
		s_friend_entry *end = &list->entries[total];
		while (entry < end)
		{
			if (to >= &out[*count])
				break;
			*to = *entry;
			if (to->state & FRIEND_HIDDEN)
			{
				if (!(to->state & (FRIEND_INVITED_US | FRIEND_ACCEPTED)))
					to->state &= FRIEND_OWN_BITS;
				else
					to->state &= ~FRIEND_HIDDEN;
			}
			if (!(to->state & FRIEND_ONLINE))
			{
				to->state &= FRIEND_OWN_BITS & ~FRIEND_INVITED_US;
				memset(&to->field_20, 0, 8);
				memset(&to->session, 0, 8);
				to->title_id = 0;
				to->presence_size = 0;
				memset((void *)to->presence, 0, sizeof(to->presence));
			}
			entry++;
			copied++;
			to++;
		}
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
