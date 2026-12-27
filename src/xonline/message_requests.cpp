// Online library: requests to other services that may carry a message: invitations to a game, friend requests, recruiting for a team.
// Each is behind a public function at the end of the file, and goes the same way: logon_check_user, a message of its own if the title
// gives none, message_request_new, the fields of the request, message_task_send. The task that comes back runs message_request_step and
// is closed by message_request_close. If a step fails, `*out` is 0, everything made so far is freed, and the error is returned.
// The small functions of message_draft.cpp have to stay out of this file: the callers here do not know their bodies.
// @flags /O1 /Oi
#include "xonline_lib.h"

// replies of the server for teams
#define REPLY_TEAM_RECRUIT           0x45a
#define REPLY_ANSWER_RECRUIT         0x45b

// answers to a team that recruits
#define ANSWER_NO                    0
#define ANSWER_NEVER                 2

// sizes of the requests without the attributes and what else follows
#define GAME_INVITE_HEAD             0x3c
#define FRIEND_REQUEST_HEAD          0x46
#define RECRUIT_HEAD                 0x58
#define RECRUIT_ANSWER_SIZE          0x39

#define BY_NAME_TIME                 60000      // ms that a friend request by name waits for its result

#pragma pack(push, 4)
struct s_game_invite              // 0x34 bytes: an invitation as the title gives it
{
	qword id;                     // 0x0
	dword field_8;
	char name[0x10];              // 0xc
	dword title_id;               // 0x1c
	qword session;                // 0x20
	qword field_28;               // 0x28
	dword field_30;
};

struct s_game_invite_request      // sends or answers an invitation
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
	qword target;                 // 0x28: sending: the context of the message; answering: the sender
	union { qword session; struct { dword title_id; dword flags; }; };
	word count;                   // 0x38: of the targets; answering: the answer
	word draft_size;              // 0x3a
	qword targets[1];             // 0x3c: then the attributes of the message
};
#pragma pack(pop)

#pragma pack(push, 2)
struct s_friend_request           // a friend request
{
	byte unknown_00[0x20];
	qword user_id;                // 0x20
	qword target;                 // 0x28: 0 if the name counts
	dword flags;                  // 0x30: of the message
	word draft_size;              // 0x34: of its attributes
	char name[0x10];              // 0x36
	byte data[2];                 // 0x46: the attributes of the message
};
#pragma pack(pop)

#pragma pack(push, 4)
struct s_recruit_request          // recruits a user for a team, or answers that
{
	byte unknown_00[0x20];
	qword user_id;                // 0x20
	dword title_id;               // 0x28
	qword team;                   // 0x2c
	union
	{
		struct
		{
			qword target;         // 0x34: 0 if the name counts
			char name[0x10];      // 0x3c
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
#pragma pack(pop)

// Ends the waiting of a friend request by name with the result that the friends service has got. The errors "exists" and "no such
// user" of the server get their public codes.
// @retail 0x3a67ab
void c_client::friends_request_by_name_done(s_message_task *task, HRESULT result)
{
	s_request_info *info = message_task_get_info(task);
	dword user = message_task_get_user(task);
	if (SUCCEEDED(result))
		result = ONLINE_DONE;
	else if (result == E_USER_EXISTS)
		result = FRIENDS_KNOWN_ALREADY;
	else if (result == E_NO_SUCH_USER)
		result = FRIENDS_NO_SUCH_USER;
	info->time = 0;
	info->result = result;
	players[user].request_by_name = 0;
	function_2d61cb(task->event);
}

// Continues a request that carries a message and checks the reply. A friend request by name then waits up to 60 s until the
// friends service knows the result, and lets the friends tasks run meanwhile. 0 while it works, then the same result at each call:
// ONLINE_DONE, ONLINE_BAD_REPLY if the reply is another one than expected, E_TIMEOUT after the 60 s, or the error of the request, of
// the server or of a friends task.
// @retail 0x3a680e
HRESULT c_client::message_request_step(s_message_task *task)
{
	s_request_info *info = message_task_get_info(task);
	HRESULT result = info->result;
	dword *data;
	dword size;
	if (result == 0)
	{
		result = message_task_step_carrier(task);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto failed;
		result = message_task_get_reply(task, &data, &size);
		if (FAILED(result))
			goto failed;
		if (info->expected_reply != 0)
		{
			if (size < MESSAGE_HEAD)
			{
				result = ONLINE_BAD_REPLY;
				goto failed;
			}
			if (*data != info->expected_reply)
			{
				result = ONLINE_BAD_REPLY;
				goto failed;
			}
			switch (*data)
			{
			case REPLY_TEAM_RECRUIT:
				if (size < MESSAGE_HEAD + sizeof(HRESULT))
				{
					result = ONLINE_BAD_REPLY;
					goto failed;
				}
				result = data[REPLY_RESULT_AT];
				break;
			case REPLY_ANSWER_RECRUIT:
				if (size < MESSAGE_HEAD + sizeof(HRESULT))
				{
					result = ONLINE_BAD_REPLY;
					goto failed;
				}
				result = data[REPLY_RESULT_AT];
				break;
			default:
				result = ONLINE_UNEXPECTED;
				goto failed;
			}
		}
		if (FAILED(result))
			goto failed;
		if (info->time == 0)
		{
			result = ONLINE_DONE;
			goto failed;   // not an error: this only stores the result
		}
		info->result = ONLINE_DONE;   // the request is through, now it waits for the friends service
		result = 0;
	}
	else if (SUCCEEDED(result) && info->time != 0)
	{
		if (friends_task != 0)
		{
			result = task_continue(friends_task);
			if (FAILED(result))
				goto failed;
		}
		dword user = message_task_get_user(task);
		if (players[user].task != 0)
		{
			result = task_continue(players[user].task);
			if (FAILED(result))
			{
failed:
				info->result = result;
				goto done;
			}
			if (result == ONLINE_NEWS)
				players[user].flags |= PLAYER_FRIENDS_CHANGED;
		}
		if (info->time != 0)
		{
			if (function_3314b0() - info->time > BY_NAME_TIME)
			{
				result = E_TIMEOUT;
				friends_request_by_name_done(task, result);
			}
			else
				result = 0;
		}
		else
			result = info->result;
	}
done:
	return result;
}

// Frees a request that carries a message; the waiting of a friend request by name ends first.
// @retail 0x3a6f70
void c_client::message_request_close(s_message_task *task)
{
	s_request_info *info = message_task_get_info(task);
	if (info->time != 0)
		friends_request_by_name_done(task, info->result);
	message_task_close_carrier(task);
}

// Makes a request to one of the services in g_online_message_services (PRESENCE_SERVER..), with the head filled in and room for a
// reply. The caller adds the rest. `expected_reply` 0: only the status of the answer counts. E_OUTOFMEMORY without memory.
// @retail 0x3a7136
HRESULT c_client::message_request_new(long service, dword request, dword size, dword expected_reply, dword reply_size, long user, s_draft *draft, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body)
{
	HRESULT result = message_task_new_carrier(g_online_message_services[service].service, message_get_method(service, request), g_online_message_services[service].path, sizeof(s_request_info), size, reply_size, user, draft, &c_client::message_request_step, &c_client::message_request_close, event, task, (void **)info, (void **)body);
	if (SUCCEEDED(result))
	{
		(*body)->type = request;
		(*body)->size = size - MESSAGE_HEAD;
		(*body)->sequence = sequence++;
		network_poll_logon((*body)->address, 0);
		(*info)->result = 0;
		(*info)->expected_reply = expected_reply;
		(*info)->time = 0;
	}
	return result;
}

// Invites users to a session. The session becomes an attribute of the message if the caller has not set it; ONLINE_WRONG_SIZE if
// there is no place left for it. If a friends task runs for the user, those of the receivers who are friends are marked as invited.
// The flags of the public function are not used.
// @retail 0x3a743d
HRESULT c_client::game_invite_send(long user, dword count, s_user_id *targets, qword session, dword, s_draft *draft, void *event, s_message_task **out)
{
	s_game_invite_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	s_request_info *info;
	qword given_session;
	word length;
	*out = 0;
	result = logon_check_user("XOnlineGameInviteSend", user);
	if (SUCCEEDED(result))
	{
		if (draft != 0)
		{
			if (messages_draft_get(draft, ATTRIBUTE_SESSION, 8, &given_session, 0, 0) != MESSAGES_NO_ATTRIBUTE)
				goto check;
			if (messages_draft_free_places(draft) < 1)
			{
				result = ONLINE_WRONG_SIZE;
				goto done;
			}
		}
		else
		{
			result = messages_draft_new(MESSAGE_GAME_INVITE, 1, 8, 0, 0, 0, &own_draft);
			if (FAILED(result))
				goto done;
			draft = own_draft;
		}
		result = messages_draft_set(draft, ATTRIBUTE_SESSION, 8, &session, 0);
		if (FAILED(result))
			goto done;
check:
		result = messages_check_nothing("XOnlineGameInviteSend", user, draft, count, targets);
		if (FAILED(result))
			goto done;
		length = messages_draft_size(draft);
		result = message_request_new(PRESENCE_SERVER, PRESENCE_GAME_INVITE, length + count * 8 + GAME_INVITE_HEAD, 0, ANSWER_ROOM, user, draft, event, &task, &info, &body);
		if (FAILED(result))
			goto done;
		body->user_id = online_users[user].id;
		body->target = messages_draft_get_context(draft);
		body->title_id = title_id;
		body->flags = message_task_get_user((s_message_task *)draft);   // reads draft->flags, see there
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
		if (own_draft != 0)
		{
			messages_draft_hand_over(task);
			own_draft = 0;
		}
		players[user].last_session = session;
		if (friends_task != 0 && friends_task_exists(user))
		{
			for (i = 0; i < count; i++)
			{
				s_friend_entry *found = friends_find(players[user].friends, targets[i].id);
				if (found != 0 && found->version != FRIEND_NO_VERSION && !found->request)
					friends_change_marks(players[user].friends, targets[i].id, FRIEND_ACCEPTED | FRIEND_REFUSED, FRIEND_SENT_INVITE);
			}
			players[user].flags |= PLAYER_FRIENDS_CHANGED;
			function_2d61cb(players[user].task->event);
		}
		*out = task;
		task = 0;
	}
done:
	if (own_draft != 0)
	{
		messages_draft_free(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		message_request_close(task);
	return result;
}

// Answers an invitation (INVITE_..; what is neither yes nor remove is a no). An invitation to another title that is accepted is saved
// for the start of that title; if that fails nothing is sent. The invitation is over in the list of friends then, and after a yes the
// user's own invitations are, too.
// @retail 0x3a76ee
HRESULT c_client::game_invite_answer(long user, s_game_invite *invite, long answer, void *event, s_message_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	*out = 0;
	result = logon_check_user("XOnlineGameInviteAnswer", user);
	if (FAILED(result))
		goto done;
	s_request_info *info;
	s_game_invite_request *body;
	result = message_request_new(PRESENCE_SERVER, PRESENCE_ANSWER_INVITATION, REQUEST_INVITE_ANSWER, 0, ANSWER_ROOM, user, 0, event, &task, &info, &body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->target = invite->id;
	body->session = invite->session;
	if (answer == INVITE_REMOVE)
		body->count = INVITE_REMOVE;
	else if (answer == INVITE_YES)
	{
		body->count = INVITE_YES;
		if (invite->title_id != title_id || title_id == TEST_TITLE)
		{
			s_friend entry;
			memset(&entry, 0, sizeof(entry));
			entry.id = invite->id;
			strncpy(entry.name, invite->name, 15);
			entry.title_id = invite->title_id;
			entry.session = invite->session;
			entry.field_20 = invite->field_28;
			result = friends_save_invitation(user, &entry);
			if (FAILED(result))
				goto done;
		}
	}
	else
		body->count = INVITE_NO;
	result = message_task_send(task);
	if (FAILED(result))
		goto done;
	if (friends_task != 0 && friends_task_exists(user))
	{
		friends_clear_invitation(players[user].friends, invite->id, invite->session);
		if (answer == INVITE_YES)
			friends_forget_our_invitations(players[user].friends);
		players[user].flags |= PLAYER_FRIENDS_CHANGED;
		function_2d61cb(players[user].task->event);
	}
	*out = task;
	task = 0;
done:
	if (task != 0)
		message_request_close(task);
	return result;
}

// Asks a user to be a friend. FRIENDS_NOT_STARTED before friends_start, FRIENDS_OWN_NAME if it is the user himself. If a friends task
// runs for the user also FRIENDS_LIST_FULL with 100 friends, and FRIENDS_KNOWN_ALREADY for a friend or if a request is open.
// @retail 0x3a78cc
HRESULT c_client::friends_request(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out)
{
	s_friend_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	word length;
	s_request_info *info;
	*out = 0;
	result = logon_check_user("XOnlineFriendsRequestEx", user);
	if (FAILED(result))
		goto done;
	if (friends_task == 0)
	{
		result = FRIENDS_NOT_STARTED;
		goto done;
	}
	if (target.id == online_users[user].id)
	{
		result = FRIENDS_OWN_NAME;
		goto done;
	}
	if (friends_task_exists(user))
	{
		if (players[user].friends->count >= MOST_FRIENDS)
		{
			result = FRIENDS_LIST_FULL;
			goto done;
		}
		s_friend_entry *found = friends_find(players[user].friends, target.id);
		if (found != 0 && found->version != FRIEND_NO_VERSION)
		{
			result = FRIENDS_KNOWN_ALREADY;
			goto done;
		}
	}
	if (draft == 0)
	{
		result = messages_draft_new(MESSAGE_FRIEND_REQUEST, 0, 0, 0, 0, 0, &own_draft);
		if (FAILED(result))
			goto done;
		draft = own_draft;
	}
	result = messages_check_nothing("XOnlineFriendsRequestEx", user, draft, 1, &target);
	if (FAILED(result))
		goto done;
	length = messages_draft_size(draft);
	result = message_request_new(PRESENCE_SERVER, PRESENCE_ASK_FRIEND, length + FRIEND_REQUEST_HEAD, 0, ANSWER_ROOM, user, draft, event, &task, &info, (s_game_invite_request **)&body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->target = target.id;
	body->flags = message_task_get_user((s_message_task *)draft);   // reads draft->flags, see there
	body->draft_size = length;
	memset(body->name, 0, sizeof(body->name));
	messages_draft_write(task, length, body->data);
	result = message_task_send(task);
	if (FAILED(result))
		goto done;
	if (own_draft != 0)
	{
		messages_draft_hand_over(task);
		own_draft = 0;
	}
	*out = task;
	task = 0;
done:
	if (own_draft != 0)
	{
		messages_draft_free(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		message_request_close(task);
	return result;
}

// The same with the name of the user, up to 15 characters (else E_INVALIDARG). Here a friends task has to run for the player. Only one
// at a time for each player (ONLINE_BUSY), because the result comes with the news about friends, see message_request_step.
// @retail 0x3a7aeb
HRESULT c_client::friends_request_by_name(long user, const char *name, s_draft *draft, void *event, s_message_task **out)
{
	HRESULT result;
	s_friend_request *body;
	if (this == 0)
		return ONLINE_NOT_STARTED;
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
		result = ONLINE_BUSY;
		goto done;
	}
	name_length = strlen(name) + 1;
	if (name_length > 1 && name_length <= NAME_SIZE)
	{
		if (friends_task != 0 && friends_task_exists(user))
		{
			if (_stricmp(name, online_users[user].name) == 0)
			{
				result = FRIENDS_OWN_NAME;
				goto done;
			}
			if (players[user].friends->count >= MOST_FRIENDS)
			{
				result = FRIENDS_LIST_FULL;
				goto done;
			}
			s_friend_entry *found = friends_find_by_name(players[user].friends, name);
			if (found != 0 && found->version != FRIEND_NO_VERSION)
			{
				result = FRIENDS_KNOWN_ALREADY;
				goto done;
			}
			if (draft == 0)
			{
				result = messages_draft_new(MESSAGE_FRIEND_REQUEST, 0, 0, 0, 0, 0, &own_draft);
				if (FAILED(result))
					goto done;
				draft = own_draft;
			}
			result = messages_check_nothing("XOnlineFriendsRequestByNameEx", user, draft, 0, 0);
			if (FAILED(result))
				goto done;
			length = messages_draft_size(draft);
			result = message_request_new(PRESENCE_SERVER, PRESENCE_ASK_FRIEND, length + FRIEND_REQUEST_HEAD, 0, ANSWER_ROOM, user, draft, event, &task, &info, (s_game_invite_request **)&body);
			if (FAILED(result))
				goto done;
			body->user_id = online_users[user].id;
			body->target = 0;
			body->flags = message_task_get_user((s_message_task *)draft);   // reads draft->flags, see there
			body->draft_size = length;
			memcpy(body->name, name, name_length);
			memset(body->name + name_length, 0, NAME_SIZE - name_length);
			messages_draft_write(task, length, body->data);
			info->time = function_3314b0();
			if (info->time == 0)
				info->time++;                   // 0 would mean that it does not wait
			players[user].request_by_name = task;
			result = message_task_send(task);
			if (FAILED(result))
				goto done;
			if (own_draft != 0)
			{
				messages_draft_hand_over(task);
				own_draft = 0;
			}
			*out = task;
			task = 0;
		}
		else
			result = FRIENDS_NOT_STARTED;
	}
	else
		result = E_INVALIDARG;
done:
	if (own_draft != 0)
	{
		messages_draft_free(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		message_request_close(task);
	return result;
}

// Asks a user to join a team, with the properties that he would have there. What the server says is the result of the task.
// @retail 0x3a7da3
HRESULT c_client::teams_recruit(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	s_recruit_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	word length;
	dword total;
	s_request_info *info;
	*out = 0;
	result = logon_check_user("XOnlineTeamMemberRecruit", user);
	if (FAILED(result))
		goto done;
	if (draft == 0)
	{
		result = messages_draft_new(MESSAGE_TEAM_RECRUIT, 0, 0, team.id, MESSAGE_ABOUT_TEAM, 0, &own_draft);
		if (FAILED(result))
			goto done;
		draft = own_draft;
	}
	result = messages_check_nothing("XOnlineTeamMemberRecruit", user, draft, 1, &target);
	if (FAILED(result))
		goto done;
	length = messages_draft_size(draft);
	total = properties->length + length + RECRUIT_HEAD;
	result = message_request_new(TEAMS_SERVER, TEAM_RECRUIT, total, REPLY_TEAM_RECRUIT, ANSWER_ROOM, user, draft, event, &task, &info, (s_game_invite_request **)&body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->target = target.id;
	memset(body->name, 0, sizeof(body->name));
	body->privileges = properties->privileges;
	body->flags = message_task_get_user((s_message_task *)draft);   // reads draft->flags, see there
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
	if (own_draft != 0)
	{
		messages_draft_hand_over(task);
		own_draft = 0;
	}
	*out = task;
	task = 0;
done:
	if (own_draft != 0)
	{
		messages_draft_free(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		message_request_close(task);
	return result;
}

// The same with the name of the user; only its first 16 characters go out.
// @retail 0x3a7fa5
HRESULT c_client::teams_recruit_by_name(long user, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	s_recruit_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	word length;
	dword total;
	s_request_info *info;
	*out = 0;
	result = logon_check_user("XOnlineTeamMemberRecruitByName", user);
	if (FAILED(result))
		goto done;
	if (draft == 0)
	{
		result = messages_draft_new(MESSAGE_TEAM_RECRUIT, 0, 0, team.id, MESSAGE_ABOUT_TEAM, 0, &own_draft);
		if (FAILED(result))
			goto done;
		draft = own_draft;
	}
	result = messages_check_nothing("XOnlineTeamMemberRecruitByName", user, draft, 0, 0);
	if (FAILED(result))
		goto done;
	length = messages_draft_size(draft);
	total = properties->length + length + RECRUIT_HEAD;
	result = message_request_new(TEAMS_SERVER, TEAM_RECRUIT, total, REPLY_TEAM_RECRUIT, ANSWER_ROOM, user, draft, event, &task, &info, (s_game_invite_request **)&body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->target = 0;
	strncpy(body->name, name, sizeof(body->name));
	body->privileges = properties->privileges;
	body->flags = message_task_get_user((s_message_task *)draft);   // reads draft->flags, see there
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
	if (own_draft != 0)
	{
		messages_draft_hand_over(task);
		own_draft = 0;
	}
	*out = task;
	task = 0;
done:
	if (own_draft != 0)
	{
		messages_draft_free(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		message_request_close(task);
	return result;
}

// Answers a team that recruits; there must be a message from it, else TEAMS_NOT_RECRUITED. After "no" or "never" what is known about
// the user's teams counts as out of date.
// @retail 0x3a81ad
HRESULT c_client::teams_answer_recruit(long user, s_user_id team, long answer, void *event, s_message_task **out)
{
	s_recruit_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_message *messages;
	dword count;
	s_request_info *info;
	dword i;
	*out = 0;
	result = logon_check_user("XOnlineTeamMemberAnswerRecruit", user);
	if (FAILED(result))
		goto done;
	messages_get_list(user, &messages, &count);
	for (i = 0; i < count; i++)
		if (messages[i].type == MESSAGE_TEAM_RECRUIT && messages[i].context == team.id)
			break;
	if (i >= count)
	{
		result = TEAMS_NOT_RECRUITED;
		goto done;
	}
	result = message_request_new(TEAMS_SERVER, TEAM_ANSWER, RECRUIT_ANSWER_SIZE, REPLY_ANSWER_RECRUIT, ANSWER_ROOM, user, 0, event, &task, &info, (s_game_invite_request **)&body);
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
	if (answer == ANSWER_NO || answer == ANSWER_NEVER)
		teams_forget_info(user);
	*out = task;
	task = 0;
done:
	if (task != 0)
		message_request_close(task);
	return result;
}

// @retail 0x3a8321
HRESULT __stdcall XOnlineGameInviteSend(long user, dword count, s_user_id *users, qword session, dword flags, s_draft *draft, void *event, s_message_task **out)
{
	return g_online_client->game_invite_send(user, count, users, session, flags, draft, event, out);
}

// @retail 0x3a834e
HRESULT __stdcall XOnlineGameInviteAnswer(long user, s_game_invite *invite, long answer, void *event, s_message_task **out)
{
	return g_online_client->game_invite_answer(user, invite, answer, event, out);
}

// @retail 0x3a835d
HRESULT __stdcall XOnlineFriendsRequestEx(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out)
{
	return g_online_client->friends_request(user, target, draft, event, out);
}

// @retail 0x3a838a
HRESULT __stdcall XOnlineFriendsRequestByNameEx(long user, const char *name, s_draft *draft, void *event, s_message_task **out)
{
	return g_online_client->friends_request_by_name(user, name, draft, event, out);
}

// @retail 0x3a8399
HRESULT __stdcall XOnlineTeamMemberRecruit(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	return g_online_client->teams_recruit(user, team, target, properties, draft, event, out);
}

// @retail 0x3a83d4
HRESULT __stdcall XOnlineTeamMemberRecruitByName(long user, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	return g_online_client->teams_recruit_by_name(user, team, name, properties, draft, event, out);
}

// @retail 0x3a8407
HRESULT __stdcall XOnlineTeamMemberAnswerRecruit(long user, s_user_id team, long answer, void *event, s_message_task **out)
{
	return g_online_client->teams_answer_recruit(user, team, answer, event, out);
}
