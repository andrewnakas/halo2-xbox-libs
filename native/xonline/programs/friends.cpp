// The programs about friends: who they are and what they do, asking and answering, blocked users, invitations, players that a game watches, and invitations
// that come as a message. As in a game several tasks go on side by side: that of the logon, that of the friends service, and that of the list. Begin with
// friends.
#include "made_up_service.h"

// What XOnlineFriendsGetAcceptedGameInvite gives to a game, and what a game gives to XOnlineGameInviteAnswer. The library has these records only in
// friends_files.cpp and message_requests.cpp.
#pragma pack(push, 1)
struct s_accepted
{
	s_friend sender;
	word pad_56;
	qword user_id;
	dword unknown_60;
	int64 time;
	s_user_id users[k_most_users];
};

struct s_game_invite
{
	s_user_id sender;
	char name[k_name_size];
	dword title_id;
	qword session;
	qword invitation_data;
	dword unknown_30;
};
#pragma pack(pop)
CHECK_SIZE(s_accepted, 0x9c);
CHECK_SIZE(s_game_invite, 0x34);

static const dword k_services[] = { k_service_matches };
static const dword k_other_title = 0x11112222;         // the game that a friend plays
static const qword k_session = 0x1234567801020304LL, k_other_session = 0x99aabbccddeeff00LL;

static s_friend g_friends[k_most_friends];
static dword g_friend_count;
static s_message_task *g_message;

static void note_friends()
{
	g_friend_count = XOnlineFriendsGetLatest(0, k_most_friends, g_friends);
	note("friends: %u", g_friend_count);
	for (dword i = 0; i < g_friend_count; i++)
	{
		const s_friend *one = &g_friends[i];
		note("%x, %s, state %x, title %x, session %x %x", (dword)one->id, one->name, one->state, one->title_id, (dword)(one->session >> 32), (dword)one->session);
		if (one->presence_size != 0)
			note_bytes("its data", one->presence, one->presence_size);
	}
}

static s_friend *friend_with(dword id)
{
	for (dword i = 0; i < g_friend_count; i++)
		if (g_friends[i].id == id)
			return &g_friends[i];
	stop_with("there is no such friend", id);
	return 0;
}

// Runs the message that was begun to its end, beside the other tasks.
static void finish_message(const char *what, HRESULT started)
{
	finish(what, started, &g_message);
	close_request(&g_message);
}

static s_friends_task *g_service, *g_list;

void begin_friends(void (*news)())
{
	g_service = g_list = 0;
	note("XOnlineFriendsStartup: %x", XOnlineFriendsStartup(g_logon_event, &g_service));
	add_task("the friends service", g_service, 0);
	note("XOnlineFriendsEnumerate: %x", XOnlineFriendsEnumerate(0, g_logon_event, &g_list));
	add_task("the list", g_list, news);
}

void end_friends()
{
	note("XOnlineFriendsEnumerateFinish: %x", XOnlineFriendsEnumerateFinish(g_list));
	if (g_list != 0)
		play_until_end(g_list);
	close_request(&g_list);
	remove_task(g_service);
	close_request(&g_service);
}

static void start_friends(const dword *services = k_services, long service_count = 1)
{
	start_signed_in(services, service_count);
	begin_friends(note_friends);
	play(25);
}

static void sign_out_with_friends()
{
	end_friends();
	sign_out();
}

// friends: tells what the player does, and sees what friends do. Asks two others, by number and by name; says yes to one who has asked and no to
// another one; and lets a friend go.
void friends()
{
	start_friends();
	note("XOnlineNotificationSetState: %x", XOnlineNotificationSetState(0, k_friend_online | k_friend_joinable, k_session, 5, "ready"));
	play(200);
	finish_message("XOnlineFriendsRequestEx", XOnlineFriendsRequestEx(0, user(k_carla), 0, 0, &g_message));
	play(100);
	finish_message("XOnlineFriendsRequestByNameEx", XOnlineFriendsRequestByNameEx(0, "player two", 0, 0, &g_message));
	play(100);
	finish_message("XOnlineFriendsRequestByNameEx, nobody", XOnlineFriendsRequestByNameEx(0, "nobody", 0, 0, &g_message));
	play(100);
	s_user_id boris = user(k_boris), dora = user(k_dora), anna = user(k_anna);
	note("XOnlineFriendsAnswerRequest, yes: %x", XOnlineFriendsAnswerRequest(0, &boris, k_invite_yes));
	play(100);
	note("XOnlineFriendsAnswerRequest, no: %x", XOnlineFriendsAnswerRequest(0, &dora, k_invite_no));
	play(100);
	note("XOnlineFriendsRemove: %x", XOnlineFriendsRemove(0, &anna));
	play(100);
	note("XOnlineFriendsRemove, once more: %x", XOnlineFriendsRemove(0, &anna));
	sign_out_with_friends();
	stop_all();
}

static void note_accepted_invitation()
{
	s_accepted accepted;
	memset(&accepted, 0, sizeof(accepted));
	HRESULT result = XOnlineFriendsGetAcceptedGameInvite(&accepted);
	note("XOnlineFriendsGetAcceptedGameInvite: %x, from %x to %x, session %x %x", result, (dword)accepted.sender.id, (dword)accepted.user_id,
		(dword)(accepted.sender.session >> 32), (dword)accepted.sender.session);
	for (dword i = 0; i < k_most_users; i++)
		note("player %u of the console that had accepted: %x", i, (dword)*(const qword *)&accepted.users[i]);
}

// invitations: invites two friends to a session and sees their answers, takes that back, is invited by one, says no, is invited once more, and joins. The
// session is one of another game: that game then starts, and takes the invitation from the disk.
void invitations()
{
	start_friends();
	s_user_id both[2] = { user(k_anna), user(k_boris) };
	note("XOnlineNotificationSetState: %x", XOnlineNotificationSetState(0, k_friend_online | k_friend_joinable, k_session, 0, 0));
	play(50);
	finish_message("XOnlineGameInviteSend", XOnlineGameInviteSend(0, 2, both, k_session, 0, 0, 0, &g_message));
	play(100);
	note("XOnlineFriendsRevokeGameInvite: %x", XOnlineFriendsRevokeGameInvite(0, k_session, 1, friend_with(k_anna)));
	play(200);                    // the test lets a friend do something meanwhile, and invite the player
	note("XOnlineFriendsAnswerGameInvite: %x", XOnlineFriendsAnswerGameInvite(0, (s_friend_entry *)friend_with(k_boris), k_invite_no));
	play(200);
	note("XOnlineFriendsJoinGame: %x", XOnlineFriendsJoinGame(0, (s_friend_entry *)friend_with(k_boris)));
	play(100);
	sign_out_with_friends();
	stop_client();
	// the console starts the game of the friend, which finds the invitation on the disk
	EXECUTABLE->certificate->title_id = k_other_title;
	start_client();
	note_accepted_invitation();
	note_accepted_invitation();
	stop_all();
}

// answers_to_invitations: the friends are looked at a second time, as when a menu is closed and opened again. Then friends invite the player: Anna to another
// game, and the player says yes. Boris has gone when the player says yes, comes back to another session, and then the player ends the friendship in place of
// an answer. Last come answers that nobody has asked for.
void answers_to_invitations()
{
	static const dword k_both_services[] = { k_service_matches, k_service_messages };
	s_user_id anna = user(k_anna), boris = user(k_boris), carla = user(k_carla);
	start_friends(k_both_services, 2);
	note("XOnlineNotificationSetState: %x", XOnlineNotificationSetState(0, k_friend_online | k_friend_joinable, k_session, 0, 0));
	play(50);
	finish_message("XOnlineGameInviteSend", XOnlineGameInviteSend(0, 1, &anna, k_session, 0, 0, 0, &g_message));
	play(100);
	note("the menu is closed");
	end_friends();
	note("and opened again");
	begin_friends(note_friends);
	play(100);
	note_friends();
	s_friend_entry seen_first;                         // Boris as the player has seen this friend first. The game's record is the first part of this one
	memset(&seen_first, 0, sizeof(seen_first));
	*(s_friend *)&seen_first = *friend_with(k_boris);
	note("XOnlineFriendsAnswerGameInvite, yes to Anna: %x", XOnlineFriendsAnswerGameInvite(0, (s_friend_entry *)friend_with(k_anna), k_invite_yes));
	play(100);
	note("XOnlineFriendsAnswerGameInvite, too late: %x", XOnlineFriendsAnswerGameInvite(0, &seen_first, k_invite_yes));
	play(100);
	note("XOnlineFriendsAnswerGameInvite, to the session before: %x", XOnlineFriendsAnswerGameInvite(0, &seen_first, k_invite_yes));
	play(100);
	for (long i = 0; i < 2; i++)
	{
		note("XOnlineFriendsAnswerGameInvite, no friend anymore: %x", XOnlineFriendsAnswerGameInvite(0, &seen_first, k_invite_remove));
		play(100);
	}
	finish_message("XOnlineFriendsRequestEx", XOnlineFriendsRequestEx(0, carla, 0, 0, &g_message));
	play(100);
	note("XOnlineFriendsAnswerRequest, who has not asked: %x", XOnlineFriendsAnswerRequest(0, &anna, k_invite_yes));
	note("XOnlineFriendsAnswerRequest, whom the player has asked: %x", XOnlineFriendsAnswerRequest(0, &carla, k_invite_yes));
	note("XOnlineFriendsAnswerRequest, a stranger: %x", XOnlineFriendsAnswerRequest(0, &boris, k_invite_yes));
	sign_out_with_friends();
	stop_all();
}

// blocked_users: blocks a user and unblocks another one, and reads the list each time.
void blocked_users()
{
	static s_blocked blocked[k_most_blocked];
	start_friends();
	s_friends_task *keeper, *reader;
	note("XOnlineMutelistStartup: %x", XOnlineMutelistStartup(g_logon_event, &keeper));
	add_task("the list of the blocked", keeper, 0);
	play(50);
	for (long i = 0; i < 3; i++)
	{
		dword count = 0;
		if (i == 1)
			note("XOnlineMutelistAdd: %x", XOnlineMutelistAdd(0, user(k_anna)));
		if (i == 2)
			note("XOnlineMutelistRemove: %x", XOnlineMutelistRemove(0, user(k_carla)));
		play(100);
		HRESULT result = XOnlineMutelistGet(0, 0, g_logon_event, &reader, blocked, &count);
		note("XOnlineMutelistGet: %x", result);
		if (FAILED(result))
			continue;
		note("it ends: %x", play_until_end(reader));
		note("blocked: %u", count);
		for (dword j = 0; j < count; j++)
			note("blocked: %x", (dword)blocked[j].id);
		close_task(reader);
	}
	remove_task(keeper);
	close_task(keeper);
	sign_out_with_friends();
	stop_all();
}

static c_peer_list *g_watched;

// Notes who is watched, from the first number of the order to the second one.
static void note_watched()
{
	s_peer_data peers[3];
	for (dword order = 1; order <= 2; order++)
	{
		note("XOnlinePresenceGetLatest: %x", XOnlinePresenceGetLatest(g_watched, order, 3, peers));
		for (const s_peer_data *peer = peers; peer < peers + 3 && peer->id != 0; peer++)
		{
			note("in place %u: %x, state %x, title %x", order, (dword)peer->id, peer->state.value, peer->title_id);
			note_bytes("its session", &peer->session, sizeof(peer->session));
			if (peer->size != 0)
				note_bytes("its data", peer->data, peer->size);
		}
	}
}

// watched_players: watches three players of the last match, two of them in the same place of the order; then only one of these and another one.
void watched_players()
{
	start_signed_in(k_services, 1);
	s_user_id first[2] = { user(k_anna), user(k_boris) }, second[1] = { user(k_carla) };
	note("XOnlinePresenceInit: %x", XOnlinePresenceInit(0, g_logon_event, &g_watched));
	add_task("the list of the watched", g_watched, note_watched);
	note("XOnlinePresenceAdd: %x", XOnlinePresenceAdd(g_watched, 2, 2, first));
	note("XOnlinePresenceAdd: %x", XOnlinePresenceAdd(g_watched, 1, 1, second));
	note("XOnlinePresenceSubmit: %x", XOnlinePresenceSubmit(g_watched));
	play(200);
	note("XOnlinePresenceClear: %x", XOnlinePresenceClear(g_watched));
	note("XOnlinePresenceAdd: %x", XOnlinePresenceAdd(g_watched, 2, 1, first));
	note("XOnlinePresenceAdd: %x", XOnlinePresenceAdd(g_watched, 1, 1, second));
	note("XOnlinePresenceSubmit: %x", XOnlinePresenceSubmit(g_watched));
	play(200);
	note_watched();
	remove_task(g_watched);
	close_task(g_watched);
	stop_signed_in();
}

// Looks for a message of a type that waits, and notes how many there are. Returns 0 if there is none.
static const s_message_summary *message_of_type(byte type)
{
	static s_message_summary list[k_most_messages];
	dword count = 0;
	HRESULT result = XOnlineMessageEnumerate(0, list, &count);
	note("XOnlineMessageEnumerate: %x, messages: %u", result, count);
	for (dword i = 0; i < count; i++)
		if (list[i].type == type)
			return &list[i];
	return 0;
}

// Reads the session out of an invitation that has come as a message, and answers it.
static void answer_message(long answer)
{
	s_game_invite invite;
	const s_message_summary *message = message_of_type(k_message_game_invite);
	if (message == 0)
		return;
	memset(&invite, 0, sizeof(invite));
	invite.sender.id = message->sender;
	invite.title_id = message->title_id;
	strcpy(invite.name, message->name);
	if (SUCCEEDED(finish("XOnlineMessageDetails", XOnlineMessageDetails(0, message->number, 0, 0, 0, &g_message), &g_message)))
	{
		HRESULT result = XOnlineMessageDetailsGetResultsProperty(g_message, k_attribute_session, sizeof(invite.session), &invite.session, 0, 0);
		note("its session: %x, %x %x of title %x", result, (dword)(invite.session >> 32), (dword)invite.session, invite.title_id);
	}
	close_request(&g_message);
	finish_message("XOnlineGameInviteAnswer", XOnlineGameInviteAnswer(0, &invite, answer, 0, &g_message));
}

// invited_by_message: other players whom the game watches send messages: they want to be friends, and invite the player to another game. The player says
// no at first and then yes, invites one of them with a message of the game's own, and starts the other game, with the logon in the memory of the console.
void invited_by_message()
{
	static const dword k_all_services[] = { k_service_messages };
	s_user_id both[2] = { user(k_anna), user(k_boris) }, third[1] = { user(k_carla) };
	s_draft *draft;
	s_logon_record record;
	start_signed_in(k_all_services, 1);
	note("XOnlinePresenceInit: %x", XOnlinePresenceInit(0, g_logon_event, &g_watched));
	add_task("the list of the watched", g_watched, note_watched);
	note("XOnlinePresenceAdd: %x", XOnlinePresenceAdd(g_watched, 1, 2, both));
	note("XOnlinePresenceAdd: %x", XOnlinePresenceAdd(g_watched, 2, 1, third));
	note("XOnlinePresenceSubmit: %x", XOnlinePresenceSubmit(g_watched));
	play(200);
	note_watched();
	answer_message(k_invite_no);
	answer_message(k_invite_yes);
	play(100);
	note_watched();
	note("XOnlineMessageCreate: %x", XOnlineMessageCreate(k_message_game_invite, 1, 8, 0, 0, 0, &draft));
	finish_message("XOnlineGameInviteSend", XOnlineGameInviteSend(0, 2, both, k_other_session, 0, draft, 0, &g_message));
	note("XOnlineMessageDestroy: %x", XOnlineMessageDestroy(draft));
	note("XOnlineSaveLogonState: %x", XOnlineSaveLogonState(&record));
	note("its kind %x, version %u, %u bytes", record.kind, record.version, record.size);
	for (long i = 0; i < k_most_users; i++)
		note_bytes("a player of it", &record.users[i], sizeof(record.users[i]));
	note_bytes("its services", record.services, sizeof(record.services));
	remove_task(g_watched);
	close_task(g_watched);
	sign_out();
	note("XOnlineSaveLogonState, after the end: %x", XOnlineSaveLogonState(&record));
	stop_client();
	EXECUTABLE->certificate->title_id = k_other_title;
	start_client();
	note_accepted_invitation();
	stop_all();
}

static void delete_message_of_type(byte type)
{
	const s_message_summary *message = message_of_type(type);
	if (message != 0)
		note("XOnlineMessageDelete: %x", XOnlineMessageDelete(0, message->number, 0));
	play(50);
}

// messages_of_friends: a friend invites the player, and a watched player asks twice for a competition. The player deletes the messages one by one. With the
// message the mark goes that it has left at its sender, but only with the last one of its kind.
void messages_of_friends()
{
	static const dword k_both_services[] = { k_service_matches, k_service_messages };
	s_user_id anna[1] = { user(k_anna) };
	start_friends(k_both_services, 2);
	note("XOnlinePresenceInit: %x", XOnlinePresenceInit(0, g_logon_event, &g_watched));
	add_task("the list of the watched", g_watched, note_watched);
	note("XOnlinePresenceAdd: %x", XOnlinePresenceAdd(g_watched, 1, 1, anna));
	note("XOnlinePresenceSubmit: %x", XOnlinePresenceSubmit(g_watched));
	play(200);
	delete_message_of_type(k_message_game_invite);
	for (long i = 0; i < 2; i++)
	{
		delete_message_of_type(k_message_competition_request);
		note_watched();
	}
	remove_task(g_watched);
	close_task(g_watched);
	sign_out_with_friends();
	stop_all();
}
