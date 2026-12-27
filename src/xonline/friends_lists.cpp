// Online library: friends: look-ups and changes in the lists, start and end of the service, the state of a user, the copy of a list for
// the title.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#define FRIEND_GUESTS 0x60                   // number of guests

// The friend with this name; upper and lower case are the same.
// @retail 0x3b54a1
s_friend_entry *c_client::friends_find_by_name(s_friends_list *list, const char *name)
{
	for (dword i = 0; i < list->count; i++)
		if (_stricmp(list->entries[i].name, name) == 0)
			return &list->entries[i];
	return 0;
}

// Adds a user to the list of blocked users. If the list is full the first 25 are dropped.
// @retail 0x3b55b7
HRESULT c_client::blocked_add(s_block_list *list, qword id)
{
	dword i;
	if (list->count >= 250)
	{
		list->count -= 25;
		for (i = 0; i < list->count; i++)
			list->entries[i].id = list->entries[i + 25].id;
	}
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return 0;
	list->entries[i].id = id;
	list->count++;
	list->version++;
	return 0;
}

// Removes a user from the list. If he is not in it the version becomes 0, as the list cannot be right.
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

// Checks a list of friends; if wanted, entries that are no confirmed friends are allowed.
// @retail 0x3b56b7
long c_client::friends_list_is_valid(s_friends_list *list, long allow_unconfirmed)
{
	if (list == 0)
		return 0;
	if (list->count > 100)
		return 0;
	for (dword i = 0; i < list->count; i++)
	{
		const s_friend_entry *entry = &list->entries[i];
		if (entry->id == 0)
			return 0;
		if (!allow_unconfirmed && (entry->version == -1 || entry->version == -2))
			return 0;
		if (entry->id_flags & 3)
			return 0;
		if (entry->name[0] == 0 && entry->version != -1)
			return 0;
		if ((entry->state & FRIEND_REQUEST_BITS) == FRIEND_REQUEST_BITS)
			return 0;
	}
	return 1;
}

// Checks a list of blocked users.
// @retail 0x3b572c
long c_client::blocked_list_is_valid(s_block_list *list)
{
	if (list == 0)
		return 0;
	if (list->count > 250)
		return 0;
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == 0 || (list->entries[i].id_flags & 3))
			return 0;
	return 1;
}

// How many guests of a user are on this console.
// @retail 0x3b576b
word c_client::friends_count_guests(qword id)
{
	word count = 0;
	for (dword i = 0; i < 4; i++)
		if (*(qword *)&online_users[i].id == id && (online_users[i].flags & 3))
			count++;
	return count;
}

// Sets the counters of what a user has seen of messages and requests back to their beginning.
// @retail 0x3b5799
void c_events::forget_seen_counters(long player)
{
	players[player].seen[0] = 0x100; // the counters count in steps of 0x100
	players[player].seen[1] = 0x100;
	players[player].seen[2] = 0x100;
	players[player].seen[3] = 0x100;
}

// Clears the state of the friends service and makes the random id and key of this console.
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
	random_id[0] = (random_id[0] & 0xf) | 0x80;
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

// Reports the state of a user to his friends, with up to 32 bytes from the title. At once if the session or bit 0x10 has
// changed.
// @retail 0x3b594b
HRESULT c_client::notification_set_state(long player, dword state, qword session, long size, long data)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (0 == (state & FRIEND_ONLINE))           // this way round only for the compiler
		state |= FRIEND_ONLINE | FRIEND_HIDDEN;
	state = friends_count_guests(*(qword *)&online_users[player].id) << 5 | (state & ~FRIEND_GUESTS);
	network_set_presence(player, state, &session, size, data, ((players[player].state ^ state) & 0x10) || memcmp(&players[player].session, &session, 8) != 0);
	players[player].state = state;
	players[player].session = session;
	return 0;
}

// Copies a part of the list of friends for the title, without the entries that are no friends yet. For a friend who is off, or
// hides and has no invitation open, the details are cleared.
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
		while (total > 0 && list->entries[total - 1].version == -1)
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
					to->state &= 0xfc000000;
				else
					to->state &= ~FRIEND_HIDDEN;
			}
			if (!(to->state & FRIEND_ONLINE))
			{
				to->state &= 0xf4000000;
				memset(&to->field_20, 0, 8);
				memset(&to->session, 0, 8);
				to->title_id = 0;
				to->presence_size = 0;
				memset((void *)to->presence, 0, 32);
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
