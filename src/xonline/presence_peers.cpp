// Online library: the list of watched players: pool, groups by game, sort order, request; and small helpers of other requests. A
// peer (s_peer) comes from the pool of the list, stands in a slot, and belongs to the group of those who are in the same game. Begin reading
// with presence_list.cpp, which calls the functions here; logon_check_user and message_get_method serve other files, too.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "presence_small.cpp"
#include "layout_checks.h"

extern "C"
{
	void __cdecl qsort(void *, unsigned int, unsigned int, int (__cdecl *)(const void *, const void *));
}

#pragma pack(push, 1)
struct s_peer_body                // the request that tells whom to watch
{
	dword type;                   // 0x0
	dword size;                   // 0x4: of what follows the head
	long user;                    // 0x8
	byte address[0x14];           // 0xc
	qword id;                     // 0x20
	word count;                   // 0x28
	qword ids[1];                 // 0x2a
};
CHECK_SIZE(s_peer_body, 0x32);
#pragma pack(pop)

// The number of the web method that a request belongs to. `service` is the place of its server in g_online_message_services:
// k_presence_server, k_notification_server, else the one for teams.
// @retail 0x3a5ce4
HRESULT c_client::message_get_method(long service, long message)
{
	if (service == k_presence_server)
		return online_presence_method(message);
	if (service == k_notification_server)
		return online_notification_method(message);
	return online_teams_request_method(message);
}

// Puts a peer in front of the list of those in use.
// @retail 0x3a5d0d
void c_peer_pool::add_used(s_peer *peer)
{
	if (used == 0)
		used = peer;
	else
	{
		peer->next = used;
		used = peer;
	}
}

// Takes a peer out of the list of those in use; it must be in it.
// @retail 0x3a5d2d
void c_peer_pool::remove_used(s_peer *peer)
{
	if (used == peer)
		used = used->next;
	else
	{
		s_peer *before = used;
		while (before->next != peer)
			before = before->next;
		before->next = before->next->next;
	}
}

// Puts a peer in front of the free list. If that is empty the peer's `next` is not cleared, as in the original: after all 1000 were in use
// it can still point at one that is.
// @retail 0x3a5d58
void c_peer_pool::add_free(s_peer *peer)
{
	if (free == 0)
		free = peer;
	else
	{
		peer->next = free;
		free = peer;
	}
}

// A free peer, 0 if there is none.
// @retail 0x3a5d78
s_peer *c_peer_pool::take_free()
{
	s_peer *result = 0;
	s_peer *peer = free;
	if (peer != 0)
	{
		result = peer;
		free = peer->next;
		peer->next = 0;
	}
	return result;
}

// Adds users to those the game wants to watch. Who is there already with the same order number is left out, and so are, without an
// error, those for whom there is no room among the 1000. presence_submit makes the names count.
// @retail 0x3a5d94
HRESULT c_client::presence_add_names(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	if (this == 0)
		return k_online_not_started;
	for (dword i = 0; i < count; i++)
	{
		dword known = list->wanted_count;
		for (dword j = 0; j < known; j++)
			if (users[i].id == list->wanted[j].id && order == list->wanted[j].order)
				goto next;
		if (list->wanted_count >= k_most_peers)
			break;
		list->wanted[list->wanted_count].id = users[i].id;
		list->wanted[list->wanted_count].order = order;
		list->wanted_count++;
next:	;
	}
	return 0;
}

// Forgets the names that were added. The peers are watched until presence_submit is called.
// @retail 0x3a5e3f
HRESULT c_client::presence_clear_names(c_peer_list *list)
{
	if (this == 0)
		return k_online_not_started;
	list->wanted_count = 0;
	memset(list->wanted, 0, sizeof(list->wanted));
	return 0;
}

// 0 if a user is logged on at this place. k_online_not_logged_on without a logon, k_online_no_user if nobody is there, k_online_bad_guest if
// it is only a guest. The name of the public function that asks is not used.
// @retail 0x3a5e69
HRESULT c_client::logon_check_user(const char *caller, long index)
{
	HRESULT result = 0;
	s_user *user = logon_get_users();
	if (user == 0)
		result = k_online_not_logged_on;
	else
	{
		user += index;
		if (((dword *)&user->id)[0] == 0 && ((dword *)&user->id)[1] == 0)   // tested by halves
			result = k_online_no_user;
		else if (user->flags & k_guest_number)
			result = k_online_bad_guest;
	}
	return result;
}

// Continues a request for news: 0 while it runs. At the end the result in the reply counts, with k_online_done for 0.
// @retail 0x3a5ea6
HRESULT c_client::notification_continue(s_service_task *task)
{
	HRESULT result = service_task_run(task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = ((s_peer_news *)task->reply)->result;
		if (result == 0)
			result = k_online_done;
	}
	return result;
}

// Frees the body of a request.
// @retail 0x3a5ecd
void c_client::presence_free_body(s_service_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, k_peer_body_tag);
		task->body = 0;
	}
}

// Takes a peer for one of the wanted users; `name` is the place in `wanted`. At first it is in the group of those without a game. E_FAIL if
// no peer is free. As in the original a peer that was used before is not cleared: until news come, it shows the state and the game of the
// player that it stood for, and that player's data even until news bring others.
// @retail 0x3a5ef0
HRESULT c_peer_list::fill_slot(long slot, long name)
{
	HRESULT result = 0;
	s_peer *peer = pool.take_free();
	if (peer == 0)
		result = E_FAIL;
	else
	{
		slots[slot].order = wanted[name].order;
		slots[slot].peer = peer;
		slots[slot].group = &no_group;
		no_group.count++;
		slots[slot].peer->data.id = wanted[name].id;
		pool.add_used(peer);
	}
	return result;
}

// Gives the peer of a slot back to the pool. The caller has taken it out of its group before.
// @retail 0x3a5f7c
void c_peer_list::free_slot(long slot)
{
	pool.remove_used(slots[slot].peer);
	pool.add_free(slots[slot].peer);
	slots[slot].peer = 0;
}

// Counts a peer, and an invitation from that player, in the group of the game, with a new group if there is none; who is in no game goes into
// no_group. If the group of the game exists already the slot does not learn which group it is, as in the original. Always 0.
// @retail 0x3a5fa9
HRESULT c_peer_list::join_group(long slot)
{
	s_peer *peer = slots[slot].peer;
	byte none[k_session_size] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	if (compare_sessions(&peer->data.session, none) == 0)
	{
		no_group.count++;
		slots[slot].group = &no_group;
	}
	else
	{
		dword unused = k_most_peers;
		for (dword i = 0; i < k_most_peers; i++)
		{
			if (compare_sessions(&peer->data.session, &groups[i].session) == 0)
			{
				groups[i].count++;
				groups[i].joinable = peer->data.state.joinable;
				if (peer->data.state.received_invite)
					groups[i].inviting++;
				return 0;
			}
			if (groups[i].count == 0 && unused == k_most_peers)
				unused = i;
		}
		*(qword *)&groups[unused].session = *(qword *)&peer->data.session;
		groups[unused].count++;
		groups[unused].joinable = peer->data.state.joinable;
		if (peer->data.state.received_invite)
			groups[unused].inviting++;
		slots[slot].group = &groups[unused];
	}
	return 0;
}

// Order of the games: negative if `a` comes first, positive if `b` does. First those with more invitations for us, then those that
// can be joined, then those with more peers; the bytes of the session decide at last.
// @retail 0x3a6122
int __stdcall online_compare_peer_groups(const s_peer_group *a, const s_peer_group *b)
{
	if (a == b)
		return 0;
	if (a->inviting > b->inviting)
		return -1;
	if (a->inviting < b->inviting)
		return 1;
	if (a->joinable && !b->joinable)
		return -1;
	if (!a->joinable && b->joinable)
		return 1;
	if (a->count > b->count)
		return -1;
	if (a->count < b->count)
		return 1;
	return compare_sessions(&a->session, &b->session);
}

// Order within a game, with the same sign: who invites us, has accepted, was invited and has not refused, asks to be a friend, was asked; then
// who is online and not hidden. 0 if that is all the same. c_client::friends_compare goes by the same marks, but also by title and name.
// @retail 0x3a6180
int __stdcall online_compare_peers(const s_peer *a, const s_peer *b)
{
	int order;
	if (a->data.state.value != b->data.state.value)
	{
		order = (b->data.state.value & k_friend_invited_us) - (a->data.state.value & k_friend_invited_us);
		if (order != 0)
			return order;
		order = (b->data.state.value & k_friend_accepted) - (a->data.state.value & k_friend_accepted);
		if (order != 0)
			return order;
		order = ((b->data.state.value & k_friend_sent_invite) && !(b->data.state.value & k_friend_refused)) - ((a->data.state.value & k_friend_sent_invite) && !(a->data.state.value & k_friend_refused));
		if (order != 0)
			return order;
		// k_friend_asks_us, one place lower: at the top it would be the sign
		order = ((b->data.state.value >> 1) & k_friend_asked_by_us) - ((a->data.state.value >> 1) & k_friend_asked_by_us);
		if (order != 0)
			return order;
		order = (b->data.state.value & k_friend_asked_by_us) - (a->data.state.value & k_friend_asked_by_us);
		if (order != 0)
			return order;
	}
	int first = a->data.state.value & k_friend_online;
	if (a->data.state.value & k_friend_hidden)
		first = 0;
	int second = b->data.state.value & k_friend_online;
	if (b->data.state.value & k_friend_hidden)
		second = 0;
	return second - first;
}

// For qsort: by order number, larger ones first, then by game, then by peer.
// @retail 0x3a622b
int __cdecl online_compare_peer_slots(const void *left, const void *right)
{
	const s_peer_slot *a = (const s_peer_slot *)left;
	const s_peer_slot *b = (const s_peer_slot *)right;
	if (a->order > b->order)
		return -1;
	if (a->order < b->order)
		return 1;
	int order = online_compare_peer_groups(a->group, b->group);
	if (order == 0)
		order = online_compare_peers(a->peer, b->peer);
	return order;
}

// Sorts the slots for presence_get_latest.
// @retail 0x3a6264
void c_peer_list::sort()
{
	qsort(slots, slot_count, sizeof(s_peer_slot), online_compare_peer_slots);
}

// Fills in the request that tells the server whom to watch; the next step of its task sends it. E_FAIL if there is no secure
// connection to the servers.
// @retail 0x3a6281
HRESULT c_peer_list::prepare_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	watch_task->body_size = slot_count * sizeof(qword) + k_watch_request_head;
	s_peer_body *body = (s_peer_body *)watch_task->body;
	body->type = k_presence_watch_peers;
	body->size = slot_count * sizeof(qword) + k_watch_request_head - k_message_head;
	body->user = user;
	body->id = users[user].id;
	body->count = (word)slot_count;
	if (client->network_poll_logon(body->address, 0) != k_gateway_on)
		result = E_FAIL;
	else
	{
		qword *ids = body->ids;
		for (dword i = 0; i < slot_count; i++)
			ids[i] = slots[i].peer->data.id;
		watch_task->reply = watch_task->reply_data;
		watch_task->reply_size = k_peer_reply_size;
		watch_task->state = k_peer_task_start;
		watching = 1;
	}
	return result;
}
