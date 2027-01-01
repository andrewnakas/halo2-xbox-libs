// Online library: the list of watched players (XOnlinePresence...): what the title wants to watch, the requests to the server, its
// news, the marks for messages. "Peer" is a watched player.
//   presence_start     makes the list with its three requests: watch these, watch nobody, news
//   XOnlinePresenceAdd, then presence_submit   the title names the players and makes them the watched ones
//   presence_step      the run of the list; the news goes through read_news and update_peer
//   presence_get_latest   gives the title the peers with an order number
//   presence_message_changed   updates marks. presence_invite_details asks for the session before the details task has finished.
//   presence_close     frees all
// The pool, the groups and the sort order are in presence_peers.cpp. The file is apart from it only for the compiler: it must not see
// the bodies of presence_add_names and presence_clear_names.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "presence_small.cpp"
#include "layout_checks.h"

#define k_most_peer_data               0x20       // bytes from the title of a peer
#define k_news_task_size               (offsetof(s_peer_task, reply_data) + k_news_head + k_news_room + 3 & ~3)     // with the whole reply, in whole dwords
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
// An entry of the sorted list (s_peer_slot) seen from its peer on, so that the order of the entry after it comes last. The order of the entry
// itself is slot[-1].next_order.
struct s_slot_view { s_peer *peer; s_peer_group *group; dword next_order; };
CHECK_SIZE(s_slot_view, 0xc);
#pragma pack(pop)

// Fills in the request that tells the server to watch nobody anymore; the next step of its task sends it. Nothing happens if the
// last one still runs. Returns E_FAIL if there is no secure connection to the servers.
// @retail 0x3a6374
HRESULT c_peer_list::prepare_stop_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	if (stop_task->state == k_service_task_done)
	{
		stop_task->body_size = k_stop_request_size;
		s_news_request *body = (s_news_request *)stop_task->body;
		body->type = k_presence_stop_watching;
		body->size = k_stop_request_size - k_message_head;
		body->user = user;
		body->user_id = users[user].id;
		if (client->network_poll_logon(body->online_id, 0) != k_connection_on)
			result = E_FAIL;
		else
		{
			stop_task->reply = &stop_task->reply_data;
			stop_task->reply_size = k_peer_reply_size;
			stop_task->state = k_service_task_send;
			watching = 0;
		}
	}
	return result;
}

// Fills in the request for news about the watched players, unless the last one still runs. Returns E_FAIL if there is no secure connection to
// the servers.
// @retail 0x3a641c
HRESULT c_peer_list::prepare_news_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	if (news_task->state == k_service_task_done)
	{
		news_task->body_size = sizeof(s_news_request);
		s_news_request *body = (s_news_request *)news_task->body;
		body->type = k_presence_fetch_news;
		body->size = sizeof(s_news_request) - k_message_head;
		body->user = user;
		body->user_id = users[user].id;
		body->kind = k_news_of_peers;
		body->result = 0;
		body->most = k_most_peers;
		body->room = k_news_room;
		if (client->network_poll_logon(body->online_id, 0) != k_connection_on)
			result = E_FAIL;
		else
		{
			news_task->reply = &news_task->reply_data;
			news_task->reply_size = k_news_room + k_news_head;
			news_task->state = k_service_task_send;
		}
	}
	return result;
}

// Takes the news about one player into all places in the list that the player has: there can be several, with different order numbers. The first
// one takes the news and counts in the groups, the others get a copy of it. In another session than before the player counts in another group, and
// a known invitation no longer does. As in the original the groups, by which the list is sorted, are not kept right: who joins a session is not
// counted out of no_group, and the places in the list keep the old group if there is one for the new session already (see join_group). The mark of
// the invitation goes before leave_group looks at it, so that the old group would keep it in `inviting`; but nothing in the library sets that
// mark (see presence_invite_details). Returns E_INVALIDARG if the news has no id; news about somebody who is not watched is ignored.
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
					// the first place gets the news
					first = slots[i].peer;
					byte none[k_session_size] = { 0, 0, 0, 0, 0, 0, 0, 0 };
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
					// another game means another group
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
					// each other one gets a copy
					slots[i].peer->data = first->data;
					slots[i].group = group;
				}
			}
		}
	}
	return result;
}

// Returns true if the user has no other message of the same type from the same sender.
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

// Returns the first slot of the player who has sent a message, or slot_count if the player is not watched.
__forceinline dword find_sender(const c_peer_list *list, const s_message *message)
{
	dword i;
	for (i = 0; i < list->slot_count; i++)
		if (list->slots[i].peer->data.id == message->sender)
			break;
	return i;
}

// Listener for the details of messages: when those of an invitation have come, it is meant to mark the watched player who sent it, if the
// invitation is for the game that this player is in now. As in the original no peer is ever marked here: the task that brings the details has
// not finished yet when this is called, and messages_get_attribute gives k_online_busy (see messages_details_arrived).
// @retail 0x3a66cc
void c_client::presence_invite_details(c_peer_list *list, long, s_message *message, s_message_task *task)
{
	dword i = find_sender(list, message);
	if (i != list->slot_count)
	{
		s_peer *peer = list->slots[i].peer;
		s_peer_group *group = list->slots[i].group;
		byte session[k_session_size];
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

// Adds users to those that the title wants to watch (public entry). They count from XOnlinePresenceSubmit on.
// @retail 0x3a695e
extern "C" HRESULT __stdcall XOnlinePresenceAdd(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	return g_online_client->presence_add_names(list, order, count, users);
}

// Forgets the users that were added (public entry). Who is watched stays so until XOnlinePresenceSubmit.
// @retail 0x3a6969
extern "C" HRESULT __stdcall XOnlinePresenceClear(c_peer_list *list)
{
	return g_online_client->presence_clear_names(list);
}

// Empties the pool and puts all peers into the free list, the last one in front. The free list must be empty before: this does not clear it.
// @retail 0x3a6974
void c_peer_pool::reset()
{
	memset(peers, 0, sizeof(peers));
	used = 0;
	for (dword i = 0; i < k_most_peers; i++)
		add_free(&peers[i]);
}

// Makes the names that were added the watched ones, and tells the server. A place in the list stays if both its player and its order number are
// still wanted; the others are given up, and the new names get places. Waits for a later step if the server is still being told
// (submit_waiting; the result is 0). Returns E_FAIL if there is no secure connection to the servers, or no free peer for a new name; if there
// were names, the list has changed already then. With no names the server only stops watching, and the peers stay in the list. As in the
// original submit_waiting is not cleared if a call without names had to wait: presence_step then asks the server again and again to stop
// watching, until names are submitted.
// @retail 0x3a69a3
HRESULT c_client::presence_submit(c_peer_list *list)
{
	HRESULT result = 0;
	if (this == 0)
		return k_online_not_started;
	if (list->watch_task->state == k_service_task_done && list->stop_task->state == k_service_task_done)
	{
		if (list->wanted_count == 0)
			return list->prepare_stop_request();
		// which places stay? The others are given up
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

// Copies up to `count` peers with this order number, from the first one in the list up to the next peer with another number; the rest of `out` is
// zero. How many there are is not told, and it is no error if there are none. The slots are sorted before if a message has changed a mark
// (c_peer_list::changed). As in the original presence_submit does not have the list sorted, though it puts new names into any free place: peers
// of this number that stand behind one with another number are then missing. Who hides looks offline except with an invitation to us or a yes to
// one of ours, and who is offline shows no game.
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

// Reads the news about the watched players: first the new counters of the user, then one entry for each player. One with more than 32 bytes of
// data is passed over, and an error of update_peer is not reported. Returns k_online_wrong_size if the sizes do not fit; the entries in front of
// that place are used anyway. Returns k_online_unexpected if the server reports an error, or the error of the request.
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
		// the counters, then the entries
		client->network_store_notices(user, reply->counters, reply->counter_count);
		byte *end;
		byte *next;
		end = (byte *)reply + reply->size + k_message_head;
		next = (byte *)&reply->counters[reply->counter_count];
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
			goto bad;
	}
	goto done;
bad:
	result = k_online_wrong_size;
done:
	return result;
}

// Sets the mark for a type of messages when one has come, and clears it when the last one of this type from the peer is gone.
#define CHANGE_MARK(mark) \
	if (removed) \
	{ \
		if (client->messages_is_only_one(user, message)) \
			peer->data.state.mark = 0; \
		else \
			changed = 0; \
	} \
	else \
		peer->data.state.mark = 1

// Sets or clears a peer's mark for a type of message, when one from that peer has come or gone. A mark for messages of which there can be
// several goes with the last one; that of an invitation goes with any that is removed, whatever game it was for. Returns 1 for a new invitation,
// because its details are needed (presence_invite_details), else 0. As in the original a message that touches no mark clears `changed` even if
// an earlier one has set it: the list is then not sorted, and presence_step does not report the earlier change with k_online_news.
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
		CHANGE_MARK(competition_request);
		break;
	case k_message_competition_reminder:
		CHANGE_MARK(competition_reminder);
		break;
	case k_message_team_recruit:
		CHANGE_MARK(team_recruit);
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
		CHANGE_MARK(title_message);
		break;
	default:
		changed = 0;
		break;
	}
	return result;
}

// Listener of the messages: hands a message to the peer who sent it, if that player is watched. Returns 1 if its details are wanted, else 0.
// @retail 0x3a6f06
HRESULT c_client::presence_message_changed(c_peer_list *list, long, long removed, s_message *message)
{
	HRESULT result = 0;
	dword i = find_sender(list, message);
	if (i != list->slot_count)
		result = list->apply_message(i, removed, message);
	return result;
}

// Makes the users that were added the watched ones, and tells the server (public entry).
// @retail 0x3a6f9b
extern "C" HRESULT __stdcall XOnlinePresenceSubmit(c_peer_list *list)
{
	return g_online_client->presence_submit(list);
}

// Copies up to `count` watched users with this order number; the rest of `peers` is zero (public entry). See presence_get_latest.
// @retail 0x3a6fa6
extern "C" HRESULT __stdcall XOnlinePresenceGetLatest(c_peer_list *list, dword order, dword count, s_peer_data *peers)
{
	return g_online_client->presence_get_latest(list, order, count, peers);
}

// Frees the list of watched players and its tasks. If `watching` is set, tries to tell the server to stop first.
// Allows up to 5 seconds for the stop request if preparation succeeds. A stop request already prepared clears
// `watching`, so this function does not wait for it.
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

// Continues the requests of the list, and asks for the news when the counters of the user show that there are some.
//
// Returns k_online_news if the list has changed since the title last read it, if names of titles have come, or if a reply with news has come,
// even one without entries. Else it returns 0, or the first error of a request (one of the look-up of title names does not count); the list goes
// on after an error.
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
	// the three requests, each if it is under way
	if (list->watch_task->state != k_service_task_done)
	{
		status = task_continue(list->watch_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->stop_task->state != k_service_task_done)
	{
		status = task_continue(list->stop_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->news_task->state != k_service_task_done)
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
	// does more news wait at the server?
	if (events.events_peer_news_wait(list->user))
	{
		status = list->prepare_news_request();
		if (FAILED(status))
			goto failed;
	}
	goto done;
failed:
	result = status;
done:
	return result;
}

// Makes one of the three requests of the list, with memory for its body; sizes in bytes. It does nothing until its state says so. Leaves the
// function if there is no memory; what was made is freed with the list.
#define MAKE_REQUEST(member, task_size, task_tag, server, method, step, size_of_body) \
	task = list->member = (s_peer_task *)memory_allocate_cleared(task_size, task_tag); \
	if (task == 0) \
	{ \
		result = E_OUTOFMEMORY; \
		goto done; \
	} \
	service_task_init(task, &g_online_message_services[server], event); \
	service_task_set_method(task, method); \
	task->run = &c_client::step; \
	task->close = &c_client::presence_free_body; \
	task->tag = task_tag; \
	task->state = k_service_task_done; \
	task->body_size = size_of_body; \
	task->body = (s_news_request *)memory_allocate_cleared(task->body_size, k_peer_body_tag); \
	if (task->body == 0) \
	{ \
		result = E_OUTOFMEMORY; \
		goto done; \
	}

// Makes the list of watched players with its three requests, and lets it listen to the messages, if there is a place for one more listener
// (messages_add_listener). Returns an error if the user is not logged on (logon_check_user), if there is no memory, or that of title_names_start;
// what was made is freed then, and `out` is not set.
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
	MAKE_REQUEST(watch_task, sizeof(s_peer_task), k_watch_task_tag, k_presence_server, online_presence_method(k_presence_watch_peers),
		service_task_run_with_result, k_watch_request_head + k_most_peers * sizeof(qword));

	// the one that tells it to watch nobody anymore
	MAKE_REQUEST(stop_task, sizeof(s_peer_task), k_stop_task_tag, k_presence_server, online_presence_method(k_presence_stop_watching),
		service_task_run_with_result, k_stop_request_size);

	// the one that asks for news
	MAKE_REQUEST(news_task, k_news_task_size, k_news_task_tag, k_notification_server, online_notification_method(k_presence_fetch_news),
		notification_continue, sizeof(s_news_request));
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

// Makes the list of watched users, which is a task too (public entry).
// @retail 0x3a8316
extern "C" HRESULT __stdcall XOnlinePresenceInit(long user, void *event, c_peer_list **out)
{
	return g_online_client->presence_start(user, event, out);
}
