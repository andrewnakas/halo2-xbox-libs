// Online library: the list of watched players (XOnlinePresence...): what the title wants to watch, the requests to the server, its
// news, the marks for messages. It must not see the bodies of 3a5d94 and 3a5e3f (presence_peers.cpp).
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "presence_small.cpp"

// requests to the servers for presence and notification, and replies
#define NEWS_ROOM                    0x1870     // for the counters and the entries

#define MOST_PEERS                   1000
#define PEER_TASK_START              0          // the request goes out at the next step
#define PEER_TASK_IDLE               3

// the bits of s_peer_flags
#define PEER_HIDDEN                  4
#define PEER_INVITED                 0x18000000 // received_invite | invite_accepted
#define PEER_OWN_STATE               0xfc000000 // made here from messages; the server sends the other bits

#pragma pack(push, 1)
struct s_peer_entry               // one peer in the news; its data follow
{
	qword id;
	dword title_id;
	dword state;                  // 0xc
	s_session_id session;         // 0x10
	word size;                    // 0x18
	byte data[1];                 // 0x1a
};

struct s_peer_entry_head { dword type; word size; };

struct s_peer_request             // the requests of the peer list
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	long user;                    // 0x8
	byte address[0x14];           // 0xc
	qword id;                     // 0x20
	word kind;                    // of news
	dword field_2a;
	word most;                    // entries in the reply
	dword room;                   // bytes in the reply
};
#pragma pack(pop)

#pragma pack(push, 4)
// an entry of the sorted list seen from its peer on: its own order stands in front
struct s_slot_view { s_peer *peer; s_peer_group *group; dword next_order; };
#pragma pack(pop)

// Fills in the request that tells the server to watch nobody any more; an error without a gateway.
// @retail 0x3a6374
HRESULT c_peer_list::prepare_stop_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	if (stop_task->state == PEER_TASK_IDLE)
	{
		stop_task->body_size = 0x28;
		s_peer_request *body = (s_peer_request *)stop_task->body;
		body->type = PRESENCE_STOP_WATCHING;
		body->size = 8;
		body->user = user;
		body->id = users[user].id;
		if (client->network_poll_logon(body->address, 0) != 6)
			result = E_FAIL;
		else
		{
			stop_task->reply = &stop_task->reply_data;
			stop_task->reply_size = 0x124;
			stop_task->state = PEER_TASK_START;
			watching = 0;
		}
	}
	return result;
}

// Fills in the request for news about the watched players, unless the last one still runs.
// @retail 0x3a641c
HRESULT c_peer_list::prepare_news_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	if (news_task->state == PEER_TASK_IDLE)
	{
		news_task->body_size = 0x34;
		s_peer_request *body = (s_peer_request *)news_task->body;
		body->type = PRESENCE_FETCH_NEWS;
		body->size = 0x14;
		body->user = user;
		body->id = users[user].id;
		body->kind = NEWS_OF_PEERS;
		body->field_2a = 0;
		body->most = MOST_PEERS;
		body->room = NEWS_ROOM;
		if (client->network_poll_logon(body->address, 0) != 6)
			result = E_FAIL;
		else
		{
			news_task->reply = &news_task->reply_data;
			news_task->reply_size = NEWS_ROOM + 0x3e;
			news_task->state = PEER_TASK_START;
		}
	}
	return result;
}

// Takes the news about one player into all of his places in the list. If he is in another game now, his group changes and a
// known invitation no longer counts.
// @retail 0x3a64d4
HRESULT c_peer_list::update_peer(s_peer_entry *entry, const void *data)
{
	HRESULT result = 0;
	if (entry->id == 0)
		result = E_INVALIDARG;
	else
	{
		s_peer_group *group = 0;
		s_peer *first = 0;
		for (dword i = 0; i < slot_count; i++)
		{
			if (slots[i].peer->data.id == entry->id)
			{
				if (first == 0)
				{
					first = slots[i].peer;
					byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
					if (memcmp(&first->data.session, &entry->session, 8) != 0)
						first->data.state.received_invite = 0;
					first->data.state.value = first->data.state.value & PEER_OWN_STATE | entry->state;
					first->data.session = entry->session;
					first->data.title_id = entry->title_id;
					if (entry->size > 0 && data != 0)
					{
						first->data.size = (byte)entry->size;
						memset(first->data.data, 0, sizeof(first->data.data));
						memcpy(first->data.data, data, entry->size);
					}
					if (compare_sessions(&first->data.session, &slots[i].group->session) != 0)
					{
						if (compare_sessions(none, &slots[i].group->session) != 0)
							leave_group(i);
						join_group(i);
					}
					else
						slots[i].group->joinable = slots[i].peer->data.state.joinable;
					group = slots[i].group;
				}
				else
				{
					slots[i].peer->data = first->data;
					slots[i].group = group;
				}
			}
		}
	}
	return result;
}

// True if the user has no other message of the same type from the same sender.
// @retail 0x3a666c
long c_client::messages_is_only_one(long user, s_message *message)
{
	s_message *messages;
	dword count;
	messages_get_list(user, &messages, &count);
	for (dword i = 0; i < count; i++)
		if (messages[i].sender == message->sender && messages[i].type == message->type && messages[i].number != message->number)
			return 0;
	return 1;
}

// The details of an invitation have come: the peer is marked if the invitation is for the game that he is in now.
// @retail 0x3a66cc
void c_client::presence_invite_details(c_peer_list *list, long, s_message *message, s_message_task *task)
{
	dword i;
	for (i = 0; i < list->slot_count; i++)
		if (list->slots[i].peer->data.id == message->sender)
			break;
	if (i != list->slot_count)
	{
		s_peer *peer = list->slots[i].peer;
		s_peer_group *group = list->slots[i].group;
		byte session[8];
		memset(session, 0, 8);
		if (message->type == MESSAGE_GAME_INVITE && SUCCEEDED(messages_get_attribute(task, ATTRIBUTE_SESSION, 8, session, 0, 0)))
		{
			if (message->type == MESSAGE_GAME_INVITE && compare_sessions(session, &group->session) == 0)
			{
				if (!peer->data.state.received_invite)
					group->inviting++;
				peer->data.state.received_invite = 1;
				peer->data.state.invite_accepted = 0;
				peer->data.state.invite_rejected = 0;
				list->changed = 1;
			}
		}
	}
}

// @retail 0x3a695e
HRESULT __stdcall XOnlinePresenceAdd(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	return g_online_client->presence_add_names(list, order, count, users);
}

// @retail 0x3a6969
HRESULT __stdcall XOnlinePresenceClear(c_peer_list *list)
{
	return g_online_client->presence_clear_names(list);
}

// Empties the pool and puts all peers into the free list.
// @retail 0x3a6974
void c_peer_pool::reset()
{
	memset(peers, 0, sizeof(peers));
	used = 0;
	for (dword i = 0; i < MOST_PEERS; i++)
		add_free(&peers[i]);
}

// Makes the names that were added the watched ones: who is no longer wanted goes, new ones get a place, and the server is told.
// Waits for a later step if the server is still being told.
// @retail 0x3a69a3
HRESULT c_client::presence_submit(c_peer_list *list)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (list->watch_task->state == PEER_TASK_IDLE && list->stop_task->state == PEER_TASK_IDLE)
	{
		if (list->wanted_count == 0)
			return list->prepare_stop_request();
		dword i;
		for (i = 0; i < list->slot_count; i++)
		{
			long found = 0;
			for (dword j = 0; j < list->wanted_count; j++)
			{
				if (list->slots[i].peer->data.id == list->wanted[j].id && list->slots[i].order == list->wanted[j].order)
				{
					memset(&list->wanted[j], 0, sizeof(list->wanted[j]));
					found = 1;
				}
			}
			if (!found)
			{
				list->leave_group(i);
				list->free_slot(i);
				memset(&list->slots[i], 0, sizeof(list->slots[i]));
			}
		}
		dword slot = 0;
		for (i = 0; i < list->wanted_count; i++)
		{
			if (0 != list->wanted[i].id)
			{
				while (slot < MOST_PEERS && list->slots[slot].peer != 0)
					slot++;
				result = list->fill_slot(slot, i);
				if (FAILED(result))
					goto done;
			}
		}
		for (i = list->slot_count; i > list->wanted_count; )
		{
			i--;
			if (list->slots[i].peer != 0)
			{
				while (list->slots[slot].peer != 0)
					slot++;
				list->slots[slot] = list->slots[i];
				memset(&list->slots[i], 0, sizeof(list->slots[i]));
			}
		}
		for (i = 0; i < list->wanted_count; i++)
		{
			list->wanted[i].id = list->slots[i].peer->data.id;
			list->wanted[i].order = list->slots[i].order;
		}
		list->slot_count = list->wanted_count;
		result = list->prepare_request();
		if (SUCCEEDED(result))
			list->submit_waiting = 0;
	}
	else
		list->submit_waiting = 1;
done:
	return result;
}

// Copies the peers with this order number, sorted. Who hides himself looks offline unless he invites us, and who is offline
// shows no game.
// @retail 0x3a6ba5
HRESULT c_client::presence_get_latest(c_peer_list *list, dword order, dword count, s_peer_data *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	memset(out, 0, count * sizeof(s_peer_data));
	if (list->changed)
	{
		list->sort();
		list->changed = 0;
	}
	dword first;
	for (first = 0; first < list->slot_count; first++)
		if (order == list->slots[first].order)
			break;
	if (first < list->slot_count)
	{
		dword i = first;
		dword j = 0;
		s_peer_data *peer = out;
		s_slot_view *slot = (s_slot_view *)&list->slots[first].peer;
		for (; i < list->slot_count && j < count && order == slot[-1].next_order; i++, peer++, j++, slot++)
		{
			*peer = slot->peer->data;
			if (peer->state.hidden)
			{
				if (!(peer->state.value & PEER_INVITED))
					peer->state.value &= PEER_OWN_STATE;
				else
					peer->state.value &= ~PEER_HIDDEN;
			}
			if (!peer->state.online)
			{
				peer->state.received_invite = 0;
				memset(&peer->session, 0, sizeof(peer->session));
				peer->title_id = 0;
				peer->size = 0;
				memset(peer->data, 0, sizeof(peer->data));
			}
		}
	}
	return 0;
}

// Reads the news about the watched players: first the new counters of the user, then one entry for each player.
// @retail 0x3a6cb6
HRESULT c_peer_list::read_news()
{
	s_peer_task *task = news_task;
	HRESULT result = task->result;
	qword received = task->request.done;
	if (SUCCEEDED(result))
	{
		s_peer_news *reply = &task->news;
		if (received < 0x3e || received != reply->size + 0x20)
			goto bad;
		result = reply->result;
		if (FAILED(result))
		{
			result = ONLINE_UNEXPECTED;
			goto done;
		}
		client->network_store_notices(user, reply->counters, reply->counter_count);
		byte *end = (byte *)reply + reply->size + 0x20;
		byte *next = (byte *)&reply->counters[reply->counter_count];
		if (next > end)
			goto bad;
		for (dword i = 0; i < reply->entry_count; i++)
		{
			s_peer_entry_head *header = (s_peer_entry_head *)next;
			next += sizeof(s_peer_entry_head);
			if (next > end)
				goto bad;
			byte *limit = next + header->size;
			s_peer_entry *entry = (s_peer_entry *)next;
			next = entry->data;
			if (next > end || next > limit)
				goto bad;
			next += entry->size;
			if (next > end || next > limit)
				goto bad;
			if (entry->size <= 0x20)
				update_peer(entry, entry->data);
		}
		if (next != end)
bad:
			result = ONLINE_WRONG_SIZE;
	}
done:
	return result;
}

// A message from a peer has come or gone: sets or clears his mark for this type of message. True for a new invitation, because
// its details are needed.
// @retail 0x3a6dcf
HRESULT c_peer_list::apply_message(long slot, long removed, s_message *message)
{
	HRESULT result = 0;
	s_peer *peer = slots[slot].peer;
	s_peer_group *group = slots[slot].group;
	changed = 1;
	switch (message->type)
	{
	case MESSAGE_COMPETITION_REQUEST:
		if (removed)
		{
			if (client->messages_is_only_one(user, message))
				peer->data.state.competition_request = 0;
			else
				changed = 0;
		}
		else
			peer->data.state.competition_request = 1;
		break;
	case MESSAGE_COMPETITION_REMINDER:
		if (removed)
		{
			if (client->messages_is_only_one(user, message))
				peer->data.state.competition_reminder = 0;
			else
				changed = 0;
		}
		else
			peer->data.state.competition_reminder = 1;
		break;
	case MESSAGE_TEAM_RECRUIT:
		if (removed)
		{
			if (client->messages_is_only_one(user, message))
				peer->data.state.team_recruit = 0;
			else
				changed = 0;
		}
		else
			peer->data.state.team_recruit = 1;
		break;
	case MESSAGE_GAME_INVITE:
		if (removed)
		{
			peer->data.state.received_invite = 0;
			peer->data.state.invite_accepted = 0;
			peer->data.state.invite_rejected = 0;
			if (group->inviting)
				group->inviting--;
		}
		else
		{
			changed = 0;
			result = 1;
		}
		break;
	case MESSAGE_FRIEND_REQUEST:
		if (removed)
			peer->data.state.received_request = 0;
		else
			peer->data.state.received_request = 1;
		break;
	case MESSAGE_FROM_TITLE:
		if (removed)
		{
			if (client->messages_is_only_one(user, message))
				peer->data.state.title_message = 0;
			else
				changed = 0;
		}
		else
			peer->data.state.title_message = 1;
		break;
	default:
		changed = 0;
		break;
	}
	return result;
}

// Listener of the messages: hands a message to the peer who sent it, if he is watched.
// @retail 0x3a6f06
HRESULT c_client::presence_message_changed(c_peer_list *list, long, long removed, s_message *message)
{
	HRESULT result = 0;
	dword i;
	for (i = 0; i < list->slot_count; i++)
		if (list->slots[i].peer->data.id == message->sender)
			break;
	if (i != list->slot_count)
		result = list->apply_message(i, removed, message);
	return result;
}

// @retail 0x3a6f9b
HRESULT __stdcall XOnlinePresenceSubmit(c_peer_list *list)
{
	return g_online_client->presence_submit(list);
}

// @retail 0x3a6fa6
HRESULT __stdcall XOnlinePresenceGetLatest(c_peer_list *list, dword order, dword count, s_peer_data *peers)
{
	return g_online_client->presence_get_latest(list, order, count, peers);
}

// Frees the list of watched players. The server is told, and gets up to 5 s for it.
// @retail 0x3a6fb1
void c_client::presence_close(c_peer_list *list)
{
	if (list->titles_task != 0)
	{
		task_close(list->titles_task);
		list->titles_task = 0;
	}
	if (list->watch_task != 0)
	{
		service_task_close(list->watch_task);
		list->watch_task = 0;
	}
	if (list->news_task != 0)
	{
		service_task_close(list->news_task);
		list->news_task = 0;
	}
	if (list->watching != 0)
	{
		if (SUCCEEDED(list->prepare_stop_request()))
		{
			dword start = function_3314b0();
			HRESULT result;
			do
			{
				result = task_continue(list->stop_task);
				if (function_3314b0() - start > 5000)
					break;
			}
			while (result == 0);
		}
	}
	if (list->stop_task != 0)
	{
		service_task_close(list->stop_task);
		list->stop_task = 0;
	}
	messages_remove_listener((message_listener)&c_client::presence_message_changed, (details_listener)&c_client::presence_invite_details, list->user, list);
	peer_lists[list->user] = 0;
	memory_free(list, 0x808e);
}

// Continues the requests of the list. Tells the title if there is something new, and asks for the news when the counters of the
// user show that there are some.
// @retail 0x3a7074
HRESULT c_client::presence_step(c_peer_list *list)
{
	HRESULT result = list->changed ? ONLINE_NEWS : 0;
	HRESULT status;
	if (list->titles_task != 0 && task_continue(list->titles_task) == ONLINE_NEWS)
		result = ONLINE_NEWS;
	if (list->submit_waiting)
	{
		status = presence_submit(list);
		if (FAILED(status))
			goto failed;
	}
	if (list->watch_task->state != PEER_TASK_IDLE)
	{
		status = task_continue(list->watch_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->stop_task->state != PEER_TASK_IDLE)
	{
		status = task_continue(list->stop_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->news_task->state != PEER_TASK_IDLE)
	{
		status = task_continue(list->news_task);
		if (status != 0)
		{
			if (FAILED(status))
				goto failed;
			status = list->read_news();
			if (FAILED(status))
				goto failed;
			result = ONLINE_NEWS;
		}
	}
	if (events.events_peer_news_wait(list->user))
	{
		status = list->prepare_news_request();
		if (FAILED(status))
failed:
			result = status;
	}
	return result;
}

// Makes the list of watched players with its three requests, and lets it listen to the messages.
// @retail 0x3a71e3
HRESULT c_client::presence_start(long user, void *event, c_peer_list **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	c_peer_list *list = 0;
	HRESULT result = logon_check_user("XOnlinePresenceInit", user);
	if (FAILED(result))
		goto done;
	logon_get_users();
	list = (c_peer_list *)memory_allocate_cleared(sizeof(c_peer_list), 0x808e);
	if (list == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task_init(list);
	list->run = &c_client::presence_step;
	list->cleanup = &c_client::presence_close;
	list->user = user;
	list->pool.reset();

	s_peer_task *task;
	task = list->watch_task = (s_peer_task *)memory_allocate_cleared(sizeof(s_peer_task), 0x809c);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_message_services[PRESENCE_SERVER], event);
	service_task_set_method(task, online_presence_method(PRESENCE_WATCH_PEERS));
	task->run = &c_client::teams_request_step;
	task->close = &c_client::presence_free_body;
	task->tag = 0x809c;
	task->state = PEER_TASK_IDLE;
	task->body_size = 0x1f6a;
	task->body = (s_peer_request *)memory_allocate_cleared(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	task = list->stop_task = (s_peer_task *)memory_allocate_cleared(sizeof(s_peer_task), 0x809d);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_message_services[PRESENCE_SERVER], event);
	service_task_set_method(task, online_presence_method(PRESENCE_STOP_WATCHING));
	task->run = &c_client::teams_request_step;
	task->close = &c_client::presence_free_body;
	task->tag = 0x809d;
	task->state = PEER_TASK_IDLE;
	task->body_size = 0x28;
	task->body = (s_peer_request *)memory_allocate_cleared(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	task = list->news_task = (s_peer_task *)memory_allocate_cleared(0x1a50, 0x809e);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_message_services[NOTIFICATION_SERVER], event);
	service_task_set_method(task, online_notification_method(PRESENCE_FETCH_NEWS));
	task->run = &c_client::notification_continue;
	task->close = &c_client::presence_free_body;
	task->tag = 0x809e;
	task->state = PEER_TASK_IDLE;
	task->body_size = 0x34;
	task->body = (s_peer_request *)memory_allocate_cleared(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = title_names_start(event, &list->titles_task);
	if (FAILED(result))
		goto done;
	list->client = this;
	*out = list;
	peer_lists[user] = list;
	messages_add_listener((message_listener)&c_client::presence_message_changed, (details_listener)&c_client::presence_invite_details, user, list);
done:
	if (FAILED(result))
	{
		if (list != 0)
			presence_close(list);
	}
	return result;
}

// @retail 0x3a8316
HRESULT __stdcall XOnlinePresenceInit(long user, void *event, c_peer_list **out)
{
	return g_online_client->presence_start(user, event, out);
}
