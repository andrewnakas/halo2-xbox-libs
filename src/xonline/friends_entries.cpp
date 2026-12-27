// Online library: the list of friends in memory: its order, and changes of single entries.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#define PRESENCE_SIZE 0x20

// Order of two friends: who invites the user, has accepted, was invited, asks to be a friend, was asked, is online, plays this
// title; then by name. Those who are being removed come last.
// @retail 0x3b6262
long c_client::friends_compare(const s_friend_entry *a, const s_friend_entry *b)
{
	long difference = (a->version == FRIEND_NO_VERSION) - (b->version == FRIEND_NO_VERSION);
	if (difference != 0)
		return difference;
	if (a->state != b->state)
	{
		difference = (b->state & FRIEND_INVITED_US) - (a->state & FRIEND_INVITED_US);
		if (difference != 0)
			return difference;
		difference = (b->state & FRIEND_ACCEPTED) - (a->state & FRIEND_ACCEPTED);
		if (difference != 0)
			return difference;
		difference = ((b->state & FRIEND_SENT_INVITE) && !(b->state & FRIEND_REFUSED)) - ((a->state & FRIEND_SENT_INVITE) && !(a->state & FRIEND_REFUSED));
		if (difference != 0)
			return difference;
		difference = ((b->state >> 1) & FRIEND_ASKED_BY_US) - ((a->state >> 1) & FRIEND_ASKED_BY_US);   // FRIEND_ASKS_US, one place lower
		if (difference != 0)
			return difference;
		difference = (b->state & FRIEND_ASKED_BY_US) - (a->state & FRIEND_ASKED_BY_US);
		if (difference != 0)
			return difference;
	}
	long first = a->state & FRIEND_ONLINE;
	if (a->state & FRIEND_HIDDEN)
		first = 0;
	long second = b->state & FRIEND_ONLINE;
	if (b->state & FRIEND_HIDDEN)
		second = 0;
	difference = second - first;
	if (difference != 0)
		return difference;
	if (a->title_id != title_id)
		first = 0;
	if (b->title_id != title_id)
		second = 0;
	difference = second - first;
	if (difference != 0)
		return difference;
	return _stricmp(a->name, b->name);
}

// Sorts a list: one pass brings the first to the front, then each one is moved to its place.
// @retail 0x3b6362
HRESULT c_client::friends_sort(s_friends_list *list)
{
	if (list != 0)
	{
		s_friend_entry *friends = list->entries;
		if (friends != 0 && list->count > 0 && list->count <= MOST_FRIENDS)
		{
			dword count = list->count;
			s_friend_entry moved;
			dword i;
			for (i = count - 1; i > 0; i--)
				if (friends_compare(&friends[i - 1], &friends[i]) > 0)
				{
					moved = friends[i - 1];
					friends[i - 1] = friends[i];
					friends[i] = moved;
				}
			for (i = 2; i < count; i++)
			{
				dword at = i;
				moved = friends[i];
				while (friends_compare(&moved, &friends[at - 1]) < 0)
				{
					friends[at] = friends[at - 1];
					at--;
				}
				friends[at] = moved;
			}
		}
	}
	return 0;
}

// Moves one friend, who has changed, to his place in a sorted list.
// @retail 0x3b647e
HRESULT c_client::friends_move_to_place(s_friends_list *list, dword index)
{
	if (list != 0)
	{
		s_friend_entry *friends = list->entries;
		if (friends != 0)
		{
			dword count = list->count;
			if (count > index)
			{
				s_friend_entry moved = friends[index];
				dword at = index;
				while (at > 0 && friends_compare(&moved, &friends[at - 1]) < 0)
				{
					friends[at] = friends[at - 1];
					at--;
				}
				while (at < count - 1 && friends_compare(&moved, &friends[at + 1]) > 0)
				{
					friends[at] = friends[at + 1];
					at++;
				}
				friends[at] = moved;
			}
		}
	}
	return 0;
}

// News of what a friend does: his state, title, session and the data of his title. The invitation of a friend counts only as
// long as he is in the session it was for.
// @retail 0x3b67c2
HRESULT c_client::friends_set_state(s_friends_list *list, qword id, dword title, dword state, qword session, word size, const byte *data, word more_size, const byte *more)
{
	if (id == 0)
		return E_INVALIDARG;
	dword i;
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			break;
	if (i == list->count)
	{
		if (list->count == MOST_FRIENDS)
		{
			i--;
			if (list->entries[i].version == FRIEND_NO_VERSION)
				memset(&list->entries[i], 0, sizeof(s_friend_entry));
			else
				return E_FAIL;
		}
		else
			list->count++;
		list->entries[i].version = FRIEND_NO_VERSION;
	}
	list->entries[i].id = id;
	list->entries[i].state = (list->entries[i].state & FRIEND_OWN_BITS) | state;
	list->entries[i].session = session;
	list->entries[i].title_id = title;
	list->entries[i].presence_size = (byte)size + (byte)more_size;
	if (memcmp(&list->entries[i].session, &list->entries[i].invited_session, 8) != 0)
		list->entries[i].state &= ~FRIEND_INVITED_US;
	else if (memcmp(&list->entries[i].session, g_online_no_session, 8) != 0)
		list->entries[i].state |= FRIEND_INVITED_US;
	if (memcmp(&list->entries[i].session, g_online_no_session, 8) != 0)
	{
		long player = friends_find_player_index(list->user_id);
		if (memcmp(&list->entries[i].session, &players[player].session, 8) == 0)
			list->entries[i].state &= ~FRIEND_INVITE_BITS;
	}
	if (size > 0 && data != 0)
		memcpy(list->entries[i].presence, data, size);
	if (more_size > 0 && more != 0)
		memcpy(list->entries[i].presence + size, more, more_size);
	memset(list->entries[i].presence + size + more_size, 0, PRESENCE_SIZE - more_size - size);
	friends_move_to_place(list, i);
	return 0;
}

// Adds a friend or a request to the list, or changes the entry if the news is not older than it.
// @retail 0x3b699d
HRESULT c_client::friends_set_entry(s_friends_list *list, qword id, const char *name, dword name_size, dword request, dword version)
{
	if (id == 0 || name_size > NAME_SIZE || name_size == 0)
		return E_INVALIDARG;
	dword i;
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			break;
	if (i == list->count)
	{
		if (list->count == MOST_FRIENDS)
		{
			i--;
			if (list->entries[i].version == FRIEND_NO_VERSION)
				memset(&list->entries[i], 0, sizeof(s_friend_entry));
			else
				return E_FAIL;
		}
		else
			list->count++;
	}
	if (version >= list->entries[i].version || list->entries[i].version == FRIEND_NO_VERSION || list->entries[i].version == FRIEND_NO_VERSION_2)
	{
		list->entries[i].id = id;
		list->entries[i].state = (list->entries[i].state & ~FRIEND_REQUEST_BITS) | request;
		list->entries[i].version = version;
		if (name_size > 0 && name != 0)
		{
			memcpy(list->entries[i].name, name, name_size);
			if (name_size < NAME_SIZE)
				list->entries[i].name[name_size] = 0;
			else
				list->entries[i].name[NAME_SIZE - 1] = 0;
		}
		if (version != FRIEND_NO_VERSION && version != FRIEND_NO_VERSION_2)
			list->version++;
		friends_move_to_place(list, i);
	}
	return 0;
}

// Takes a friend out of the list if the news is not older than his entry. Without a version he is only marked and moves to the
// end.
// @retail 0x3b6ad2
HRESULT c_client::friends_remove_entry(s_friends_list *list, qword id, dword version)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			if (version != FRIEND_NO_VERSION && version != FRIEND_NO_VERSION_2)
			{
				if (version >= list->entries[i].version || list->entries[i].version == FRIEND_NO_VERSION || list->entries[i].version == FRIEND_NO_VERSION_2)
				{
					for (i++; i < list->count; i++)
						list->entries[i - 1] = list->entries[i];
					list->count--;
					list->version++;
					memset(&list->entries[list->count], 0, sizeof(s_friend_entry));
				}
			}
			else
			{
				list->entries[i].state &= ~FRIEND_INVITE_BITS;
				list->entries[i].version = version;
				memset(&list->entries[i].invited_session, 0, 8);
				friends_move_to_place(list, i);
			}
			break;
		}
	return 0;
}

// Clears and sets marks of one friend.
// @retail 0x3b6ba0
void c_client::friends_change_marks(s_friends_list *list, qword id, dword clear, dword set)
{
	dword count = list->count;
	for (dword i = 0; i < count; i++)
		if (list->entries[i].id == id)
		{
			list->entries[i].state = (list->entries[i].state & ~clear) | set;
			friends_move_to_place(list, i);
			break;
		}
}

// A friend has invited the user: keeps the session and marks him.
// @retail 0x3b6bf2
void c_client::friends_set_invitation(s_friends_list *list, qword id, dword title, qword session, qword field_20)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			list->entries[i].session = session;
			list->entries[i].field_20 = field_20;
			list->entries[i].title_id = title;
			list->entries[i].invited_session = session;
			list->entries[i].state |= FRIEND_INVITED_US;
			friends_move_to_place(list, i);
			break;
		}
}

// The invitation of a friend is answered or over, if he is still in that session.
// @retail 0x3b6c6b
void c_client::friends_clear_invitation(s_friends_list *list, qword id, qword session)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			if (memcmp(&session, &list->entries[i].session, 8) == 0)
			{
				list->entries[i].state &= ~FRIEND_INVITED_US;
				memset(&list->entries[i].field_20, 0, 8);
				memset(&list->entries[i].invited_session, 0, 8);
				friends_move_to_place(list, i);
			}
			break;
		}
}

// Clears the marks of the user's own invitations and of the answers to them.
// @retail 0x3b6ce2
void c_client::friends_forget_our_invitations(s_friends_list *list)
{
	for (dword i = 0; i < list->count; i++)
		list->entries[i].state &= ~FRIEND_OUR_INVITE_BITS;
	friends_sort(list);
}
