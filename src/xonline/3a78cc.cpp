// Online library: friend requests by id and by name, recruiting for a team and the answer to it (each sends a request that
// may carry a message), the public entries of these, the times of messages, and the check of an attribute of a message.
// @flags /O1 /Oi
#include "xl.h"

#define ONLINE_NOT_STARTED           0x80150005 // there is no client
#define ONLINE_BUSY                  0x80150009 // a request has not ended yet
#define FRIENDS_LIST_FULL            0x80152002 // 100 friends
#define FRIENDS_KNOWN_ALREADY        0x80152007 // a friend already, or a request is open
#define FRIENDS_OWN_NAME             0x8015200a // a request to oneself
#define FRIENDS_NOT_STARTED          0x8015200c // the lists of friends are not in use
#define TEAMS_NOT_RECRUITED          0x8015210b // there is no recruiting message of this team
#define E_INVALIDARG                 0x80070057

// requests to the servers for presence and teams, and replies
#define SERVICE_PRESENCE             0          // places in the table of services
#define SERVICE_TEAMS                2
#define REQUEST_FRIEND               0x416
#define REQUEST_RECRUIT              0x40f
#define REQUEST_ANSWER_RECRUIT       0x410
#define REPLY_TEAM_RECRUIT           0x45a
#define REPLY_ANSWER_RECRUIT         0x45b
#define ANSWER_NO                    0          // to a team that recruits
#define ANSWER_NEVER                 2
#define MOST_FRIENDS                 100
#define FRIEND_BEING_REMOVED         -1         // a version

#define MESSAGE_FRIEND_REQUEST       2          // types of messages
#define MESSAGE_TEAM_RECRUIT         4
#define MESSAGE_ABOUT_TEAM           0x40       // flag: the context is a team
#define MESSAGE_OF_LISTED_TITLE      0x100      // flag of a summary: from another title that the title has named
#define ATTRIBUTE_PUBLIC             0x80       // an id with a fixed meaning, not one of the title
#define ATTRIBUTE_COMMON             0x40       // an id that is the same in all types of messages

#define SECOND                       10000000   // times of the kernel count 100 ns
#define MINUTE                       600000000
#define SECONDS_TO_2003              0x2f422c080 // from 1601, where the time of the kernel begins

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
	char *strncpy(char *, const char *, unsigned int);
	int __cdecl _stricmp(const char *, const char *);
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;
	char name[0x64];              // 0xc
};

struct s_message                  // 0x34 bytes: a message in the list of a user
{
	qword sender;                 // 0x0
	qword context;                // 0x8: the team that recruits
	dword unknown_10;
	dword number;
	byte unknown_18[0x24 - 0x18];
	byte type;                    // 0x24
	byte unknown_25[0x34 - 0x25];
};

struct s_draft;
struct s_game_invite;
struct c_peer_list;
struct s_message_task;
// expected_reply: 0, only the result counts; time: of a friend request by name, when it was sent, else 0
struct s_request_info { HRESULT result; dword expected_reply; dword time; };

#pragma pack(push, 2)
struct s_friend_request           // a friend request
{
	byte unknown_00[0x20];
	qword user_id;                // 0x20
	qword target;                 // 0x28: 0 if the name counts
	dword flags;
	word draft_size;              // 0x34
	char name[0x10];              // 0x36
	byte data[2];                 // 0x46: the attributes of the message
};
#pragma pack(pop)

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

struct s_member_properties { dword privileges; word size; byte data[2]; };

// version: -1 while the friend is being removed
struct s_friend { qword id; byte unknown_08[0x70 - 8]; long version; };
struct s_friend_list { byte unknown_00[0xc]; word count; };

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0x2c];
	s_friend_list *friends;       // 0x2c
	byte unknown_30[0x40 - 0x30];
	s_message_task *request_by_name; // 0x40
	dword unknown_44;
};

struct c_title                    // which title the teams belong to
{
	dword value;

	dword get(dword title_id)
	{
		if (value == 0)
			value = title_id;
		return value;
	}
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *online_users;         // 0xd0
	byte unknown_d4[0x13a8 - 0xd4];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	dword unknown_14cc;
	void *friends_task;           // 0x14d0
	byte unknown_14d4[0x1854 - 0x14d4];
	c_title team_title;           // 0x1854

	HRESULT function_3a78cc(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out);
	HRESULT function_3a7aeb(long user, const char *name, s_draft *draft, void *event, s_message_task **out);
	HRESULT function_3a7da3(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out);
	HRESULT function_3a7fa5(long user, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out);
	HRESULT function_3a81ad(long user, s_user_id team, long answer, void *event, s_message_task **out);

	HRESULT function_3a5e69(const char *name, long user);
	void function_3a6f70(s_message_task *task);
	HRESULT function_3a7136(long service, dword request, dword size, dword expected_reply, dword reply_size, long user, s_draft *draft, void *event, s_message_task **task, s_request_info **info, void *body);
	HRESULT function_3a71e3(long user, void *event, c_peer_list **out);
	HRESULT function_3a743d(long user, dword count, s_user_id *users, qword session, dword, s_draft *draft, void *event, s_message_task **out);
	HRESULT function_3a76ee(long user, s_game_invite *invite, long answer, void *event, s_message_task **out);
	HRESULT function_3a88e3(byte kind, word entries, word capacity, qword id, dword flags, word, s_draft **out);
	HRESULT function_3a89dd(s_draft *draft);
	void function_3a8ea5(long user, s_message **messages, dword *count);
	void function_3a9033(s_message_task *task);
	dword function_3a9044(s_draft *draft);
	void function_3a906b(s_message_task *task, dword length, void *out);
	HRESULT function_3a90cb(s_message_task *task);
	dword function_3a9208(void *draft);
	HRESULT function_3a987c(const char *name, long user, s_draft *draft, dword count, const s_user_id *users);
	void function_3ae996(long user);
	long function_3b53cb(long user);
	s_friend *function_3b5465(s_friend_list *list, qword id);
	s_friend *function_3b54a1(s_friend_list *list, const char *name);
};

extern c_client *data_48480c;
static int64 data_465478 = 180000000000;   // five hours in units of 100 ns

void __stdcall function_3303f3(qword *);
dword __stdcall function_3314b0();

HRESULT c_client::function_3a78cc(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out)
{
	s_friend_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	dword length;
	s_request_info *info;
	*out = 0;
	result = function_3a5e69("XOnlineFriendsRequestEx", user);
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
	if (function_3b53cb(user))
	{
		if (states[user].friends->count >= MOST_FRIENDS)
		{
			result = FRIENDS_LIST_FULL;
			goto done;
		}
		s_friend *found = function_3b5465(states[user].friends, target.id);
		if (found != 0 && found->version != FRIEND_BEING_REMOVED)
		{
			result = FRIENDS_KNOWN_ALREADY;
			goto done;
		}
	}
	if (draft == 0)
	{
		result = function_3a88e3(MESSAGE_FRIEND_REQUEST, 0, 0, 0, 0, 0, &own_draft);
		if (FAILED(result))
			goto done;
		draft = own_draft;
	}
	result = function_3a987c("XOnlineFriendsRequestEx", user, draft, 1, &target);
	if (FAILED(result))
		goto done;
	length = function_3a9044(draft);
	result = function_3a7136(SERVICE_PRESENCE, REQUEST_FRIEND, (word)length + 0x46, 0, 0x100, user, draft, event, &task, &info, &body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->target = target.id;
	body->flags = function_3a9208(draft);
	body->draft_size = (word)length;
	memset(body->name, 0, sizeof(body->name));
	function_3a906b(task, (word)length, body->data);
	result = function_3a90cb(task);
	if (FAILED(result))
		goto done;
	if (own_draft != 0)
	{
		function_3a9033(task);
		own_draft = 0;
	}
	*out = task;
	task = 0;
done:
	if (own_draft != 0)
	{
		function_3a89dd(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		function_3a6f70(task);
	return result;
}

HRESULT c_client::function_3a7aeb(long user, const char *name, s_draft *draft, void *event, s_message_task **out)
{
	HRESULT result;
	s_friend_request *body;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	s_request_info *info;
	word name_length;
	dword length;
	*out = 0;
	result = function_3a5e69("XOnlineFriendsRequestByNameEx", user);
	if (FAILED(result))
		goto done;
	if (states[user].request_by_name != 0)
	{
		result = ONLINE_BUSY;
		goto done;
	}
	name_length = strlen(name) + 1;
	if (name_length > 1 && name_length <= 16)
	{
		if (friends_task != 0 && function_3b53cb(user))
		{
			if (_stricmp(name, online_users[user].name) == 0)
			{
				result = FRIENDS_OWN_NAME;
				goto done;
			}
			if (states[user].friends->count >= MOST_FRIENDS)
			{
				result = FRIENDS_LIST_FULL;
				goto done;
			}
			s_friend *found = function_3b54a1(states[user].friends, name);
			if (found != 0 && found->version != FRIEND_BEING_REMOVED)
			{
				result = FRIENDS_KNOWN_ALREADY;
				goto done;
			}
			if (draft == 0)
			{
				result = function_3a88e3(MESSAGE_FRIEND_REQUEST, 0, 0, 0, 0, 0, &own_draft);
				if (FAILED(result))
					goto done;
				draft = own_draft;
			}
			result = function_3a987c("XOnlineFriendsRequestByNameEx", user, draft, 0, 0);
			if (FAILED(result))
				goto done;
			length = function_3a9044(draft);
			result = function_3a7136(SERVICE_PRESENCE, REQUEST_FRIEND, (word)length + 0x46, 0, 0x100, user, draft, event, &task, &info, &body);
			if (FAILED(result))
				goto done;
			body->user_id = online_users[user].id;
			body->target = 0;
			body->flags = function_3a9208(draft);
			body->draft_size = (word)length;
			memcpy(body->name, name, name_length);
			memset(body->name + name_length, 0, 16 - name_length);
			function_3a906b(task, (word)length, body->data);
			info->time = function_3314b0();
			if (info->time == 0)
				info->time++;
			states[user].request_by_name = task;
			result = function_3a90cb(task);
			if (FAILED(result))
				goto done;
			if (own_draft != 0)
			{
				function_3a9033(task);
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
		function_3a89dd(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		function_3a6f70(task);
	return result;
}

HRESULT c_client::function_3a7da3(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	s_recruit_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	dword length, total;
	s_request_info *info;
	*out = 0;
	result = function_3a5e69("XOnlineTeamMemberRecruit", user);
	if (FAILED(result))
		goto done;
	if (draft == 0)
	{
		result = function_3a88e3(MESSAGE_TEAM_RECRUIT, 0, 0, team.id, MESSAGE_ABOUT_TEAM, 0, &own_draft);
		if (FAILED(result))
			goto done;
		draft = own_draft;
	}
	result = function_3a987c("XOnlineTeamMemberRecruit", user, draft, 1, &target);
	if (FAILED(result))
		goto done;
	length = function_3a9044(draft);
	total = properties->size + (word)length + 0x58;
	result = function_3a7136(SERVICE_TEAMS, REQUEST_RECRUIT, total, REPLY_TEAM_RECRUIT, 0x100, user, draft, event, &task, &info, &body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->target = target.id;
	memset(body->name, 0, sizeof(body->name));
	body->privileges = properties->privileges;
	body->flags = function_3a9208(draft);
	body->properties_size = properties->size;
	body->draft_size = (word)length;
	{
		byte *data = body->data;
		function_3a906b(task, (word)length, data);
		memcpy(data + (word)length, properties->data, properties->size);
	}
	result = function_3a90cb(task);
	if (FAILED(result))
		goto done;
	if (own_draft != 0)
	{
		function_3a9033(task);
		own_draft = 0;
	}
	*out = task;
	task = 0;
done:
	if (own_draft != 0)
	{
		function_3a89dd(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		function_3a6f70(task);
	return result;
}

HRESULT c_client::function_3a7fa5(long user, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	s_recruit_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	dword length, total;
	s_request_info *info;
	*out = 0;
	result = function_3a5e69("XOnlineTeamMemberRecruitByName", user);
	if (FAILED(result))
		goto done;
	if (draft == 0)
	{
		result = function_3a88e3(MESSAGE_TEAM_RECRUIT, 0, 0, team.id, MESSAGE_ABOUT_TEAM, 0, &own_draft);
		if (FAILED(result))
			goto done;
		draft = own_draft;
	}
	result = function_3a987c("XOnlineTeamMemberRecruitByName", user, draft, 0, 0);
	if (FAILED(result))
		goto done;
	length = function_3a9044(draft);
	total = properties->size + (word)length + 0x58;
	result = function_3a7136(SERVICE_TEAMS, REQUEST_RECRUIT, total, REPLY_TEAM_RECRUIT, 0x100, user, draft, event, &task, &info, &body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->target = 0;
	strncpy(body->name, name, 16);
	body->privileges = properties->privileges;
	body->flags = function_3a9208(draft);
	body->properties_size = properties->size;
	body->draft_size = (word)length;
	{
		byte *data = body->data;
		function_3a906b(task, (word)length, data);
		memcpy(data + (word)length, properties->data, properties->size);
	}
	result = function_3a90cb(task);
	if (FAILED(result))
		goto done;
	if (own_draft != 0)
	{
		function_3a9033(task);
		own_draft = 0;
	}
	*out = task;
	task = 0;
done:
	if (own_draft != 0)
	{
		function_3a89dd(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		function_3a6f70(task);
	return result;
}

HRESULT c_client::function_3a81ad(long user, s_user_id team, long answer, void *event, s_message_task **out)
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
	result = function_3a5e69("XOnlineTeamMemberAnswerRecruit", user);
	if (FAILED(result))
		goto done;
	function_3a8ea5(user, &messages, &count);
	for (i = 0; i < count; i++)
		if (messages[i].type == MESSAGE_TEAM_RECRUIT && messages[i].context == team.id)
			break;
	if (i >= count)
	{
		result = TEAMS_NOT_RECRUITED;
		goto done;
	}
	result = function_3a7136(SERVICE_TEAMS, REQUEST_ANSWER_RECRUIT, 0x39, REPLY_ANSWER_RECRUIT, 0x100, user, 0, event, &task, &info, &body);
	if (FAILED(result))
		goto done;
	body->user_id = online_users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->number = messages[i].number;
	body->answer = (byte)answer;
	result = function_3a90cb(task);
	if (FAILED(result))
		goto done;
	if (answer == ANSWER_NO || answer == ANSWER_NEVER)
		function_3ae996(user);
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3a6f70(task);
	return result;
}

HRESULT __stdcall function_3a8316(long user, void *event, c_peer_list **out)
{
	return data_48480c->function_3a71e3(user, event, out);
}

HRESULT __stdcall function_3a8321(long user, dword count, s_user_id *users, qword session, dword flags, s_draft *draft, void *event, s_message_task **out)
{
	return data_48480c->function_3a743d(user, count, users, session, flags, draft, event, out);
}

HRESULT __stdcall function_3a834e(long user, s_game_invite *invite, long answer, void *event, s_message_task **out)
{
	return data_48480c->function_3a76ee(user, invite, answer, event, out);
}

HRESULT __stdcall function_3a835d(long user, s_user_id target, s_draft *draft, void *event, s_message_task **out)
{
	return data_48480c->function_3a78cc(user, target, draft, event, out);
}

HRESULT __stdcall function_3a838a(long user, const char *name, s_draft *draft, void *event, s_message_task **out)
{
	return data_48480c->function_3a7aeb(user, name, draft, event, out);
}

HRESULT __stdcall function_3a8399(long user, s_user_id team, s_user_id target, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	return data_48480c->function_3a7da3(user, team, target, properties, draft, event, out);
}

HRESULT __stdcall function_3a83d4(long user, s_user_id team, const char *name, s_member_properties *properties, s_draft *draft, void *event, s_message_task **out)
{
	return data_48480c->function_3a7fa5(user, team, name, properties, draft, event, out);
}

HRESULT __stdcall function_3a8407(long user, s_user_id team, long answer, void *event, s_message_task **out)
{
	return data_48480c->function_3a81ad(user, team, answer, event, out);
}

qword __stdcall function_3a8434(dword seconds)
{
	return ((qword)seconds + SECONDS_TO_2003) * SECOND;
}

struct s_server_message           // 0x34 bytes: a message as the server sends it, the whole of s_message
{
	qword sender;                 // 0x0
	qword context;                // 0x8: the team or the competition the message is about
	dword time;                   // 0x10: when it was sent, in seconds since 2003
	dword number;
	dword flags;                  // 0x18
	dword title_id;
	word minutes;                 // 0x20: how long it is kept
	word size;                    // of the attributes
	byte type;                    // 0x24
	char name[0x10];              // 0x25
};

struct s_message_summary          // 0x40 bytes, as the game reads it
{
	qword sender;                 // 0x0
	dword field_8;
	byte type;                    // 0xc
	qword context;                // 0x10: the team or the competition the message is about
	qword time;                   // 0x18: when it was sent, as a time of the kernel
	dword number;
	dword flags;                  // 0x24
	dword title_id;
	word minutes;                 // 0x2c
	word size;                    // of the attributes
	char name[0x10];              // 0x30
};

void __stdcall function_3a8453(const s_server_message *message, s_message_summary *summary, long listed)
{
	memset(summary, 0, sizeof(*summary));
	summary->sender = message->sender;
	summary->type = message->type;
	summary->context = message->context;
	summary->time = function_3a8434(message->time);
	summary->number = message->number;
	summary->flags = message->flags;
	if (listed)
		summary->flags |= MESSAGE_OF_LISTED_TITLE;
	summary->title_id = message->title_id;
	summary->minutes = message->minutes;
	summary->size = message->size;
	strncpy(summary->name, message->name, 15);
}

void __stdcall function_3a84d8(word minutes, int64 *expiry)
{
	function_3303f3((qword *)expiry);
	if (minutes == 0)
		minutes = 43200;             // 30 days
	*expiry += (int64)minutes * MINUTE;
	*expiry += data_465478;
}

long __stdcall function_3a851f(const s_server_message *message, const int64 *now)
{
	int64 start = function_3a8434(message->time);
	int64 over = *now - (int64)message->minutes * MINUTE - start;
	return over > 0 ? 1 : 0;
}

#pragma pack(push, 2)
struct s_attribute_keys { word count; word *keys; };     // a key: the id in the low byte, the type in the high byte
#pragma pack(pop)
extern s_attribute_keys data_465448[8];

long __stdcall function_3a8574(byte kind, word key)
{
	if (!(key & ATTRIBUTE_PUBLIC))
		return 1;
	if (key & ATTRIBUTE_COMMON)
		kind = 0;
	else if (kind >= 8)
		return 1;
	word count = data_465448[kind].count;
	word *keys = data_465448[kind].keys;
	for (word i = 0; i < count; i++)
		if ((byte)key == (byte)keys[i] && key != keys[i])
			return 0;
	return 1;
}
#pragma pack(pop)
