// Online library: requests to other services that may carry a message: invitations to a game, friend requests, recruiting for a team, and
// the answers to invitations and recruiting, which carry none.
// Each does the work of a public function at the end of the file, and starts the same way: logon_check_user, a message of its own if one is needed
// and the title gives none, message_request_new, the fields of the request, message_task_send. If it cannot start, `*out` is 0, everything
// made so far is freed, and the error is returned; only k_online_not_started leaves `*out` alone.
// Else `*out` is the task. message_request_step is its run and gives the result, also an error that comes later; message_request_close
// closes it.
// The small functions of message_draft.cpp have to stay out of this file: the compiler must not see their bodies here.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

// replies of the server for teams
#define k_reply_team_recruit           0x45a
#define k_reply_answer_recruit         0x45b

// answers to a team that recruits; 1 is "yes"
#define k_answer_no                    0
#define k_answer_never                 2

// sizes of the requests without the attributes and what else follows
#define k_game_invite_head             0x3c
#define k_friend_request_head          0x46
#define k_recruit_head                 0x58
#define k_recruit_answer_size          0x39

#define k_by_name_time                 60000      // ms that a friend request by name waits for its result

#pragma pack(push, 4)
struct s_game_invite              // 0x34 bytes: an invitation as the title gives it
{
	qword id;                     // 0x0: who invites
	dword id_flags;               // 0x8: see s_user_id; not looked at
	char name[k_name_size];       // 0xc
	dword title_id;               // 0x1c
	qword session;                // 0x20
	qword invitation_data;        // 0x28: goes into s_friend.invitation_data
	dword unused_30;
};
CHECK_SIZE(s_game_invite, 0x34);

struct s_game_invite_request : s_message_head   // sends or answers an invitation
{
	qword user_id;                // 0x20
	union
	{
		qword context;            // 0x28: sending: of the message
		qword sender;             // answering: who has invited
	};
	union
	{
		struct { dword title_id; dword flags; };   // 0x30: sending; the flags of the message
		qword session;            // answering
	};
	union
	{
		word count;               // 0x38: sending: of the targets
		word answer;              // answering: k_invite_..
	};
	word draft_size;              // 0x3a: of the attributes of the message
	qword targets[1];             // 0x3c: sending: then the attributes
};
CHECK_SIZE(s_game_invite_request, 0x44);
#pragma pack(pop)

#pragma pack(push, 2)
struct s_friend_request : s_message_head   // a friend request
{
	qword user_id;                // 0x20
	qword target;                 // 0x28: 0 if the name counts
	dword flags;                  // 0x30: of the message
	word draft_size;              // 0x34: of its attributes
	char name[k_name_size];       // 0x36
	byte data[2];                 // 0x46: the attributes of the message
};
CHECK_SIZE(s_friend_request, 0x48);
#pragma pack(pop)

#pragma pack(push, 4)
struct s_recruit_request : s_message_head   // recruits a user for a team, or answers that
{
	qword user_id;                // 0x20
	dword title_id;               // 0x28
	qword team;                   // 0x2c
	union
	{
		struct
		{
			qword target;         // 0x34: 0 if the name counts
			char name[k_name_size];   // 0x3c
			dword privileges;
			dword flags;
			word properties_size; // 0x54
			word draft_size;      // 0x56
			byte data[4];         // 0x58: the attributes of the message, then the properties
		};
		struct
		{
			dword number;         // of the message that is answered
			byte answer;          // 0x38
		};
	};
};
CHECK_SIZE(s_recruit_request, 0x5c);
#pragma pack(pop)

// Finishes a friend request by name and signals the task event. Stores
// k_online_done on success. Translates the server errors for an existing friend and
// an unknown user to their public codes. A timeout or close can also end the wait.
// @retail 0x3a67ab
void c_client::friends_request_by_name_done(s_message_task *task, HRESULT result)
{
	s_request_info *info = message_task_get_info(task);
	dword user = message_task_get_user(task);
	if (SUCCEEDED(result))
		result = k_online_done;
	else if (result == k_e_user_exists)
		result = k_friends_known_already;
	else if (result == k_e_no_such_user)
		result = k_friends_no_such_user;
	info->time = 0;
	info->result = result;
	players[user].request_by_name = 0;
	SetEvent(task->event);
}

// Advances a request with or without an attached message and checks the reply. A
// friend request by name then waits for the friends service and runs the friends
// tasks. Only this second step checks the 60-second limit, measured from the
// start of the request. Returns 0 while waiting, k_online_done on success or an
// error from the request, server or friends tasks. A missing reply gives k_online_bad_reply.
// Only a request with an expected reply type checks the size and type. A timeout gives
// k_e_timeout. Later calls return the saved result. The friends service can replace an
// error while the player still points to the task. A timeout clears that pointer.
// @retail 0x3a680e
HRESULT c_client::message_request_step(s_message_task *task)
{
	s_request_info *info = message_task_get_info(task);
	HRESULT result = info->result;
	dword *reply_words;
	dword size;
	if (result == 0)                    // the files of the message, the request, its reply
	{
		result = message_task_step_carrier(task);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto store_result;
		result = message_task_get_reply(task, &reply_words, &size);
		if (FAILED(result))
			goto store_result;
		// is it the reply that was expected, and what does it say?
		if (info->expected_reply != 0)
		{
			if (size < k_message_head)
			{
				result = k_online_bad_reply;
				goto store_result;
			}
			if (*reply_words != info->expected_reply)
			{
				result = k_online_bad_reply;
				goto store_result;
			}
			switch (*reply_words)   // The reply kind tells which team operation supplied the result after the header.
			{
			case k_reply_team_recruit:         // apart from the next one only for the compiler
				if (size < k_message_head + sizeof(HRESULT))
				{
					result = k_online_bad_reply;
					goto store_result;
				}
				result = reply_words[k_reply_result_at];
				break;
			case k_reply_answer_recruit:
				if (size < k_message_head + sizeof(HRESULT))
				{
					result = k_online_bad_reply;
					goto store_result;
				}
				result = reply_words[k_reply_result_at];
				break;
			default:
				result = k_online_unexpected;
				goto store_result;
			}
		}
		if (FAILED(result))
			goto store_result;
		if (info->time == 0)
		{
			result = k_online_done;
			goto store_result;
		}
		info->result = k_online_done;   // the request has ended, now it waits for the friends service
		result = 0;
	}
	else if (SUCCEEDED(result) && info->time != 0)   // a friend request by name that still waits
	{
		if (friends_task != 0)   // Let both friends tasks process incoming news before checking the timeout.
		{
			result = task_continue(friends_task);
			if (FAILED(result))
				goto store_result;
		}
		dword user;
		user = message_task_get_user(task);
		if (players[user].task != 0)
		{
			result = task_continue(players[user].task);
			if (FAILED(result))
				goto store_result;
			if (result == k_online_news)
				players[user].flags |= k_player_friends_changed;
		}
		if (info->time != 0)
		{
			if (GetTickCount() - info->time > k_by_name_time)
			{
				result = k_e_timeout;
				friends_request_by_name_done(task, result);
			}
			else
				result = 0;
		}
		else
			result = info->result;
	}
	goto done;
store_result:       // A final reply or an error replaces the saved result.
	info->result = result;
done:               // A request still waiting for news leaves the saved result alone.
	return result;
}

// Ends any wait for a friend request by name, then frees the message task.
// @retail 0x3a6f70
void c_client::message_request_close(s_message_task *task)
{
	s_request_info *info = message_task_get_info(task);
	if (info->time != 0)
		friends_request_by_name_done(task, info->result);
	message_task_close_carrier(task);
}

// Makes a request to one of the services in g_online_message_services, with the head filled in and room for a reply. `server` is a place in
// that table (k_presence_server..), not the number of the service. The caller adds the rest. `expected_reply` 0: only the status of the answer
// counts. Returns E_OUTOFMEMORY without memory.
// @retail 0x3a7136
HRESULT c_client::message_request_new(long server, dword request, dword size, dword expected_reply, dword reply_size, long user,
	s_draft *draft, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body)
{
	HRESULT result = message_task_new_carrier(g_online_message_services[server].service, message_get_method(server, request),
		g_online_message_services[server].path, sizeof(s_request_info), size, reply_size, user, draft, &c_client::message_request_step,
		&c_client::message_request_close, event, task, (void **)info, (void **)body);
	if (SUCCEEDED(result))
	{
		(*body)->type = request;
		(*body)->size = size - k_message_head;
		(*body)->sequence = sequence++;
		network_poll_logon((*body)->online_id, 0);
		(*info)->result = 0;
		(*info)->expected_reply = expected_reply;
		(*info)->time = 0;
	}
	return result;
}

// The request has started: if the message is one that the library has made (`own_draft` is not 0), the task frees it from now on.
__forceinline void hand_over(c_client *client, s_message_task *task, s_draft *&own_draft)
{
	if (own_draft != 0)
	{
		client->messages_draft_hand_over(task);
		own_draft = 0;
	}
}

// Makes a message of the library's own if the title gives none. Leaves for `done` with the error if that fails.
#define MAKE_DRAFT_IF_NONE(type, context, flags) \
	if (draft == 0) \
	{ \
		result = messages_draft_new(type, 0, 0, context, flags, 0, &own_draft); \
		if (FAILED(result)) \
			goto done; \
		draft = own_draft; \
	}

// The end of a function that starts a request. When all went well both are 0 by now; else a step has failed, and this frees the message that
// the library has made, and the task. For the order of the two see game_invite_send.
#define FREE_WHAT_IS_LEFT \
	if (own_draft != 0) \
	{ \
		messages_draft_free(own_draft); \
		own_draft = 0; \
	} \
	if (task != 0) \
		message_request_close(task)

// Invites users to a session. The session becomes an attribute of the message if that has none with this id yet. As in the original an attribute
// with the id of the session is left as it is even if it has another type: the invitation then goes out without a session, and the library of
// the receiver takes its details for damaged. Returns k_online_wrong_size if there is no place left for it. With both friends tasks,
// friends with a version and no pending request are marked as invited. The public flags are unused. As in the original a message that
// the library itself has made is freed before the task that points to it if the request cannot be sent: message_request_close then reads and
// writes memory that is not its own anymore. The same happens in friends_request, friends_request_by_name, teams_recruit and
// teams_recruit_by_name.
// @retail 0x3a743d
HRESULT c_client::game_invite_send(long user, dword count, s_user_id *targets, qword session, dword, s_draft *draft, void *event, s_message_task **out)
{
	s_game_invite_request *body;
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	s_request_info *info;
	qword given_session;
	word length;
	*out = 0;
	result = logon_check_user("XOnlineGameInviteSend", user);
	if (SUCCEEDED(result))
	{
		// puts the session into the message as an attribute, unless there is one already
		if (draft != 0)
		{
			if (messages_draft_get(draft, k_attribute_session, sizeof(given_session), &given_session, 0, 0) != k_messages_no_attribute)
				goto check;
			if (messages_draft_free_places(draft) < 1)
			{
				result = k_online_wrong_size;
				goto done;
			}
		}
		else
		{
			result = messages_draft_new(k_message_game_invite, 1, sizeof(session), 0, 0, 0, &own_draft);
			if (FAILED(result))
				goto done;
			draft = own_draft;
		}
		result = messages_draft_set(draft, k_attribute_session, sizeof(session), &session, 0);
		if (FAILED(result))
			goto done;
check:              // A draft that already named the session skips straight to the checks.
		result = messages_check_nothing("XOnlineGameInviteSend", user, draft, count, targets);
		if (FAILED(result))
			goto done;
		// the request: its head, the receivers, the message
		length = messages_draft_size(draft);
		result = message_request_new(k_presence_server, k_presence_game_invite, length + count * sizeof(qword) + k_game_invite_head, 0,
			k_answer_room, user, draft, event, &task, &info, &body);
		if (FAILED(result))
			goto done;
		body->user_id = online_users[user].id;
		body->context = messages_draft_get_context(draft);
		body->title_id = title_id;
		body->flags = messages_draft_get_flags(draft);
		body->count = (word)count;
		body->draft_size = length;
		qword *ids = body->targets;
		dword i;
		for (i = 0; i < count; i++)
			*ids++ = targets[i].id;
		messages_draft_write(task, length, (byte *)ids);
		result = message_task_send(task);
		if (FAILED(result))
			goto done;
		hand_over(this, task, own_draft);
		players[user].last_session = session;
		// Mark the invited friends locally once the request is under way.
		if (friends_task != 0 && friends_task_exists(user))
		{
			for (i = 0; i < count; i++)
			{
				s_friend_entry *found = friends_find(players[user].friends, targets[i].id);
				if (found != 0 && found->version != k_friend_no_version && !found->request)
					friends_change_marks(players[user].friends, targets[i].id, k_friend_accepted | k_friend_refused, k_friend_sent_invite);
			}
			tell_friends_changed(this, user);
		}
		*out = task;
		task = 0;
	}
done:               // A failed start leaves any private draft and unfinished task here for cleanup.
	FREE_WHAT_IS_LEFT;
	return result;
}

// Answers a game invitation. Any answer other than k_invite_yes or k_invite_remove counts as no.
// An accepted invitation to another title is saved for the start of that title. If saving fails, nothing is sent.
// k_test_title also saves invitations to itself.
// With both the shared and the player's friends tasks, the library clears the invitation only if the friend's session still matches.
// After a yes, it also clears the marks for the user's own invitations and the answers to them.
// @retail 0x3a76ee
HRESULT c_client::game_invite_answer(long user, s_game_invite *invite, long answer, void *event, s_message_task **out)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_message_task *task = 0;
	*out = 0;
	result = logon_check_user("XOnlineGameInviteAnswer", user);
	if (FAILED(result))
		goto done;
	s_request_info *info;
	s_game_invite_request *body;
	// the message with the answer
	result = message_request_new(k_presence_server, k_presence_answer_invitation, k_request_invite_answer, 0, k_answer_room, user, 0, event,
		&task, &info, &body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->sender = invite->id;
	body->session = invite->session;
	if (answer == k_invite_remove)
		body->answer = k_invite_remove;
	else if (answer == k_invite_yes)
	{
		body->answer = k_invite_yes;
		if (invite->title_id != title_id || title_id == k_test_title)
		{
			s_friend entry;
			memset(&entry, 0, sizeof(entry));
			entry.id = invite->id;
			strncpy(entry.name, invite->name, sizeof(entry.name) - 1);
			entry.title_id = invite->title_id;
			entry.session = invite->session;
			entry.invitation_data = invite->invitation_data;
			result = friends_save_invitation(user, &entry);
			if (FAILED(result))
				goto done;
		}
	}
	else
		body->answer = k_invite_no;
	// send it, and bring the list of friends up to date
	result = message_task_send(task);
	if (FAILED(result))
		goto done;
	if (friends_task != 0 && friends_task_exists(user))
	{
		friends_clear_invitation(players[user].friends, invite->id, invite->session);
		if (answer == k_invite_yes)
			friends_forget_our_invitations(players[user].friends);
		tell_friends_changed(this, user);
	}
	*out = task;
	task = 0;
done:
	if (task != 0)
		message_request_close(task);
	return result;
}

// Asks another user to be a friend. Returns k_friends_not_started before friends_start, k_friends_own_name if `target` is the user who asks. If
// a friends task runs for the user also k_friends_list_full with 100 entries in the list, and k_friends_known_already for a friend or if a
// request is open.
// @retail 0x3a78cc
HRESULT c_client::friends_request(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out)
{
	s_friend_request *body;
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	word length;
	s_request_info *info;
	*out = 0;
	result = logon_check_user("XOnlineFriendsRequestEx", user);
	if (FAILED(result))
		goto done;
	// may this user be asked? As far as the list of friends tells it
	if (friends_task == 0)
	{
		result = k_friends_not_started;
		goto done;
	}
	if (target.id == online_users[user].id)
	{
		result = k_friends_own_name;
		goto done;
	}
	if (friends_task_exists(user))
	{
		if (players[user].friends->count >= k_most_friends)
		{
			result = k_friends_list_full;
			goto done;
		}
		s_friend_entry *found = friends_find(players[user].friends, target.id);
		if (found != 0 && found->version != k_friend_no_version)
		{
			result = k_friends_known_already;
			goto done;
		}
	}
	MAKE_DRAFT_IF_NONE(k_message_friend_request, 0, 0);
	result = messages_check_nothing("XOnlineFriendsRequestEx", user, draft, 1, &target);
	if (FAILED(result))
		goto done;
	// the request, with the attributes of the message at its end
	length = messages_draft_size(draft);
	result = message_request_new(k_presence_server, k_presence_ask_friend, length + k_friend_request_head, 0, k_answer_room, user, draft, event,
		&task, &info, (s_game_invite_request **)&body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->target = target.id;
	body->flags = messages_draft_get_flags(draft);
	body->draft_size = length;
	memset(body->name, 0, sizeof(body->name));
	messages_draft_write(task, length, body->data);
	result = message_task_send(task);
	if (FAILED(result))
		goto done;
	hand_over(this, task, own_draft);
	*out = task;
	task = 0;
done:
	FREE_WHAT_IS_LEFT;
	return result;
}

// Asks another user, given by name, to be a friend. The byte count including the zero must fit in k_name_size and exceed one
// when stored as a word, else E_INVALIDARG. Both friends tasks must run, else k_friends_not_started. Only one request at a time for each
// player (k_online_busy): its result comes with the news about friends, and the friends service finds the task that waits for it in
// `request_by_name` of the player.
// @retail 0x3a7aeb
HRESULT c_client::friends_request_by_name(long user, const char *name, s_draft *draft, void *event, s_message_task **out)
{
	HRESULT result;
	s_friend_request *body;
	if (this == 0)
		return k_online_not_started;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	s_request_info *info;
	word name_length;
	word length;
	*out = 0;
	result = logon_check_user("XOnlineFriendsRequestByNameEx", user);
	if (FAILED(result))
		goto done;
	if (players[user].request_by_name != 0)
	{
		result = k_online_busy;
		goto done;
	}
	name_length = strlen(name) + 1;
	if (name_length > 1 && name_length <= k_name_size)
	{
		if (friends_task != 0 && friends_task_exists(user))
		{
			// may this user be asked?
			if (_stricmp(name, online_users[user].name) == 0)
			{
				result = k_friends_own_name;
				goto done;
			}
			if (players[user].friends->count >= k_most_friends)
			{
				result = k_friends_list_full;
				goto done;
			}
			s_friend_entry *found = friends_find_by_name(players[user].friends, name);
			if (found != 0 && found->version != k_friend_no_version)
			{
				result = k_friends_known_already;
				goto done;
			}
			MAKE_DRAFT_IF_NONE(k_message_friend_request, 0, 0);
			result = messages_check_nothing("XOnlineFriendsRequestByNameEx", user, draft, 0, 0);
			if (FAILED(result))
				goto done;
			// the request, as in friends_request, but with the name in place of the number
			length = messages_draft_size(draft);
			result = message_request_new(k_presence_server, k_presence_ask_friend, length + k_friend_request_head, 0, k_answer_room, user,
				draft, event, &task, &info, (s_game_invite_request **)&body);
			if (FAILED(result))
				goto done;
			body->user_id = online_users[user].id;
			body->target = 0;
			body->flags = messages_draft_get_flags(draft);
			body->draft_size = length;
			memcpy(body->name, name, name_length);
			memset(body->name + name_length, 0, k_name_size - name_length);
			messages_draft_write(task, length, body->data);

			// Start the clock and register the task so the friends service can deliver the result.
			// message_request_step checks the time only after the request succeeds. If sending fails, message_request_close ends the wait.
			info->time = GetTickCount();
			if (info->time == 0)
				info->time++;                   // 0 would mean that it does not wait
			players[user].request_by_name = task;
			result = message_task_send(task);
			if (FAILED(result))
				goto done;
			hand_over(this, task, own_draft);
			*out = task;
			task = 0;
		}
		else
			result = k_friends_not_started;
	}
	else
		result = E_INVALIDARG;
done:               // A failed request leaves the task or its private draft here for cleanup.
	FREE_WHAT_IS_LEFT;
	return result;
}

// Asks a user to join a team: the work of teams_recruit, with a `target`, and of teams_recruit_by_name, where that is 0 and `name` counts.
// `function` is the name of the public one.
__forceinline HRESULT c_client::teams_recruit_start(const char *function, long user, s_user_id team, const s_user_id *target, const char *name,
	s_member_properties *properties, s_draft *&draft, void *event, s_message_task **out)
{
	s_recruit_request *body;
	HRESULT result;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	word length;
	dword total;
	s_request_info *info;
	*out = 0;
	result = logon_check_user(function, user);
	if (FAILED(result))
		goto done;
	MAKE_DRAFT_IF_NONE(k_message_team_recruit, team.id, k_message_about_team);
	result = messages_check_nothing(function, user, draft, target != 0 ? 1 : 0, target);
	if (FAILED(result))
		goto done;
	// the request; after its head are the attributes of the message, then the properties
	length = messages_draft_size(draft);
	total = properties->length + length + k_recruit_head;
	result = message_request_new(k_teams_server, k_team_recruit, total, k_reply_team_recruit, k_answer_room, user, draft, event, &task, &info,
		(s_game_invite_request **)&body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	if (target != 0)
	{
		body->target = target->id;
		memset(body->name, 0, sizeof(body->name));
	}
	else
	{
		body->target = 0;
		strncpy(body->name, name, sizeof(body->name));
	}
	body->privileges = properties->privileges;
	body->flags = messages_draft_get_flags(draft);
	body->properties_size = properties->length;
	body->draft_size = length;
	{
		byte *data = body->data;
		messages_draft_write(task, length, data);
		memcpy(data + length, properties->data, properties->length);
	}
	result = message_task_send(task);
	if (FAILED(result))
		goto done;
	hand_over(this, task, own_draft);
	*out = task;
	task = 0;
done:
	FREE_WHAT_IS_LEFT;
	return result;
}

// Asks a user to join a team, with the properties that the new member would have there. The task ends with k_online_done or, if the server
// refuses, with its error.
// @retail 0x3a7da3
HRESULT c_client::teams_recruit(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	if (this == 0)
		return k_online_not_started;
	return teams_recruit_start("XOnlineTeamMemberRecruit", user, team, &target, 0, properties, draft, event, out);
}

// Asks a user, given by name, to join a team. Otherwise like teams_recruit. Only the first 16 bytes of the name go out.
// @retail 0x3a7fa5
HRESULT c_client::teams_recruit_by_name(long user, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft,
	void *event, s_message_task **out)
{
	if (this == 0)
		return k_online_not_started;
	return teams_recruit_start("XOnlineTeamMemberRecruitByName", user, team, 0, name, properties, draft, event, out);
}

// Answers a team that recruits; its message must be in the user's list, else k_teams_not_recruited. After "no" or "never" what is known about
// the user's teams counts as out of date. As in the original the known teams of a user stay valid after a "yes", though that adds a team:
// requests that name the teams of the user can leave the new one out.
// @retail 0x3a81ad
HRESULT c_client::teams_answer_recruit(long user, s_user_id team, long answer, void *event, s_message_task **out)
{
	s_recruit_request *body;
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_message_task *task = 0;
	s_message *messages;
	dword count;
	s_request_info *info;
	dword i;
	*out = 0;
	result = logon_check_user("XOnlineTeamMemberAnswerRecruit", user);
	if (FAILED(result))
		goto done;
	// the message of that team in the list of the user
	messages_get_list(user, &messages, &count);
	for (i = 0; i < count; i++)
		if (messages[i].type == k_message_team_recruit && messages[i].context == team.id)
			break;
	if (i >= count)
	{
		result = k_teams_not_recruited;
		goto done;
	}
	result = message_request_new(k_teams_server, k_team_answer, k_recruit_answer_size, k_reply_answer_recruit, k_answer_room, user, 0, event,
		&task, &info, (s_game_invite_request **)&body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->number = messages[i].number;
	body->answer = (byte)answer;
	result = message_task_send(task);
	if (FAILED(result))
		goto done;
	if (answer == k_answer_no || answer == k_answer_never)
		teams_forget_info(user);
	*out = task;
	task = 0;
done:
	if (task != 0)
		message_request_close(task);
	return result;
}

// Invites players to a game session, adding its ID to the message if that attribute is missing.
// @retail 0x3a8321
extern "C" HRESULT __stdcall XOnlineGameInviteSend(long user, dword count, s_user_id *users, qword session, dword flags, s_draft *draft,
	void *event, s_message_task **out)
{
	return g_online_client->game_invite_send(user, count, users, session, flags, draft, event, out);
}

// Answers an invitation and saves an acceptance for a different title before sending the reply.
// @retail 0x3a834e
extern "C" HRESULT __stdcall XOnlineGameInviteAnswer(long user, s_game_invite *invite, long answer, void *event, s_message_task **out)
{
	return g_online_client->game_invite_answer(user, invite, answer, event, out);
}

// Asks a user to be a friend, with a message if the title gives one (public entry).
// @retail 0x3a835d
extern "C" HRESULT __stdcall XOnlineFriendsRequestEx(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out)
{
	return g_online_client->friends_request(user, target, draft, event, out);
}

// Asks a user, given by name, to be a friend, with a message if the title gives one (public entry).
// @retail 0x3a838a
extern "C" HRESULT __stdcall XOnlineFriendsRequestByNameEx(long user, const char *name, s_draft *draft, void *event, s_message_task **out)
{
	return g_online_client->friends_request_by_name(user, name, draft, event, out);
}

// Invites a player to a team with proposed member properties and an optional message.
// @retail 0x3a8399
extern "C" HRESULT __stdcall XOnlineTeamMemberRecruit(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft,
	void *event, s_message_task **out)
{
	return g_online_client->teams_recruit(user, team, target, properties, draft, event, out);
}

// Invites a player to a team using only the first 16 bytes of the supplied name.
// @retail 0x3a83d4
extern "C" HRESULT __stdcall XOnlineTeamMemberRecruitByName(long user, s_user_id team, const char *name, s_member_properties *properties,
	s_draft *draft,
	void *event, s_message_task **out)
{
	return g_online_client->teams_recruit_by_name(user, team, name, properties, draft, event, out);
}

// Answers a team invitation or returns k_teams_not_recruited if the message is missing from the user's list.
// @retail 0x3a8407
extern "C" HRESULT __stdcall XOnlineTeamMemberAnswerRecruit(long user, s_user_id team, long answer, void *event, s_message_task **out)
{
	return g_online_client->teams_answer_recruit(user, team, answer, event, out);
}
