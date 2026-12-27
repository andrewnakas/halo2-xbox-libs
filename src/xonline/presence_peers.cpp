// Online library: the list of watched players: pool, groups by game, sort order, request; and small helpers of other requests.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "presence_small.cpp"

extern "C"
{
	void __cdecl qsort(void *, unsigned int, unsigned int, int (__cdecl *)(const void *, const void *));
}

#pragma pack(push, 1)
struct s_peer_body
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	long user;                    // 0x8
	byte address[0x14];           // 0xc
	qword id;                     // 0x20
	word count;                   // 0x28
	qword ids[1];                 // 0x2a
};
#pragma pack(pop)

// The number of the web method that a message belongs to: 0 = presence, 1 = notification, else teams.
// @retail 0x3a5ce4
HRESULT c_client::message_get_method(long service, long message)
{
	if (service == 0)
		return online_presence_method(message);
	if (service == 1)
		return online_notification_method(message);
	return online_teams_request_method(message);
}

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

// Adds users to those the game wants to watch, up to 1000. Who is there already with the same order number is left out.
// @retail 0x3a5d94
HRESULT c_client::presence_add_names(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	for (dword i = 0; i < count; i++)
	{
		dword known = list->wanted_count;
		for (dword j = 0; j < known; j++)
			if (users[i].id == list->wanted[j].id && order == list->wanted[j].order)
				goto next;
		if (list->wanted_count >= 1000)
			break;
		list->wanted[list->wanted_count].id = users[i].id;
		list->wanted[list->wanted_count].order = order;
		list->wanted_count++;
next:	;
	}
	return 0;
}

// @retail 0x3a5e3f
HRESULT c_client::presence_clear_names(c_peer_list *list)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	list->wanted_count = 0;
	memset(list->wanted, 0, sizeof(list->wanted));
	return 0;
}

// An error if there is no logon, no user at this place, or only a guest.
// @retail 0x3a5e69
HRESULT c_client::logon_check_user(const char *caller, long index)
{
	HRESULT result = 0;
	s_user *user = logon_get_users();
	if (user == 0)
		result = ONLINE_NOT_LOGGED_ON;
	else
	{
		user += index;
		if (((dword *)&user->id)[0] == 0 && ((dword *)&user->id)[1] == 0)   // tested by halves
			result = ONLINE_NO_USER;
		else if (user->flags & GUEST_NUMBER)
			result = ONLINE_BAD_GUEST;
	}
	return result;
}

// Continues a web request; then the error in the reply counts.
// @retail 0x3a5ea6
HRESULT c_client::notification_continue(s_service_task *task)
{
	HRESULT result = service_task_run(task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = *(HRESULT *)((byte *)task->reply + 0x2a);
		if (result == 0)
			result = ONLINE_DONE;
	}
	return result;
}

// Frees the body of a request.
// @retail 0x3a5ecd
void c_client::presence_free_body(s_service_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, 0x8f);
		task->body = 0;
	}
}

// Takes a peer for one of the wanted users. He is in no game at first.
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

// @retail 0x3a5f7c
void c_peer_list::free_slot(long slot)
{
	pool.remove_used(slots[slot].peer);
	pool.add_free(slots[slot].peer);
	slots[slot].peer = 0;
}

// Puts a peer into the group of his game. If the group exists it only counts him: the slot does not learn which group it is.
// @retail 0x3a5fa9
HRESULT c_peer_list::join_group(long slot)
{
	s_peer *peer = slots[slot].peer;
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	if (compare_sessions(&peer->data.session, none) == 0)
	{
		no_group.count++;
		slots[slot].group = &no_group;
	}
	else
	{
		dword unused = 1000;
		for (dword i = 0; i < 1000; i++)
		{
			if (compare_sessions(&peer->data.session, &groups[i].session) == 0)
			{
				groups[i].count++;
				groups[i].joinable = peer->data.state.joinable;
				if (peer->data.state.received_invite)
					groups[i].inviting++;
				return 0;
			}
			if (groups[i].count == 0 && unused == 1000)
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

// Order of the games: first those with invitations for us, then those that can be joined, then the larger ones.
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

// Order within a game: who invites us, has accepted, was invited, asks to be a friend, was asked; then who is online.
// @retail 0x3a6180
int __stdcall online_compare_peers(const s_peer *a, const s_peer *b)
{
	int order;
	if (a->data.state.value != b->data.state.value)
	{
		order = (b->data.state.value & FRIEND_INVITED_US) - (a->data.state.value & FRIEND_INVITED_US);
		if (order != 0)
			return order;
		order = (b->data.state.value & FRIEND_ACCEPTED) - (a->data.state.value & FRIEND_ACCEPTED);
		if (order != 0)
			return order;
		order = ((b->data.state.value & FRIEND_SENT_INVITE) && !(b->data.state.value & FRIEND_REFUSED)) - ((a->data.state.value & FRIEND_SENT_INVITE) && !(a->data.state.value & FRIEND_REFUSED));
		if (order != 0)
			return order;
		// the topmost bit, moved out of the sign: he has asked us to be a friend
		order = ((b->data.state.value >> 1) & FRIEND_ASKED_BY_US) - ((a->data.state.value >> 1) & FRIEND_ASKED_BY_US);
		if (order != 0)
			return order;
		order = (b->data.state.value & FRIEND_ASKED_BY_US) - (a->data.state.value & FRIEND_ASKED_BY_US);
		if (order != 0)
			return order;
	}
	int first = a->data.state.value & FRIEND_ONLINE;
	if (a->data.state.value & FRIEND_HIDDEN)
		first = 0;
	int second = b->data.state.value & FRIEND_ONLINE;
	if (b->data.state.value & FRIEND_HIDDEN)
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
		order = online_compare_peers((const s_peer *)a->peer, (const s_peer *)b->peer);
	return order;
}

// @retail 0x3a6264
void c_peer_list::sort()
{
	qsort(slots, slot_count, sizeof(s_peer_slot), online_compare_peer_slots);
}

// Fills in the request that tells the server whom to watch; an error without a gateway.
// @retail 0x3a6281
HRESULT c_peer_list::prepare_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	watch_task->body_size = slot_count * 8 + 0x2a;
	s_peer_body *body = (s_peer_body *)watch_task->body;
	body->type = 0x412;                 // watch these peers
	body->size = slot_count * 8 + 0xa;
	body->user = user;
	body->id = users[user].id;
	body->count = (word)slot_count;
	if (client->network_poll_logon(body->address, 0) != GATEWAY_ON)
		result = E_FAIL;
	else
	{
		qword *ids = body->ids;
		for (dword i = 0; i < slot_count; i++)
			ids[i] = slots[i].peer->data.id;
		watch_task->reply = watch_task->reply_data;
		watch_task->reply_size = 0x124;
		watch_task->state = 0;
		watching = 1;
	}
	return result;
}
