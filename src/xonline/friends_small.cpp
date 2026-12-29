// Online library: the small functions of the friends service: a new message, look-ups in the lists. The other files about friends include
// this one: in retail they are one source, and the callers there show that the compiler has seen these bodies (they keep registers,
// write nothing, and do not keep pointers).
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_file_in_use 1                        // result of friends_file_open and blocked_file_open: another task has the file

// Which method of the presence service (k_presence_method_..) a message to the presence server counts as. Each method has its own
// shortest time between two calls.
// @retail 0x3b46fc
dword __stdcall online_presence_method(dword message)
{
	switch (message)
	{
	case k_presence_0407:
		return k_presence_method_0407;
	case k_presence_watch_peers:
		return k_presence_method_watch;
	case k_presence_stop_watching:
		return k_presence_method_stop;
	}
	return k_presence_method_other;
}

// Makes a message with its head; the caller fills in the content behind it. `size` counts both. E_OUTOFMEMORY without memory;
// `out` stays as it was then. The memory behind the head is not cleared.
// @retail 0x3b4bc3
HRESULT c_client::friends_new_message(dword message, dword size, s_friends_message **out)
{
	s_friends_message *body = (s_friends_message *)memory_allocate(size, k_friends_body_tag);
	if (body == 0)
		return E_OUTOFMEMORY;
	body->type = message;
	body->size = size - k_message_head;
	body->sequence = sequence++;
	network_poll_logon(body->address, 0);
	*out = body;
	return 0;
}

// True if there is a friends task for this user; also one that has ended, until it is closed.
// @retail 0x3b53cb
long c_client::friends_task_exists(long player)
{
	return players[player].task != 0;
}

// The number of the user with this id, 4 if there is none.
__forceinline dword find_player(const s_player *players, qword id)
{
	dword i;
	for (i = 0; i < k_most_users; i++)
		if (players[i].user_id == id)
			break;
	return i;
}

// What is known about the user with this id. If there is none the result points behind the last one, not to 0.
// @retail 0x3b53e3
s_player *c_client::friends_find_player(qword id)
{
	return &players[find_player(players, id)];
}

// The number of the user with this id, 4 if there is none.
// @retail 0x3b5414
long c_client::friends_find_player_index(qword id)
{
	return find_player(players, id);
}

// The user whose question for the lists had this number, 0 if there is none.
// @retail 0x3b5439
s_player *c_client::friends_find_player_by_sequence(dword sequence)
{
	for (dword i = 0; i < k_most_users; i++)
		if (players[i].sequence == sequence)
			return &players[i];
	return 0;
}

// The friend with this id, 0 if there is none in the list.
// @retail 0x3b5465
s_friend_entry *c_client::friends_find(s_friends_list *list, qword id)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return &list->entries[i];
	return 0;
}

// Takes the list of blocked users from the answer of the server: `count` ids from `*data` on, which is moved behind them.
// k_online_wrong_size if there are more than 250, and nothing is changed then, or if they go beyond `end`: then the list has the new count and
// version, but behind the ids up to there those that it had before.
// @retail 0x3b552e
HRESULT c_client::blocked_take_list(s_block_list *list, word count, dword version, byte **data, byte *end)
{
	dword i;
	if (count > k_most_blocked)
		return k_online_wrong_size;
	list->count = count;
	list->version = version;
	for (i = 0; i < count; i++)
	{
		qword *id = (qword *)*data;
		*data += sizeof(qword);
		if (*data > end)
			return k_online_wrong_size;
		list->entries[i].id = *id;
	}
	for (; i < k_most_blocked; i++)
		list->entries[i].id = 0;
	return 0;
}
