// Online library: the small functions of the friends service: the methods as which its messages count for the limits, a new message, look-ups
// in the lists. The other files about friends include this one: in the original they were one source, and the callers there show that the
// compiler has seen these bodies (it relies on which registers they change, what they write, and that they keep no pointer).
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_file_in_use 1                        // result of friends_file_open and blocked_file_open: another task has the file

// Returns the method of the presence service (k_presence_method_..) as which a message to the presence server counts. Each method has its
// own shortest time between two calls.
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

// Returns the method of the service to which a message to the notification server belongs: always the same. For the presence server see
// online_presence_method; the limits of how often a method may be called need it.
// @retail 0x3b4722
dword __stdcall online_notification_method(dword)
{
	return k_presence_method_news;
}

// Returns the method to which a message to one of the two servers belongs; `server` is k_presence_server or k_notification_server.
// @retail 0x3b4728
dword __stdcall online_friends_method(dword server, dword message)
{
	return server == k_presence_server ? online_presence_method(message) : k_presence_method_news;
}

// Makes a message with its head; the caller fills in the content after it. `size` counts both. Returns E_OUTOFMEMORY without memory; `out`
// stays as it was then. The memory after the head is not cleared.
// @retail 0x3b4bc3
HRESULT c_client::friends_new_message(dword message, dword size, s_friends_message **out)
{
	s_friends_message *body = (s_friends_message *)memory_allocate(size, k_friends_body_tag);
	if (body == 0)
		return E_OUTOFMEMORY;
	body->type = message;
	body->size = size - k_message_head;
	body->sequence = sequence++;
	network_poll_logon(body->online_id, 0);
	*out = body;
	return 0;
}

// Returns true if there is a friends task for this user; also one that has ended, until it is closed.
// @retail 0x3b53cb
long c_client::friends_task_exists(long player)
{
	return players[player].task != 0;
}

// Returns the number of the user with this id, 4 if there is none.
__forceinline dword find_player(const s_player *players, qword id)
{
	dword i;
	for (i = 0; i < k_most_users; i++)
		if (players[i].user_id == id)
			break;
	return i;
}

// Finds what is known about the user with this id. If there is none the result points after the last one, not to 0.
// @retail 0x3b53e3
s_player *c_client::friends_find_player(qword id)
{
	return &players[find_player(players, id)];
}

// Returns the number of the user with this id, 4 if there is none.
// @retail 0x3b5414
long c_client::friends_find_player_index(qword id)
{
	return find_player(players, id);
}

// Finds the user whose question for the lists had this number. Returns 0 if there is none.
// @retail 0x3b5439
s_player *c_client::friends_find_player_by_sequence(dword sequence)
{
	for (dword i = 0; i < k_most_users; i++)
		if (players[i].sequence == sequence)
			return &players[i];
	return 0;
}

// Finds the friend with this id. Returns 0 if there is none in the list.
// @retail 0x3b5465
s_friend_entry *c_client::friends_find(s_friends_list *list, qword id)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return &list->entries[i];
	return 0;
}

// Takes the list of blocked users from the answer of the server: `count` ids from `*data` on, which is moved after them. Returns
// k_online_wrong_size in two cases. If there are more than 250, nothing is changed. If the ids go beyond `end`, the list already has the new
// count and version, and the ids that did not come are still the old ones.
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
