// Online library: the list of watched players (XOnlinePresence...): what the title wants to watch, the requests to the server, its
// news, the marks for messages. "Peer" is a watched player.
//   presence_start     makes the list with its three requests: watch these, watch nobody, news
//   XOnlinePresenceAdd, then presence_submit   the title names the players and makes them the watched ones
//   presence_step      the run of the list; news go through read_news and update_peer
//   presence_get_latest   gives the title the peers with an order number
//   presence_message_changed, presence_invite_details   listen to the messages, for the marks "has invited us" and so on
//   presence_close     frees all
// The pool, the groups and the sort order are in presence_peers.cpp. The file is apart from it only for the compiler: it must not see
// the bodies of presence_add_names and presence_clear_names.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "presence_small.cpp"
#include "layout_checks.h"

#define k_most_peer_data               0x20       // bytes from the title of a peer
#define k_news_task_size               0x1a50     // s_peer_task without its reply, then k_news_head and k_news_room, rounded up
#define k_close_time                   5000       // ms that the server has for the last request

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
CHECK_SIZE(s_peer_entry, 0x1b);

struct s_peer_entry_head { dword type; word size; };   // in front of each entry; the size is that of the entry
CHECK_SIZE(s_peer_entry_head, 0x6);
#pragma pack(pop)

#pragma pack(push, 4)
// an entry of the sorted list seen from its peer on: its own order stands in front
struct s_slot_view { s_peer *peer; s_peer_group *group; dword next_order; };
CHECK_SIZE(s_slot_view, 0xc);
#pragma pack(pop)

// Fills in the request that tells the server to watch nobody any more; the next step of its task sends it. Nothing happens if the
// last one still runs. E_FAIL if there is no secure connection to the servers.
// @retail 0x3a6374
HRESULT c_peer_list::prepare_stop_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	if (stop_task->state == k_peer_task_idle)
	{
		stop_task->body_size = k_stop_request_size;
		s_news_request *body = (s_news_request *)stop_task->body;
		body->type = k_presence_stop_watching;
		body->size = k_stop_request_size - k_message_head;
		body->user = user;
		body->user_id = users[user].id;
		if (client->network_poll_logon(body->address, 0) != k_gateway_on)
			result = E_FAIL;
		else
		{
			stop_task->reply = &stop_task->reply_data;
			stop_task->reply_size = k_peer_reply_size;
			stop_task->state = k_peer_task_start;
			watching = 0;
		}
	}
	return result;
}

// Fills in the request for news about the watched players, unless the last one still runs. E_FAIL if there is no secure connection
// to the servers.
// @retail 0x3a641c
HRESULT c_peer_list::prepare_news_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	if (news_task->state == k_peer_task_idle)
	{
		news_task->body_size = sizeof(s_news_request);
		s_news_request *body = (s_news_request *)news_task->body;
		body->type = k_presence_fetch_news;
		body->size = sizeof(s_news_request) - k_message_head;
		body->user = user;
		body->user_id = users[user].id;
		body->kind = k_news_of_peers;
		body->field_2a = 0;
		body->most = k_most_peers;
		body->room = k_news_room;
		if (client->network_poll_logon(body->address, 0) != k_gateway_on)
			result = E_FAIL;
		else
		{
			news_task->reply = &news_task->reply_data;
			news_task->reply_size = k_news_room + k_news_head;
			news_task->state = k_peer_task_start;
		}
	}
	return result;
}

// Takes the news about one player into all places in the list that the player has: there can be several, with different order numbers. In
// another game than before the player gets another group, and a known invitation no longer counts. Only the first of the places counts in the
// groups. As in the original the mark of the invitation goes before leave_group looks at it, so the old group keeps it in `inviting`; and who
// begins a game is not counted out of no_group.
// E_INVALIDARG if the news have no id; news about somebody who is not watched are ignored.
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
					if (memcmp(&first->data.session, &entry->session, sizeof(entry->session)) != 0)
						first->data.state.received_invite = 0;
					first->data.state.value = first->data.state.value & k_friend_own_bits | entry->state;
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

// Listener for details: those of an invitation have come. The peer is marked if the invitation is for the game that the player is in now.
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
		memset(session, 0, sizeof(session));
		if (message->type == k_message_game_invite && SUCCEEDED(messages_get_attribute(task, k_attribute_session, sizeof(session), session, 0, 0)))
		{
			if (message->type == k_message_game_invite && compare_sessions(session, &group->session) == 0)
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

// Public entry: adds users to those that the title wants to watch. They count from XOnlinePresenceSubmit on.
// @retail 0x3a695e
HRESULT __stdcall XOnlinePresenceAdd(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	return g_online_client->presence_add_names(list, order, count, users);
}

// Public entry: forgets the users that were added. Who is watched stays so until XOnlinePresenceSubmit.
// @retail 0x3a6969
HRESULT __stdcall XOnlinePresenceClear(c_peer_list *list)
{
	return g_online_client->presence_clear_names(list);
}

// Empties the pool and puts all peers into the free list, the last one in front.
// @retail 0x3a6974
void c_peer_pool::reset()
{
	memset(peers, 0, sizeof(peers));
	used = 0;
	for (dword i = 0; i < k_most_peers; i++)
		add_free(&peers[i]);
}

// Makes the names that were added the watched ones: who is no longer wanted goes, new ones get a place, and the server is told.
// Waits for a later step if the server is still being told (submit_waiting; the result is 0). E_FAIL if there is no free peer or no
// secure connection to the servers; the list has changed already then.
// With no names the server only stops watching, and the peers stay in the list. If that had to wait, submit_waiting is not cleared,
// and presence_step asks the server for it again and again: a mistake of the original.
// @retail 0x3a69a3
HRESULT c_client::presence_submit(c_peer_list *list)
{
	HRESULT result = 0;
	if (this == 0)
		return k_online_not_started;
	if (list->watch_task->state == k_peer_task_idle && list->stop_task->state == k_peer_task_idle)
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
		dword slot = 0;   // no free slot in front of it. The names that have one already are cleared by now
		for (i = 0; i < list->wanted_count; i++)
		{
			if (0 != list->wanted[i].id)
			{
				while (slot < k_most_peers && list->slots[slot].peer != 0)
					slot++;
				result = list->fill_slot(slot, i);
				if (FAILED(result))
					goto done;
			}
		}
		for (i = list->slot_count; i > list->wanted_count; )   // the list is shorter now: those at the end move into the gaps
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
		for (i = 0; i < list->wanted_count; i++)   // puts the names back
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

// Copies up to `count` peers with this order number: those from the first one on that stand together; the rest of `out` is zero. How many there
// are is not told, and it is no error if there are none. The slots are sorted before if a message has changed a mark (c_peer_list::changed). As
// in the original neither presence_submit nor the news ask for that, so that peers behind a gap can be missing. Who hides looks offline
// except with an invitation to us or a yes to one of ours, and who is offline shows no game.
// @retail 0x3a6ba5
HRESULT c_client::presence_get_latest(c_peer_list *list, dword order, dword count, s_peer_data *out)
{
	if (this == 0)
		return k_online_not_started;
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
				if (!(peer->state.value & (k_friend_invited_us | k_friend_accepted)))
					peer->state.value &= k_friend_own_bits;
				else
					peer->state.value &= ~k_friend_hidden;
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

// Reads the news about the watched players: first the new counters of the user, then one entry for each player. k_online_wrong_size if
// the sizes do not fit; the entries in front of that place are taken over all the same. k_online_unexpected if the server reports an
// error, or the error of the request.
// @retail 0x3a6cb6
HRESULT c_peer_list::read_news()
{
	s_peer_task *task = news_task;
	HRESULT result = task->result;
	qword received = task->request.done;
	if (SUCCEEDED(result))
	{
		s_peer_news *reply = &task->news;
		if (received < k_news_head || received != reply->size + k_message_head)
			goto bad;
		result = reply->result;
		if (FAILED(result))
		{
			result = k_online_unexpected;
			goto done;
		}
		client->network_store_notices(user, reply->counters, reply->counter_count);
		byte *end = (byte *)reply + reply->size + k_message_head;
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
			if (entry->size <= k_most_peer_data)
				update_peer(entry, entry->data);
		}
		if (next != end)
bad:
			result = k_online_wrong_size;
	}
done:
	return result;
}

// A message from a peer has come or gone: sets or clears the peer's mark for this type of message. A mark for messages of which there can be
// several goes with the last one; that of an invitation goes with any that is removed, whatever game it was for. 1 for a new invitation,
// because its details are needed (presence_invite_details), else 0. As in the original a message that changes nothing also clears `changed`
// if an earlier one has set it.
// @retail 0x3a6dcf
HRESULT c_peer_list::apply_message(long slot, long removed, s_message *message)
{
	HRESULT result = 0;
	s_peer *peer = slots[slot].peer;
	s_peer_group *group = slots[slot].group;
	changed = 1;
	switch (message->type)
	{
	case k_message_competition_request:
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
	case k_message_competition_reminder:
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
	case k_message_team_recruit:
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
	case k_message_game_invite:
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
	case k_message_friend_request:
		if (removed)
			peer->data.state.received_request = 0;
		else
			peer->data.state.received_request = 1;
		break;
	case k_message_from_title:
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

// Listener of the messages: hands a message to the peer who sent it, if that player is watched. 1 if its details are wanted, else 0.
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

// Public entry: makes the users that were added the watched ones, and tells the server.
// @retail 0x3a6f9b
HRESULT __stdcall XOnlinePresenceSubmit(c_peer_list *list)
{
	return g_online_client->presence_submit(list);
}

// Public entry: copies up to `count` watched users with this order number; the rest of `peers` is zero. See presence_get_latest.
// @retail 0x3a6fa6
HRESULT __stdcall XOnlinePresenceGetLatest(c_peer_list *list, dword order, dword count, s_peer_data *peers)
{
	return g_online_client->presence_get_latest(list, order, count, peers);
}

// Frees the list of watched players with its tasks. If the server watches somebody for us it is told first, and gets up to 5 s for it.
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
			dword start = GetTickCount();
			HRESULT result;
			do
			{
				result = task_continue(list->stop_task);
				if (GetTickCount() - start > k_close_time)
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
	memory_free(list, k_peer_list_tag);
}

// Continues the requests of the list, and asks for the news when the counters of the user show that there are some. k_online_news if
// there is something new for the title, else 0, or the first error of a request; the list goes on after an error.
// @retail 0x3a7074
HRESULT c_client::presence_step(c_peer_list *list)
{
	HRESULT result = list->changed ? k_online_news : 0;
	HRESULT status;
	if (list->titles_task != 0 && task_continue(list->titles_task) == k_online_news)
		result = k_online_news;
	if (list->submit_waiting)
	{
		status = presence_submit(list);
		if (FAILED(status))
			goto failed;
	}
	if (list->watch_task->state != k_peer_task_idle)
	{
		status = task_continue(list->watch_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->stop_task->state != k_peer_task_idle)
	{
		status = task_continue(list->stop_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->news_task->state != k_peer_task_idle)
	{
		status = task_continue(list->news_task);
		if (status != 0)
		{
			if (FAILED(status))
				goto failed;
			status = list->read_news();
			if (FAILED(status))
				goto failed;
			result = k_online_news;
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

// Makes the list of watched players with its three requests, and lets it listen to the messages. An error if the user is not logged
// on (logon_check_user) or if there is no memory; what was made is freed then, and `out` is not set.
// @retail 0x3a71e3
HRESULT c_client::presence_start(long user, void *event, c_peer_list **out)
{
	if (this == 0)
		return k_online_not_started;
	c_peer_list *list = 0;
	HRESULT result = logon_check_user("XOnlinePresenceInit", user);
	if (FAILED(result))
		goto done;
	logon_get_users();
	list = (c_peer_list *)memory_allocate_cleared(sizeof(c_peer_list), k_peer_list_tag);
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

	// the request that tells the server whom to watch
	s_peer_task *task;
	task = list->watch_task = (s_peer_task *)memory_allocate_cleared(sizeof(s_peer_task), k_watch_task_tag);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_message_services[k_presence_server], event);
	service_task_set_method(task, online_presence_method(k_presence_watch_peers));
	task->run = &c_client::teams_request_step;
	task->close = &c_client::presence_free_body;
	task->tag = k_watch_task_tag;
	task->state = k_peer_task_idle;
	task->body_size = k_watch_request_head + k_most_peers * sizeof(qword);
	task->body = (s_news_request *)memory_allocate_cleared(task->body_size, k_peer_body_tag);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	// the one that tells it to watch nobody any more
	task = list->stop_task = (s_peer_task *)memory_allocate_cleared(sizeof(s_peer_task), k_stop_task_tag);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_message_services[k_presence_server], event);
	service_task_set_method(task, online_presence_method(k_presence_stop_watching));
	task->run = &c_client::teams_request_step;
	task->close = &c_client::presence_free_body;
	task->tag = k_stop_task_tag;
	task->state = k_peer_task_idle;
	task->body_size = k_stop_request_size;
	task->body = (s_news_request *)memory_allocate_cleared(task->body_size, k_peer_body_tag);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	// the one that asks for news
	task = list->news_task = (s_peer_task *)memory_allocate_cleared(k_news_task_size, k_news_task_tag);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	service_task_init(task, &g_online_message_services[k_notification_server], event);
	service_task_set_method(task, online_notification_method(k_presence_fetch_news));
	task->run = &c_client::notification_continue;
	task->close = &c_client::presence_free_body;
	task->tag = k_news_task_tag;
	task->state = k_peer_task_idle;
	task->body_size = sizeof(s_news_request);
	task->body = (s_news_request *)memory_allocate_cleared(task->body_size, k_peer_body_tag);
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

// Public entry: makes the list of watched users, which is a task too.
// @retail 0x3a8316
HRESULT __stdcall XOnlinePresenceInit(long user, void *event, c_peer_list **out)
{
	return g_online_client->presence_start(user, event, out);
}
