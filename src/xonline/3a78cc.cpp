// Online library: friend requests by id and by name, team recruiting and its answer (each builds and queues a request
// message), the exported forwarders of these, session records and their times, and the check of a query attribute id.
// @flags /O1 /Oi
#include "xl.h"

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

struct s_message                  // 0x34 bytes: a message between users
{
	qword id;                     // 0x0
	qword team;                   // 0x8
	dword unknown_10;
	dword field_14;
	byte unknown_18[0x24 - 0x18];
	byte type;                    // 0x24
	byte unknown_25[0x34 - 0x25];
};

struct s_context;
struct s_invite;
struct c_peer_list;
struct s_pending;
struct s_pending_info { HRESULT result; dword expected; dword time; };

#pragma pack(push, 2)
struct s_friend_body              // a friend request
{
	byte unknown_00[0x20];
	qword id;                     // 0x20
	qword target;                 // 0x28
	dword field_30;
	word length;                  // 0x34
	char name[0x10];              // 0x36
	byte data[2];                 // 0x46
};
#pragma pack(pop)

struct s_team_body                // recruiting for a team
{
	byte unknown_00[0x20];
	qword id;                     // 0x20
	dword title_id;               // 0x28
	qword team;                   // 0x2c
	union
	{
		struct
		{
			qword target;         // 0x34
			char name[0x10];      // 0x3c
			dword field_4c;
			dword field_50;
			word blob_length;     // 0x54
			word length;          // 0x56
			byte data[4];         // 0x58
		};
		struct
		{
			dword field_34;
			byte answer;          // 0x38
		};
	};
};

struct s_blob { dword field_0; word length; byte data[2]; };

struct s_friend { qword id; byte unknown_08[0x70 - 8]; long state; };
struct s_friend_list { byte unknown_00[0xc]; word count; };

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0x2c];
	s_friend_list *friends;       // 0x2c
	byte unknown_30[0x40 - 0x30];
	s_pending *pending;           // 0x40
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
	s_user *users;                // 0xd0
	byte unknown_d4[0x13a8 - 0xd4];
	s_user_state states[4];       // 0x13a8
	dword sequence;               // 0x14c8
	dword unknown_14cc;
	void *friends;                // 0x14d0
	byte unknown_14d4[0x1854 - 0x14d4];
	c_title team_title;           // 0x1854

	HRESULT function_3a78cc(long user, s_user_id target, s_context *context, void *event, s_pending **out);
	HRESULT function_3a7aeb(long user, const char *name, s_context *context, void *event, s_pending **out);
	HRESULT function_3a7da3(long user, s_user_id team, s_user_id target, s_blob *blob, s_context *context, void *event, s_pending **out);
	HRESULT function_3a7fa5(long user, s_user_id team, const char *name, s_blob *blob, s_context *context, void *event, s_pending **out);
	HRESULT function_3a81ad(long user, s_user_id team, long answer, void *event, s_pending **out);

	HRESULT function_3a5e69(const char *name, long user);
	void function_3a6f70(s_pending *pending);
	HRESULT function_3a7136(long type, dword message, dword size, dword expected, dword, long user, s_context *context, void *event, s_pending **pending, s_pending_info **info, void *body);
	HRESULT function_3a71e3(long user, void *event, c_peer_list **out);
	HRESULT function_3a743d(long user, dword count, s_user_id *users, qword session, dword, s_context *context, void *event, s_pending **out);
	HRESULT function_3a76ee(long user, s_invite *invite, long answer, void *event, s_pending **out);
	HRESULT function_3a88e3(byte kind, word entries, word capacity, qword id, dword flags, word, s_context **out);
	HRESULT function_3a89dd(s_context *context);
	void function_3a8ea5(long user, s_message **messages, dword *count);
	void function_3a9033(s_pending *pending);
	dword function_3a9044(s_context *context);
	void function_3a906b(s_pending *pending, dword length, void *out);
	HRESULT function_3a90cb(s_pending *pending);
	dword function_3a9208(void *context);
	HRESULT function_3a987c(const char *name, long user, s_context *context, dword count, const s_user_id *users);
	void function_3ae996(long user);
	long function_3b53cb(long user);
	s_friend *function_3b5465(s_friend_list *list, qword id);
	s_friend *function_3b54a1(s_friend_list *list, const char *name);
};

extern c_client *data_48480c;
static int64 data_465478 = 180000000000;   // five hours

void __stdcall function_3303f3(qword *);
dword __stdcall function_3314b0();

HRESULT c_client::function_3a78cc(long user, s_user_id target, s_context *context, void *event, s_pending **out)
{
	s_friend_body *body;
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_pending *pending = 0;
	s_context *created = 0;
	dword length;
	s_pending_info *info;
	*out = 0;
	result = function_3a5e69("XOnlineFriendsRequestEx", user);
	if (FAILED(result))
		goto done;
	if (friends == 0)
	{
		result = 0x8015200c;
		goto done;
	}
	if (target.id == users[user].id)
	{
		result = 0x8015200a;
		goto done;
	}
	if (function_3b53cb(user))
	{
		if (states[user].friends->count >= 100)
		{
			result = 0x80152002;
			goto done;
		}
		s_friend *found = function_3b5465(states[user].friends, target.id);
		if (found != 0 && found->state != -1)
		{
			result = 0x80152007;
			goto done;
		}
	}
	if (context == 0)
	{
		result = function_3a88e3(2, 0, 0, 0, 0, 0, &created);
		if (FAILED(result))
			goto done;
		context = created;
	}
	result = function_3a987c("XOnlineFriendsRequestEx", user, context, 1, &target);
	if (FAILED(result))
		goto done;
	length = function_3a9044(context);
	result = function_3a7136(0, 0x416, (word)length + 0x46, 0, 0x100, user, context, event, &pending, &info, &body);
	if (FAILED(result))
		goto done;
	body->id = users[user].id;
	body->target = target.id;
	body->field_30 = function_3a9208(context);
	body->length = (word)length;
	memset(body->name, 0, sizeof(body->name));
	function_3a906b(pending, (word)length, body->data);
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (created != 0)
	{
		function_3a9033(pending);
		created = 0;
	}
	*out = pending;
	pending = 0;
done:
	if (created != 0)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending != 0)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a7aeb(long user, const char *name, s_context *context, void *event, s_pending **out)
{
	HRESULT result;
	s_friend_body *body;
	if (this == 0)
		return 0x80150005;
	s_pending *pending = 0;
	s_context *created = 0;
	s_pending_info *info;
	word name_length;
	dword length;
	*out = 0;
	result = function_3a5e69("XOnlineFriendsRequestByNameEx", user);
	if (FAILED(result))
		goto done;
	if (states[user].pending != 0)
	{
		result = 0x80150009;
		goto done;
	}
	name_length = strlen(name) + 1;
	if (name_length > 1 && name_length <= 16)
	{
		if (friends != 0 && function_3b53cb(user))
		{
			if (_stricmp(name, users[user].name) == 0)
			{
				result = 0x8015200a;
				goto done;
			}
			if (states[user].friends->count >= 100)
			{
				result = 0x80152002;
				goto done;
			}
			s_friend *found = function_3b54a1(states[user].friends, name);
			if (found != 0 && found->state != -1)
			{
				result = 0x80152007;
				goto done;
			}
			if (context == 0)
			{
				result = function_3a88e3(2, 0, 0, 0, 0, 0, &created);
				if (FAILED(result))
					goto done;
				context = created;
			}
			result = function_3a987c("XOnlineFriendsRequestByNameEx", user, context, 0, 0);
			if (FAILED(result))
				goto done;
			length = function_3a9044(context);
			result = function_3a7136(0, 0x416, (word)length + 0x46, 0, 0x100, user, context, event, &pending, &info, &body);
			if (FAILED(result))
				goto done;
			body->id = users[user].id;
			body->target = 0;
			body->field_30 = function_3a9208(context);
			body->length = (word)length;
			memcpy(body->name, name, name_length);
			memset(body->name + name_length, 0, 16 - name_length);
			function_3a906b(pending, (word)length, body->data);
			info->time = function_3314b0();
			if (info->time == 0)
				info->time++;
			states[user].pending = pending;
			result = function_3a90cb(pending);
			if (FAILED(result))
				goto done;
			if (created != 0)
			{
				function_3a9033(pending);
				created = 0;
			}
			*out = pending;
			pending = 0;
		}
		else
			result = 0x8015200c;
	}
	else
		result = 0x80070057;
done:
	if (created != 0)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending != 0)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a7da3(long user, s_user_id team, s_user_id target, s_blob *blob, s_context *context, void *event, s_pending **out)
{
	s_team_body *body;
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_pending *pending = 0;
	s_context *created = 0;
	dword length, total;
	s_pending_info *info;
	*out = 0;
	result = function_3a5e69("XOnlineTeamMemberRecruit", user);
	if (FAILED(result))
		goto done;
	if (context == 0)
	{
		result = function_3a88e3(4, 0, 0, team.id, 0x40, 0, &created);
		if (FAILED(result))
			goto done;
		context = created;
	}
	result = function_3a987c("XOnlineTeamMemberRecruit", user, context, 1, &target);
	if (FAILED(result))
		goto done;
	length = function_3a9044(context);
	total = blob->length + (word)length + 0x58;
	result = function_3a7136(2, 0x40f, total, 0x45a, 0x100, user, context, event, &pending, &info, &body);
	if (FAILED(result))
		goto done;
	body->id = users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->target = target.id;
	memset(body->name, 0, sizeof(body->name));
	body->field_4c = blob->field_0;
	body->field_50 = function_3a9208(context);
	body->blob_length = blob->length;
	body->length = (word)length;
	{
		byte *data = body->data;
		function_3a906b(pending, (word)length, data);
		memcpy(data + (word)length, blob->data, blob->length);
	}
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (created != 0)
	{
		function_3a9033(pending);
		created = 0;
	}
	*out = pending;
	pending = 0;
done:
	if (created != 0)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending != 0)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a7fa5(long user, s_user_id team, const char *name, s_blob *blob, s_context *context, void *event, s_pending **out)
{
	s_team_body *body;
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_pending *pending = 0;
	s_context *created = 0;
	dword length, total;
	s_pending_info *info;
	*out = 0;
	result = function_3a5e69("XOnlineTeamMemberRecruitByName", user);
	if (FAILED(result))
		goto done;
	if (context == 0)
	{
		result = function_3a88e3(4, 0, 0, team.id, 0x40, 0, &created);
		if (FAILED(result))
			goto done;
		context = created;
	}
	result = function_3a987c("XOnlineTeamMemberRecruitByName", user, context, 0, 0);
	if (FAILED(result))
		goto done;
	length = function_3a9044(context);
	total = blob->length + (word)length + 0x58;
	result = function_3a7136(2, 0x40f, total, 0x45a, 0x100, user, context, event, &pending, &info, &body);
	if (FAILED(result))
		goto done;
	body->id = users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->target = 0;
	strncpy(body->name, name, 16);
	body->field_4c = blob->field_0;
	body->field_50 = function_3a9208(context);
	body->blob_length = blob->length;
	body->length = (word)length;
	{
		byte *data = body->data;
		function_3a906b(pending, (word)length, data);
		memcpy(data + (word)length, blob->data, blob->length);
	}
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (created != 0)
	{
		function_3a9033(pending);
		created = 0;
	}
	*out = pending;
	pending = 0;
done:
	if (created != 0)
	{
		function_3a89dd(created);
		created = 0;
	}
	if (pending != 0)
		function_3a6f70(pending);
	return result;
}

HRESULT c_client::function_3a81ad(long user, s_user_id team, long answer, void *event, s_pending **out)
{
	s_team_body *body;
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	s_pending *pending = 0;
	s_message *messages;
	dword count;
	s_pending_info *info;
	dword i;
	*out = 0;
	result = function_3a5e69("XOnlineTeamMemberAnswerRecruit", user);
	if (FAILED(result))
		goto done;
	function_3a8ea5(user, &messages, &count);
	for (i = 0; i < count; i++)
		if (messages[i].type == 4 && messages[i].team == team.id)
			break;
	if (i >= count)
	{
		result = 0x8015210b;
		goto done;
	}
	result = function_3a7136(2, 0x410, 0x39, 0x45b, 0x100, user, 0, event, &pending, &info, &body);
	if (FAILED(result))
		goto done;
	body->id = users[user].id;
	body->title_id = team_title.get(title_id);
	body->team = team.id;
	body->field_34 = messages[i].field_14;
	body->answer = (byte)answer;
	result = function_3a90cb(pending);
	if (FAILED(result))
		goto done;
	if (answer == 0 || answer == 2)
		function_3ae996(user);
	*out = pending;
	pending = 0;
done:
	if (pending != 0)
		function_3a6f70(pending);
	return result;
}

HRESULT __stdcall function_3a8316(long user, void *event, c_peer_list **out)
{
	return data_48480c->function_3a71e3(user, event, out);
}

HRESULT __stdcall function_3a8321(long user, dword count, s_user_id *users, qword session, dword field_1c, s_context *context, void *event, s_pending **out)
{
	return data_48480c->function_3a743d(user, count, users, session, field_1c, context, event, out);
}

HRESULT __stdcall function_3a834e(long user, s_invite *invite, long answer, void *event, s_pending **out)
{
	return data_48480c->function_3a76ee(user, invite, answer, event, out);
}

HRESULT __stdcall function_3a835d(long user, s_user_id target, s_context *context, void *event, s_pending **out)
{
	return data_48480c->function_3a78cc(user, target, context, event, out);
}

HRESULT __stdcall function_3a838a(long user, const char *name, s_context *context, void *event, s_pending **out)
{
	return data_48480c->function_3a7aeb(user, name, context, event, out);
}

HRESULT __stdcall function_3a8399(long user, s_user_id team, s_user_id target, s_blob *blob, s_context *context, void *event, s_pending **out)
{
	return data_48480c->function_3a7da3(user, team, target, blob, context, event, out);
}

HRESULT __stdcall function_3a83d4(long user, s_user_id team, const char *name, s_blob *blob, s_context *context, void *event, s_pending **out)
{
	return data_48480c->function_3a7fa5(user, team, name, blob, context, event, out);
}

HRESULT __stdcall function_3a8407(long user, s_user_id team, long answer, void *event, s_pending **out)
{
	return data_48480c->function_3a81ad(user, team, answer, event, out);
}

// seconds since 1970 as the kernel's 100 ns time
qword __stdcall function_3a8434(dword seconds)
{
	return ((qword)seconds + 0x2f422c080) * 10000000;
}

struct s_session                  // as the server sends it
{
	qword id;                     // 0x0
	qword sender;                 // 0x8
	dword time;                   // 0x10
	dword field_14;
	dword flags;                  // 0x18
	dword field_1c;
	word minutes;                 // 0x20
	word field_22;
	byte type;                    // 0x24
	char name[0x10];              // 0x25
};

struct s_session_info             // 0x40 bytes, as the game reads it
{
	qword id;                     // 0x0
	dword field_8;
	byte type;                    // 0xc
	qword sender;                 // 0x10
	qword time;                   // 0x18
	dword field_20;
	dword flags;                  // 0x24
	dword field_28;
	word minutes;                 // 0x2c
	word field_2e;
	char name[0x10];              // 0x30
};

void __stdcall function_3a8453(const s_session *session, s_session_info *info, long opened)
{
	memset(info, 0, sizeof(*info));
	info->id = session->id;
	info->type = session->type;
	info->sender = session->sender;
	info->time = function_3a8434(session->time);
	info->field_20 = session->field_14;
	info->flags = session->flags;
	if (opened)
		info->flags |= 0x100;
	info->field_28 = session->field_1c;
	info->minutes = session->minutes;
	info->field_2e = session->field_22;
	strncpy(info->name, session->name, 15);
}

void __stdcall function_3a84d8(word minutes, int64 *time)
{
	function_3303f3((qword *)time);
	if (minutes == 0)
		minutes = 43200;
	*time += (int64)minutes * 600000000;
	*time += data_465478;
}

long __stdcall function_3a851f(const s_session *session, const int64 *now)
{
	int64 start = function_3a8434(session->time);
	int64 left = *now - (int64)session->minutes * 600000000 - start;
	return left > 0 ? 1 : 0;
}

#pragma pack(push, 2)
struct s_attribute_set { word count; word *ids; };
#pragma pack(pop)
extern s_attribute_set data_465448[8];

long __stdcall function_3a8574(byte kind, word attribute)
{
	if (!(attribute & 0x80))
		return 1;
	if (attribute & 0x40)
		kind = 0;
	else if (kind >= 8)
		return 1;
	word count = data_465448[kind].count;
	word *ids = data_465448[kind].ids;
	for (word i = 0; i < count; i++)
		if ((byte)attribute == (byte)ids[i] && attribute != ids[i])
			return 0;
	return 1;
}
#pragma pack(pop)
