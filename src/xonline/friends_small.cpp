// Online library: the small functions of the friends service: a new message, look-ups in the lists. The other files about friends include
// this one: in retail they are one source, and the callers there show that the compiler has seen these bodies (they keep registers,
// write nothing, and do not keep pointers).
// @flags /O1 /Oi
#include "xonline_lib.h"

#define MOST_BLOCKED 250                     // users in a list of blocked users

// Which method of the presence service (PRESENCE_METHOD_..) a message to the presence server counts as. Each method has its own
// shortest time between two calls.
// @retail 0x3b46fc
dword __stdcall online_presence_method(dword message)
{
	switch (message)
	{
	case PRESENCE_0407:
		return PRESENCE_METHOD_0407;
	case PRESENCE_WATCH_PEERS:
		return PRESENCE_METHOD_WATCH;
	case PRESENCE_STOP_WATCHING:
		return PRESENCE_METHOD_STOP;
	}
	return PRESENCE_METHOD_OTHER;
}

// Makes a message with its head; the caller fills in the content behind it. `size` counts both. E_OUTOFMEMORY without memory;
// `out` stays as it was then.
// @retail 0x3b4bc3
HRESULT c_client::friends_new_message(dword message, dword size, s_friends_message **out)
{
	s_friends_message *body = (s_friends_message *)memory_allocate(size, FRIENDS_BODY_TAG);
	if (body == 0)
		return E_OUTOFMEMORY;
	body->type = message;
	body->size = size - MESSAGE_HEAD;
	body->sequence = sequence++;
	network_poll_logon(body->address, 0);
	*out = body;
	return 0;
}

// True if a friends task runs for this user.
// @retail 0x3b53cb
long c_client::friends_task_exists(long player)
{
	return players[player].task != 0;
}

// What is known about the user with this id. If there is none the result points behind the last one, not to 0.
// @retail 0x3b53e3
s_player *c_client::friends_find_player(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (players[i].user_id == id)
			break;
	return &players[i];
}

// The number of the user with this id, 4 if there is none.
// @retail 0x3b5414
long c_client::friends_find_player_index(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (players[i].user_id == id)
			break;
	return i;
}

// The user whose question for the lists had this number, 0 if there is none.
// @retail 0x3b5439
s_player *c_client::friends_find_player_by_sequence(dword sequence)
{
	for (dword i = 0; i < 4; i++)
		if (players[i].sequence == sequence)
			return &players[i];
	return 0;
}

// The friend with this id, 0 if he is not in the list.
// @retail 0x3b5465
s_friend_entry *c_client::friends_find(s_friends_list *list, qword id)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return &list->entries[i];
	return 0;
}

// Takes the list of blocked users from the answer of the server: `count` ids from `*data` on, which is moved behind them.
// ONLINE_WRONG_SIZE if there are more than 250 or if they go beyond `end`; the list is incomplete then.
// @retail 0x3b552e
HRESULT c_client::blocked_take_list(s_block_list *list, word count, dword version, byte **data, byte *end)
{
	dword i;
	if (count > MOST_BLOCKED)
		return ONLINE_WRONG_SIZE;
	list->count = count;
	list->version = version;
	for (i = 0; i < count; i++)
	{
		qword *id = (qword *)*data;
		*data += sizeof(qword);
		if (*data > end)
			return ONLINE_WRONG_SIZE;
		list->entries[i].id = *id;
	}
	for (; i < MOST_BLOCKED; i++)
		list->entries[i].id = 0;
	return 0;
}
