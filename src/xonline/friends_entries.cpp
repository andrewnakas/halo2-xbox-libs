// Online library: the list of friends in memory: its order, and changes of single entries. The news from the server come in through
// friends_set_entry, friends_remove_entry, friends_set_state and friends_set_invitation (called in friends_player_task.cpp); what the
// title does itself mostly through the last three functions (friends_answers.cpp). friends_compare is the order that all of them keep.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

#define k_state_data_size 0x20                 // bytes from the title of a friend, in s_friend.presence

// true if news with this version may change an entry: the entry is not newer, or has no version
#define IS_NOT_OLDER(news_version, entry) \
	((news_version) >= (entry).version || (entry).version == k_friend_no_version || (entry).version == k_friend_no_version_2)

// Order of two friends: negative if `a` comes first, positive if `b` does. In front stand those who invite the user, then who has accepted an
// invitation, was invited and has not refused, asks to be a friend, was asked, is online and not hidden; of these who plays this title; then
// it goes by name. Those with k_friend_no_version (being removed, or known only from news about their state) come last.
// @retail 0x3b6262
long c_client::friends_compare(const s_friend_entry *a, const s_friend_entry *b)
{
	long difference = (a->version == k_friend_no_version) - (b->version == k_friend_no_version);
	if (difference != 0)
		return difference;
	if (a->state != b->state)
	{
		difference = (b->state & k_friend_invited_us) - (a->state & k_friend_invited_us);
		if (difference != 0)
			return difference;
		difference = (b->state & k_friend_accepted) - (a->state & k_friend_accepted);
		if (difference != 0)
			return difference;
		difference = ((b->state & k_friend_sent_invite) && !(b->state & k_friend_refused)) - ((a->state & k_friend_sent_invite) && !(a->state & k_friend_refused));
		if (difference != 0)
			return difference;
		difference = ((b->state >> 1) & k_friend_asked_by_us) - ((a->state >> 1) & k_friend_asked_by_us);   // k_friend_asks_us, one place lower
		if (difference != 0)
			return difference;
		difference = (b->state & k_friend_asked_by_us) - (a->state & k_friend_asked_by_us);
		if (difference != 0)
			return difference;
	}
	long first = a->state & k_friend_online;
	if (a->state & k_friend_hidden)
		first = 0;
	long second = b->state & k_friend_online;
	if (b->state & k_friend_hidden)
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

// Sorts a list: one pass brings the first to the front, then each one is moved to its place; the first stops the search there.
// Always 0; a list that is missing or has a wrong count is left as it is.
// @retail 0x3b6362
HRESULT c_client::friends_sort(s_friends_list *list)
{
	if (list != 0)
	{
		s_friend_entry *friends = list->entries;
		if (friends != 0 && list->count > 0 && list->count <= k_most_friends)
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

// Moves an entry that has changed to its new place in a sorted list. Always 0, also if there is no entry `index`.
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

// Takes news of what a friend does: state, title, session and the data of the title, which come in two parts (at most 32 bytes together, the
// caller checks that; the rest is cleared). An invitation of the friend counts only while the friend is in the session it was for, and none
// counts any more when that is the user's session. Who is not in the list yet gets an entry with k_friend_no_version; if the list is full, in
// place of the last one if that has none either, else the result is E_FAIL. E_INVALIDARG if the id is 0.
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
		if (list->count == k_most_friends)
		{
			i--;
			if (list->entries[i].version == k_friend_no_version)
				memset(&list->entries[i], 0, sizeof(s_friend_entry));
			else
				return E_FAIL;
		}
		else
			list->count++;
		list->entries[i].version = k_friend_no_version;
	}
	list->entries[i].id = id;
	list->entries[i].state = (list->entries[i].state & k_friend_own_bits) | state;
	list->entries[i].session = session;
	list->entries[i].title_id = title;
	list->entries[i].presence_size = (byte)size + (byte)more_size;
	if (memcmp(&list->entries[i].session, &list->entries[i].invited_session, k_session_size) != 0)
		list->entries[i].state &= ~k_friend_invited_us;
	else if (memcmp(&list->entries[i].session, g_online_no_session, k_session_size) != 0)
		list->entries[i].state |= k_friend_invited_us;
	if (memcmp(&list->entries[i].session, g_online_no_session, k_session_size) != 0)
	{
		long player = friends_find_player_index(list->user_id);
		if (memcmp(&list->entries[i].session, &players[player].session, k_session_size) == 0)
			list->entries[i].state &= ~k_friend_invite_bits;
	}
	if (size > 0 && data != 0)
		memcpy(list->entries[i].presence, data, size);
	if (more_size > 0 && more != 0)
		memcpy(list->entries[i].presence + size, more, more_size);
	memset(list->entries[i].presence + size + more_size, 0, k_state_data_size - more_size - size);
	friends_move_to_place(list, i);
	return 0;
}

// Adds a friend or a request to the list, or changes the entry if the news is not older than it. `request` is k_friend_asked_by_us,
// k_friend_asks_us, or 0 for a friend. E_INVALIDARG if the id is 0 or the name has no or more than 16 bytes (of 16 the last becomes a
// zero); E_FAIL if the list is full and its last entry has a version.
// @retail 0x3b699d
HRESULT c_client::friends_set_entry(s_friends_list *list, qword id, const char *name, dword name_size, dword request, dword version)
{
	if (id == 0 || name_size > k_name_size || name_size == 0)
		return E_INVALIDARG;
	dword i;
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			break;
	if (i == list->count)
	{
		if (list->count == k_most_friends)
		{
			i--;
			if (list->entries[i].version == k_friend_no_version)
				memset(&list->entries[i], 0, sizeof(s_friend_entry));
			else
				return E_FAIL;
		}
		else
			list->count++;
	}
	if (IS_NOT_OLDER(version, list->entries[i]))
	{
		list->entries[i].id = id;
		list->entries[i].state = (list->entries[i].state & ~k_friend_request_bits) | request;
		list->entries[i].version = version;
		if (name_size > 0 && name != 0)
		{
			memcpy(list->entries[i].name, name, name_size);
			if (name_size < k_name_size)
				list->entries[i].name[name_size] = 0;
			else
				list->entries[i].name[k_name_size - 1] = 0;
		}
		if (version != k_friend_no_version && version != k_friend_no_version_2)
			list->version++;
		friends_move_to_place(list, i);
	}
	return 0;
}

// Takes a friend out of the list if the news is not older than the entry. With k_friend_no_version for a version the entry stays: it only loses
// its invitations and moves to the end, until the server confirms the change (with k_friend_no_version_2 it stays among the others).
// Always 0, also if the friend is not in the list.
// @retail 0x3b6ad2
HRESULT c_client::friends_remove_entry(s_friends_list *list, qword id, dword version)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			if (version != k_friend_no_version && version != k_friend_no_version_2)
			{
				if (IS_NOT_OLDER(version, list->entries[i]))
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
				list->entries[i].state &= ~k_friend_invite_bits;
				list->entries[i].version = version;
				memset(&list->entries[i].invited_session, 0, sizeof(list->entries[i].invited_session));
				friends_move_to_place(list, i);
			}
			break;
		}
	return 0;
}

// Clears and sets marks (k_friend_..) of one friend and moves the entry to its new place. Nothing happens for who is not in the list.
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

// Notes that a friend has invited the user: title, session, and a number that is only kept (s_friend.field_20). Nothing happens for who is not
// in the list.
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
			list->entries[i].state |= k_friend_invited_us;
			friends_move_to_place(list, i);
			break;
		}
}

// Takes the invitation of a friend to this session away, because it is answered. Nothing happens if the friend is in another session by now.
// @retail 0x3b6c6b
void c_client::friends_clear_invitation(s_friends_list *list, qword id, qword session)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			if (memcmp(&session, &list->entries[i].session, k_session_size) == 0)
			{
				list->entries[i].state &= ~k_friend_invited_us;
				memset(&list->entries[i].field_20, 0, sizeof(list->entries[i].field_20));
				memset(&list->entries[i].invited_session, 0, sizeof(list->entries[i].invited_session));
				friends_move_to_place(list, i);
			}
			break;
		}
}

// Clears the marks of the user's own invitations and of the answers to them, for all friends, and sorts the list again.
// @retail 0x3b6ce2
void c_client::friends_forget_our_invitations(s_friends_list *list)
{
	for (dword i = 0; i < list->count; i++)
		list->entries[i].state &= ~k_friend_our_invite_bits;
	friends_sort(list);
}
