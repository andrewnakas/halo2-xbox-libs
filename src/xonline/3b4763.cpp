// Online library: friends. Requests to the presence and notification servers with their list of open requests, the files with
// the friends and with the blocked users, an accepted invitation that is kept for another title, look-ups in the lists of
// friends, the end of a friends task and of the whole service, and the copy of a friends list for the title.
// @flags /O1 /Oi
#include "xl.h"

#define ONLINE_DONE 0x1500f0                 // the task is finished
#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started
#define ONLINE_E_BAD_PACKET 0x80150001       // sizes or counts in the server's data do not fit
#define ONLINE_E_BAD_REPLY 0x80150007
#define FRIENDS_E_NO_BUFFERS 0x80152006      // given to the title in place of the next one
#define E_NO_BUFFERS 0x80072747              // the socket error WSAENOBUFS
#define E_FAIL 0x80004005
#define E_OUTOFMEMORY 0x8007000e
#define HTTP_OK 200
#define FIFTEEN_MINUTES 9000000000           // in units of 100 ns

#define PRESENCE_SERVICE 1                   // number of the service in the table of the logon
// its two servers: places in the table of paths at 46550c
#define PRESENCE_SERVER 0
#define NOTIFICATION_SERVER 1
#define MESSAGE_FETCH_NEWS 8                 // to the notification server
#define MESSAGE_LEAVE 0x400                  // to the presence server: a user is gone

// numbers of the files
#define FRIENDS_FILE 3
#define BLOCKED_FILE 4
#define INVITATION_FILE 8

// tags of the memory blocks
#define FRIENDS_TASK_TAG 0x1f
#define FRIENDS_BODY_TAG 0x20
#define OPEN_REQUEST_TAG 0x8021
#define TEAM_TAG 0x80a6

#define FRIENDS_TASK_OF_USER 3               // s_friends_task.kind: keeps the list of one user up to date
// s_friends_task.state
#define FRIENDS_STATE_STOP 6                 // the title wants to end the task: write the list into the file
#define FRIENDS_STATE_DONE 12

// s_player.flags
#define PLAYER_NEW 2                         // the states in the list of friends are of an earlier logon
#define PLAYER_BUSY 0x10                     // the task of the user is not in its steady state

// s_friend.state, and the state that a user reports
#define FRIEND_ONLINE 1
#define FRIEND_HIDDEN 4                      // on, but wants to look as if not
#define FRIEND_GUESTS 0x60                   // number of guests
#define FRIEND_INVITED_US 0x8000000          // an invitation of the friend is open
#define FRIEND_ACCEPTED 0x10000000           // the friend has accepted our invitation
#define FRIEND_REQUEST_BITS 0xc0000000       // friendship asked for: 0x40000000 by us, 0x80000000 by the other

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	int __cdecl _stricmp(const char *, const char *);
	void *__stdcall CreateEventA(void *, int, int, const char *);
	int __stdcall CloseHandle(void *);
}

#pragma pack(push, 1)
struct s_friend                   // 0x56 bytes: a friend as the title gets it
{
	qword id;
	dword id_flags;               // 0x8: with the id; the low two bits are the number of a guest
	char name[16];                // 0xc
	dword state;                  // 0x1c: FRIEND_..
	qword field_20;               // 0x20
	byte session[8];              // 0x28: the friend is in it
	dword title_id;               // 0x30: what the friend plays
	byte presence[33];            // 0x34: its size, then up to 32 bytes from the friend's title
	byte unknown_55;
};

struct s_friend_entry             // 0x74 bytes
{
	s_friend data;
	byte unknown_56[0x70 - 0x56];
	long version;                 // 0x70: of the list when the entry last changed; -1 (and -2): the title does not get it
};

struct s_news_request            // 0x34 bytes: asks for one kind of news about the friends of a user
{
	dword message;
	dword size;
	dword sequence;               // 0x8
	byte address[20];             // 0xc
	qword user_id;                // 0x20
	word kind;                    // 0x28: 0 and 1 changes of the list, 2 states, 3 invitations, 4 answers to invitations
	dword field_2a;
	word field_2e;
	dword field_30;
};

struct s_message_request          // 0x20 bytes, the content follows
{
	dword message;
	dword size;
	dword sequence;               // 0x8
	byte address[20];             // 0xc
};
#pragma pack(pop)

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_friends_task;
struct s_leave_task;
struct s_request;

struct s_user                     // 0x70 bytes, four per console
{
	xuid_t id;
	byte unknown_0c[0x64];
};

struct s_friends_list
{
	dword unknown_00[2];
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];
	s_friend_entry entries[100];  // 0x30
};

struct s_blocked { qword id; dword id_flags; dword unknown_0c; };

struct s_block_list
{
	dword unknown_00[2];
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];
	s_blocked entries[250];       // 0x30
};

struct s_open_request             // 0x10 bytes
{
	s_request *request;
	s_open_request *next;
	void *body;                   // 0x8
	long on_heap;                 // 0xc: this and the body are from the heap of the library
};

struct s_reply                    // what function_3b4896 copies; nothing in the game asks for it
{
	byte unknown_00[0x28];
	dword field_28;
	dword field_2c;
	dword field_30;
	dword field_34[9];
	dword field_58;
	dword field_5c;
	dword field_60[4];
};

struct s_reply_copy
{
	byte unknown_00[0xc];
	dword field_c;
	dword field_10;
	dword field_14;
	dword field_18[9];
	dword field_3c;
	dword field_40;
	dword field_44[4];
};

struct s_friends_task             // 0x64 bytes
{
	HRESULT (c_client::*run)(s_friends_task *);
	void (c_client::*cleanup)(s_friends_task *);
	void *event;                  // 0x8
	dword kind;                   // 0xc: FRIENDS_TASK_..
	dword state;                  // 0x10: 12 at the end
	dword player;                 // 0x14
	s_open_request *requests;     // 0x18
	byte unknown_1c[0x30 - 0x1c];
	void *list;                   // 0x30: a list on its way to or from a file
	dword failed_at;              // 0x34: time of the last failure
	s_reply_copy *copy;           // 0x38
	byte unknown_3c[4];
	void *body;                   // 0x40
	dword body_size;              // 0x44
	byte *answer;                 // 0x48
	dword answer_size;            // 0x4c
	byte unknown_50[4];
	dword event_number;           // 0x54: under it the event is told about news
	long friends_open;            // 0x58: this task has opened the file
	long blocked_open;            // 0x5c
	void *title_names_task;       // 0x60
};

struct s_leave_task               // 0x1c bytes: tells the server which users are gone, and brings the lists of the new ones
{
	HRESULT (c_client::*run)(s_leave_task *);
	void (c_client::*cleanup)(s_leave_task *);
	void *event;                  // 0x8
	void *lists_task;             // 0xc
	s_request *request;           // 0x10
	byte *body;                   // 0x14
	dword count;                  // 0x18: of 40 bytes each
};

struct s_player                   // 0x48 bytes
{
	qword id;
	dword sequence;               // 0x8: of the last question for the lists
	dword flags;                  // 0xc: PLAYER_..
	dword state;                  // 0x10
	qword session;                // 0x14
	byte unknown_1c[0x2c - 0x1c];
	s_friends_list *friends;      // 0x2c
	s_block_list *blocked;        // 0x30
	s_friends_task *task;         // 0x34
	void *peers;                  // 0x38
	void *team;                   // 0x3c: what the server knows about the user's team
	dword pending;                // 0x40: friendship asked for, waits for the answer of the server
	dword field_44;
};

struct s_file_query { dword found; dword size; void *key; dword data_size; void *data; };

struct s_accepted_record          // 0x120 bytes: an accepted invitation, kept for the title that is started because of it
{
	dword title_id;               // the key
	dword unknown_04;
	qword user_id;                // 0x8: who accepted
	s_friend sender;              // 0x10
	word unknown_66;
	int64 time;                   // 0x68
	xuid_t users[4];              // 0x70: everybody on this console
	byte unknown_a0[0x120 - 0xa0];
};

struct s_accepted                 // 0x9c bytes: the same for the title
{
	s_friend sender;
	word unknown_56;
	qword user_id;                // 0x58
	dword unknown_60;
	int64 time;                   // 0x64
	xuid_t users[4];              // 0x6c
};

struct c_events                   // 0xb0 bytes for each player
{
	struct { byte unknown_00[0x4c]; dword seen[4]; byte unknown_5c[0xb0 - 0x5c]; } players[4];

	void function_3b5799(long player);
	long function_3bbcf6(long, long, long);
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_0008[0xd0 - 8];
	s_user *online_users;         // 0xd0
	byte unknown_00d4[0x13a8 - 0xd4];
	s_player players[4];          // 0x13a8
	dword sequence;               // 0x14c8: number of the next message
	s_friends_task *blocked_task;
	s_friends_task *friends_task;
	void *friends_file;           // 0x14d4
	void *friends_file_task;      // 0x14d8
	void *blocked_file;           // 0x14dc
	void *blocked_file_task;      // 0x14e0
	byte random_id[8];            // 0x14e4: both go to the server with the question for the lists
	byte random_key[16];          // 0x14ec
	byte unknown_14fc[0x1580 - 0x14fc];
	c_events events;              // 0x1580

	long function_3b4763(long player, long out, long flags);
	HRESULT function_3b4777(long player, word kind, s_friends_task *task);
	HRESULT function_3b4896(s_friends_task *task);
	HRESULT function_3b499a(s_friends_task *task);
	HRESULT function_3b49bd(long title_id, long language, long size, long out);
	HRESULT function_3b49ce(s_accepted *out);
	HRESULT function_3b4bc3(dword message, dword size, s_message_request **out);
	HRESULT function_3b4c15(s_message_request *body, dword size, dword answer_size, s_friends_task *task, dword server, long on_heap);
	HRESULT function_3b4cf9(long player, const s_friend *sender);
	HRESULT function_3b4e51(s_leave_task *task);
	void function_3b4f6f(s_leave_task *task);
	HRESULT function_3b4fbf(s_friends_task *task);
	HRESULT function_3b5001(s_friends_task *task);
	void function_3b5027(s_friends_task *task);
	HRESULT function_3b50bb(s_friends_task *task);
	HRESULT function_3b50fd(s_friends_task *task);
	void function_3b5123(s_friends_task *task);
	HRESULT function_3b51b7(s_friends_task *task);
	void function_3b529e(s_friends_task *task);
	void function_3b5395(s_friends_task *task);
	long function_3b53cb(long player);
	s_player *function_3b53e3(qword id);
	long function_3b5414(qword id);
	s_player *function_3b5439(dword sequence);
	s_friend_entry *function_3b5465(s_friends_list *list, qword id);
	s_friend_entry *function_3b54a1(s_friends_list *list, const char *name);
	HRESULT function_3b54e0(s_friends_task *task);
	HRESULT function_3b552e(s_block_list *list, word count, dword version, byte **cursor, byte *end);
	HRESULT function_3b55b7(s_block_list *list, qword id);
	HRESULT function_3b5641(s_block_list *list, qword id);
	long function_3b56b7(s_friends_list *list, long allow_unconfirmed);
	long function_3b572c(s_block_list *list);
	word function_3b576b(qword id);
	HRESULT function_3b57b9();
	void function_3b5834();
	HRESULT function_3b594b(long player, dword state, qword session, long size, long data);
	HRESULT function_3b5a06(long player, dword first, dword *count, s_friend *out, dword *first_out, dword *after);

	void function_3a9dd2(long player, void *connection);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b45fc(long, long, long, long);
	HRESULT function_3b9d63(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, long);
	HRESULT function_3ba54a(dword service, dword server, const char *path, byte *answer, dword *answer_size, long, long, const void *body, dword size, dword timeout, void *event, long, s_request **out);
	HRESULT function_3bf5de(long kind);
	void function_3bf685(void *file);
	HRESULT function_3c048b(void *file, s_file_query *query);
	HRESULT function_3c0540(void *file, s_file_query *query);
	HRESULT function_3c0596(void *file, void *task);
	HRESULT function_3c0ff8(long kind, long, void *event, long, void **file, void **task);
	HRESULT function_3c10f5(void *file, void *task, const void *key, const void *data, long);
	void *function_3c209b(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c20d7(void *);
	void *function_3c20e5(dword size, dword tag);
	void function_3c210d(void *);
	byte function_3cf929(dword player);
	void function_3cf955(dword player, dword event_number);
	void function_3cf960(long player, dword state, qword *session, long size, long data, long changed);
	void function_3cfd65(void *address, dword *reason);
};

void __stdcall function_2d61cb(void *event);
void __stdcall function_3303f3(int64 *time);
dword __stdcall function_3314b0();
dword __stdcall function_3b46fc(dword message);
dword __stdcall function_3b4728(dword server, dword message);
void __stdcall function_3cd0c0(void *, dword size);
extern const char *const data_46550c[];

long c_client::function_3b4763(long player, long out, long flags)
{
	if (this == 0)
		return 0;
	return events.function_3bbcf6(player, out, flags);
}

HRESULT c_client::function_3b4777(long player, word kind, s_friends_task *task)
{
	HRESULT result;
	s_open_request *item = 0;
	if (task->body != 0 && task->body_size == sizeof(s_news_request) && task->answer != 0)
	{
		item = (s_open_request *)function_3c20e5(sizeof(s_open_request), OPEN_REQUEST_TAG);
		if (item == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
		item->body = 0;
		item->on_heap = 1;
		s_news_request *body = (s_news_request *)task->body;
		body->message = MESSAGE_FETCH_NEWS;
		body->size = 0x14;
		body->sequence = sequence++;
		function_3cfd65(body->address, 0);
		body->user_id = players[player].id;
		body->kind = kind;
		body->field_2a = 0;
		body->field_2e = 0x14;
		body->field_30 = 0x800;
		result = function_3ba54a(PRESENCE_SERVICE, 2, data_46550c[NOTIFICATION_SERVER], task->answer, &task->answer_size, 0, 0, task->body, task->body_size, 30000, task->event, 1, &item->request);
		if (FAILED(result))
			goto failed;
		item->next = task->requests;
		task->requests = item;
		goto done;
	}
	result = ONLINE_E_BAD_REPLY;
failed:
	if (item != 0)
		function_3c210d(item);
done:
	if (result == E_NO_BUFFERS)
		result = FRIENDS_E_NO_BUFFERS;
	return result;
}

HRESULT c_client::function_3b4896(s_friends_task *task)
{
	HRESULT result = 0;
	byte *data = 0;
	dword status = 0;
	qword done, total;
	if (task->requests == 0)
		goto done;
	result = function_3b065b(task->requests->request);
	if (result == 0)
		goto done;
	if (result == ONLINE_DONE)
	{
		result = function_3b9d63(task->requests->request, &data, 0, &done, &total, &status, 0);
		if (data == 0 || status != HTTP_OK)
		{
			task->failed_at = function_3314b0();
			result = ONLINE_E_BAD_REPLY;
		}
	}
	if (SUCCEEDED(result))
	{
		s_reply *reply = (s_reply *)data;
		s_reply_copy *copy = task->copy;
		if (copy != 0)
		{
			copy->field_c = reply->field_28;
			copy->field_10 = reply->field_2c;
			copy->field_14 = reply->field_30;
			memcpy(copy->field_18, reply->field_34, sizeof(copy->field_18));
			copy->field_3c = reply->field_58;
			copy->field_40 = reply->field_5c;
			memcpy(copy->field_44, reply->field_60, sizeof(copy->field_44));
		}
	}
	if (task->requests != 0)
	{
		if (task->requests->body != 0)
			function_3c20d2(task->requests->body, FRIENDS_BODY_TAG);
		function_3b0670(task->requests->request);
		function_3c20d2(task->requests, OPEN_REQUEST_TAG);
		task->requests = 0;
	}
done:
	return result;
}

HRESULT c_client::function_3b499a(s_friends_task *task)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	task->state = FRIENDS_STATE_STOP;
	function_2d61cb(task->event);
	return 0;
}

HRESULT c_client::function_3b49bd(long title_id, long language, long size, long out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	return function_3b45fc(title_id, language, size, out);
}

HRESULT c_client::function_3b49ce(s_accepted *out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	HRESULT result;
	void *event;
	void *file = 0;
	void *task = 0;
	long found = 0;
	s_file_query query;
	s_accepted_record record;
	int64 now;
	memset(out, 0, sizeof(s_accepted));
	event = CreateEventA(0, 0, 0, 0);
	if (event == 0)
	{
		result = E_FAIL;
		goto done;
	}
	result = function_3c0ff8(INVITATION_FILE, 0, event, 0, &file, &task);
	if (FAILED(result))
		goto done;
	do
		result = function_3b065b(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	memset(&query, 0, sizeof(query));
	query.key = &record;
	memset(&record, 0, sizeof(record));
	record.title_id = title_id;
	result = function_3c048b(file, &query);
	if (FAILED(result))
		goto done;
	do
		result = function_3b065b(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	if (record.sender.title_id == title_id)
	{
		function_3303f3(&now);
		if (query.found && (qword)(now - record.time) < FIFTEEN_MINUTES)
		{
			memcpy(&out->sender, &record.sender, sizeof(s_friend));
			out->user_id = record.user_id;
			out->time = record.time;
			memcpy(out->users, record.users, sizeof(record.users));
			found = 1;
		}
		result = function_3c0540(file, &query);
		if (FAILED(result))
			goto done;
	}
	do
		result = function_3b065b(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = function_3c0596(file, task);
	if (FAILED(result))
		goto done;
	file = 0;
	do
		result = function_3b065b(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = !found;
done:
	if (task != 0)
		function_3b0670(task);
	if (file != 0)
		function_3bf685(file);
	if (event != 0)
		CloseHandle(event);
	return result;
}

HRESULT c_client::function_3b4bc3(dword message, dword size, s_message_request **out)
{
	s_message_request *body = (s_message_request *)function_3c209b(size, FRIENDS_BODY_TAG);
	if (body == 0)
		return E_OUTOFMEMORY;
	body->message = message;
	body->size = size - sizeof(s_message_request);
	body->sequence = sequence++;
	function_3cfd65(body->address, 0);
	*out = body;
	return 0;
}

HRESULT c_client::function_3b4c15(s_message_request *body, dword size, dword answer_size, s_friends_task *task, dword server, long on_heap)
{
	HRESULT result;
	s_open_request *item;
	if (task == 0)
	{
		result = 6;
		goto done;
	}
	item = (s_open_request *)(on_heap ? function_3c20e5(sizeof(s_open_request), OPEN_REQUEST_TAG) : function_3c209b(sizeof(s_open_request), OPEN_REQUEST_TAG));
	if (item == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	item->body = body;
	item->on_heap = on_heap;
	result = function_3ba54a(PRESENCE_SERVICE, function_3b4728(server, body->message), data_46550c[server], 0, &answer_size, 0, 0, body, size, 30000, task->event, on_heap, &item->request);
	if (SUCCEEDED(result))
	{
		item->next = task->requests;
		task->requests = item;
	}
	else
	{
		if (on_heap)
		{
			function_3c210d(item);
			function_3c210d(body);
		}
		else
		{
			function_3c20d2(item, OPEN_REQUEST_TAG);
			function_3c20d2(body, FRIENDS_BODY_TAG);
		}
		if (result == E_NO_BUFFERS)
			result = FRIENDS_E_NO_BUFFERS;
	}
done:
	return result;
}

HRESULT c_client::function_3b4cf9(long player, const s_friend *sender)
{
	HRESULT result;
	void *event;
	void *file = 0;
	void *task = 0;
	s_accepted_record record;
	memset(&record, 0, sizeof(record));
	record.title_id = sender->title_id;
	record.user_id = players[player].id;
	record.sender = *sender;
	function_3303f3(&record.time);
	for (dword i = 0; i < 4; i++)
		record.users[i] = online_users[i].id;
	event = CreateEventA(0, 0, 0, 0);
	if (event == 0)
	{
		result = E_FAIL;
		goto done;
	}
	result = function_3c0ff8(INVITATION_FILE, 0, event, 0, &file, &task);
	if (FAILED(result))
		goto done;
	do
		result = function_3b065b(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = function_3c10f5(file, task, &record, 0, 1);
	if (FAILED(result))
		goto done;
	do
		result = function_3b065b(task);
	while (result == 0);
	if (FAILED(result))
		goto done;
	result = function_3c0596(file, task);
	if (FAILED(result))
		goto done;
	file = 0;
	do
		result = function_3b065b(task);
	while (result == 0);
done:
	if (task != 0)
		function_3b0670(task);
	if (file != 0)
		function_3bf685(file);
	if (event != 0)
		CloseHandle(event);
	return result;
}

HRESULT c_client::function_3b4e51(s_leave_task *task)
{
	HRESULT result = 0;
	dword answer_size = 0;
	dword status = 0;
	if (task->request == 0 && task->body != 0 && task->count > 0)
	{
		answer_size = 0x100;
		result = function_3ba54a(PRESENCE_SERVICE, function_3b46fc(MESSAGE_LEAVE), data_46550c[PRESENCE_SERVER], 0, &answer_size, 0, 0, task->body, task->count * 40, 30000, task->event, 1, &task->request);
	}
	if (task->request != 0)
	{
		result = function_3b065b(task->request);
		if (result == ONLINE_DONE)
		{
			result = function_3b9d63(task->request, 0, 0, 0, 0, &status, 0);
			if (SUCCEEDED(result) && status != HTTP_OK)
			{
				result = E_FAIL;
				goto done;
			}
			function_3b0670(task->request);
			task->request = 0;
			function_3c20d2(task->body, FRIENDS_BODY_TAG);
			task->body = 0;
		}
	}
	if (FAILED(result))
		goto done;
	if (task->lists_task != 0)
	{
		result = function_3b065b(task->lists_task);
		if (result == ONLINE_DONE)
		{
			function_3b0670(task->lists_task);
			task->lists_task = 0;
		}
	}
	if (FAILED(result))
		goto done;
	if (task->request == 0 && task->lists_task == 0)
		result = ONLINE_DONE;
	else
		result = 0;
done:
	return result;
}

void c_client::function_3b4f6f(s_leave_task *task)
{
	if (task->request != 0)
	{
		function_3b0670(task->request);
		task->request = 0;
	}
	if (task->body != 0)
	{
		function_3c20d2(task->body, FRIENDS_BODY_TAG);
		task->body = 0;
	}
	if (task->lists_task != 0)
	{
		function_3b0670(task->lists_task);
		task->lists_task = 0;
	}
	function_3c20d2(task, FRIENDS_TASK_TAG);
}

HRESULT c_client::function_3b4fbf(s_friends_task *task)
{
	if (task->friends_open)
		return 0;
	if (friends_file == 0)
	{
		HRESULT result = function_3c0ff8(FRIENDS_FILE, 0, task->event, 1, &friends_file, &friends_file_task);
		if (FAILED(result))
			return result;
		task->friends_open = 1;
		return 0;
	}
	return 1;
}

HRESULT c_client::function_3b5001(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->friends_open)
	{
		result = function_3c0596(friends_file, friends_file_task);
		friends_file = 0;
	}
	return result;
}

void c_client::function_3b5027(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->friends_open)
	{
		task->friends_open = 0;
		if (friends_file != 0 && friends_file_task != 0)
		{
			result = function_3c0596(friends_file, friends_file_task);
			if (SUCCEEDED(result))
			{
				friends_file = 0;
				do
					result = function_3b065b(friends_file_task);
				while (result == 0);
			}
		}
		if (friends_file != 0)
		{
			function_3bf685(friends_file);
			friends_file = 0;
		}
		if (friends_file_task != 0)
		{
			function_3b0670(friends_file_task);
			friends_file_task = 0;
		}
		if (FAILED(result))
			function_3bf5de(FRIENDS_FILE);
	}
}

HRESULT c_client::function_3b50bb(s_friends_task *task)
{
	if (task->blocked_open)
		return 0;
	if (blocked_file == 0)
	{
		HRESULT result = function_3c0ff8(BLOCKED_FILE, 0, task->event, 1, &blocked_file, &blocked_file_task);
		if (FAILED(result))
			return result;
		task->blocked_open = 1;
		return 0;
	}
	return 1;
}

HRESULT c_client::function_3b50fd(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->blocked_open)
	{
		result = function_3c0596(blocked_file, blocked_file_task);
		blocked_file = 0;
	}
	return result;
}

void c_client::function_3b5123(s_friends_task *task)
{
	HRESULT result = 0;
	if (task->blocked_open)
	{
		task->blocked_open = 0;
		if (blocked_file != 0 && blocked_file_task != 0)
		{
			result = function_3c0596(blocked_file, blocked_file_task);
			if (SUCCEEDED(result))
			{
				blocked_file = 0;
				do
					result = function_3b065b(blocked_file_task);
				while (result == 0);
			}
		}
		if (blocked_file != 0)
		{
			function_3bf685(blocked_file);
			blocked_file = 0;
		}
		if (blocked_file_task != 0)
		{
			function_3b0670(blocked_file_task);
			blocked_file_task = 0;
		}
		if (FAILED(result))
			function_3bf5de(BLOCKED_FILE);
	}
}

HRESULT c_client::function_3b51b7(s_friends_task *task)
{
	HRESULT result = 0;
	dword status = 0;
	s_open_request *before = 0;
	s_open_request *item = task->requests;
	while (item != 0)
	{
		result = function_3b065b(item->request);
		if (result == 0)
		{
			before = item;
			item = item->next;
		}
		else
		{
			if (result == ONLINE_DONE)
			{
				result = function_3b9d63(item->request, 0, 0, 0, 0, &status, 0);
				if (SUCCEEDED(result) && status != HTTP_OK)
					result = E_FAIL;
			}
			s_open_request *old = item;
			item = item->next;
			if (before == 0)
				task->requests = item;
			else
				before->next = item;
			function_3b0670(old->request);
			if (old->on_heap)
			{
				if (old->body != 0)
					function_3c210d(old->body);
				function_3c210d(old);
			}
			else
			{
				if (old->body != 0)
					function_3c20d2(old->body, FRIENDS_BODY_TAG);
				function_3c20d2(old, OPEN_REQUEST_TAG);
			}
			if (FAILED(result))
				break;
		}
	}
	return result;
}

void c_client::function_3b529e(s_friends_task *task)
{
	if (task == 0)
		return;
	while (task->requests != 0)
	{
		function_3b0670(task->requests->request);
		s_open_request *old = task->requests;
		task->requests = old->next;
		if (old->on_heap)
		{
			if (old->body != 0)
				function_3c210d(old->body);
			function_3c210d(old);
		}
		else
		{
			if (old->body != 0)
				function_3c20d2(old->body, FRIENDS_BODY_TAG);
			function_3c20d2(old, OPEN_REQUEST_TAG);
		}
	}
	function_3b5027(task);
	function_3b5123(task);
	if (task->title_names_task != 0)
	{
		function_3b0670(task->title_names_task);
		task->title_names_task = 0;
	}
	if (task->list != 0)
	{
		function_3c20d7(task->list);
		task->list = 0;
	}
	if (task->body != 0)
	{
		function_3c20d2(task->body, FRIENDS_BODY_TAG);
		task->body = 0;
		task->body_size = 0;
	}
	if (task->answer != 0)
	{
		function_3c20d2(task->answer, FRIENDS_BODY_TAG);
		task->answer = 0;
		task->answer_size = 0;
	}
	if (task->kind == FRIENDS_TASK_OF_USER && task->event_number != 0)
	{
		function_3cf955(task->player, task->event_number);
		task->event_number = 0;
	}
	task->state = FRIENDS_STATE_DONE;
}

void c_client::function_3b5395(s_friends_task *task)
{
	if (task == blocked_task)
		blocked_task = 0;
	else if (task == friends_task)
		friends_task = 0;
	function_3b529e(task);
	function_3c20d2(task, FRIENDS_TASK_TAG);
}

long c_client::function_3b53cb(long player)
{
	return players[player].task != 0;
}

s_player *c_client::function_3b53e3(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (players[i].id == id)
			break;
	return &players[i];
}

long c_client::function_3b5414(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (players[i].id == id)
			break;
	return i;
}

s_player *c_client::function_3b5439(dword sequence)
{
	for (dword i = 0; i < 4; i++)
		if (players[i].sequence == sequence)
			return &players[i];
	return 0;
}

s_friend_entry *c_client::function_3b5465(s_friends_list *list, qword id)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].data.id == id)
			return &list->entries[i];
	return 0;
}

s_friend_entry *c_client::function_3b54a1(s_friends_list *list, const char *name)
{
	for (dword i = 0; i < list->count; i++)
		if (_stricmp(list->entries[i].data.name, name) == 0)
			return &list->entries[i];
	return 0;
}

HRESULT c_client::function_3b54e0(s_friends_task *task)
{
	HRESULT result;
	byte waiting = function_3cf929(task->player); // one bit for each kind of news
	if (waiting & 1)
		result = function_3b4777(task->player, 0, task);
	else if (waiting & 2)
		result = function_3b4777(task->player, 1, task);
	else if (waiting & 8)
		result = function_3b4777(task->player, 3, task);
	else if (waiting & 0x10)
		result = function_3b4777(task->player, 4, task);
	else if (waiting & 4)
		result = function_3b4777(task->player, 2, task);
	else
		result = 0;
	return result;
}

HRESULT c_client::function_3b552e(s_block_list *list, word count, dword version, byte **cursor, byte *end)
{
	if (count > 250)
		return ONLINE_E_BAD_PACKET;
	list->count = count;
	list->version = version;
	dword i;
	for (i = 0; i < count; i++)
	{
		byte *id = *cursor;
		*cursor = id + 8;
		if (*cursor > end)
			return ONLINE_E_BAD_PACKET;
		list->entries[i].id = *(qword *)id;
	}
	for (; i < 250; i++)
		list->entries[i].id = 0;
	return 0;
}

HRESULT c_client::function_3b55b7(s_block_list *list, qword id)
{
	dword i;
	if (list->count >= 250)
	{
		list->count -= 25;
		for (i = 0; i < list->count; i++)
			list->entries[i].id = list->entries[i + 25].id;
	}
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return 0;
	list->entries[i].id = id;
	list->count++;
	list->version++;
	return 0;
}

HRESULT c_client::function_3b5641(s_block_list *list, qword id)
{
	long found = 0;
	dword i;
	for (i = 0; i < list->count; i++)
	{
		if (list->entries[i].id == id)
		{
			i++;
			found = 1;
			break;
		}
	}
	for (; i < list->count; i++)
		list->entries[i - 1].id = list->entries[i].id;
	if (found == 1)
	{
		list->count--;
		list->version++;
	}
	else
		list->version = 0;
	return 0;
}

long c_client::function_3b56b7(s_friends_list *list, long allow_unconfirmed)
{
	if (list == 0)
		return 0;
	if (list->count > 100)
		return 0;
	for (dword i = 0; i < list->count; i++)
	{
		const s_friend_entry *entry = &list->entries[i];
		if (entry->data.id == 0)
			return 0;
		if (!allow_unconfirmed && (entry->version == -1 || entry->version == -2))
			return 0;
		if (entry->data.id_flags & 3)
			return 0;
		if (entry->data.name[0] == 0 && entry->version != -1)
			return 0;
		if ((entry->data.state & FRIEND_REQUEST_BITS) == FRIEND_REQUEST_BITS)
			return 0;
	}
	return 1;
}

long c_client::function_3b572c(s_block_list *list)
{
	if (list == 0)
		return 0;
	if (list->count > 250)
		return 0;
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == 0 || (list->entries[i].id_flags & 3))
			return 0;
	return 1;
}

word c_client::function_3b576b(qword id)
{
	word count = 0;
	for (dword i = 0; i < 4; i++)
		if (*(qword *)&online_users[i].id == id && (online_users[i].id.flags & 3))
			count++;
	return count;
}

void c_events::function_3b5799(long player)
{
	players[player].seen[0] = 0x100; // the counters count in steps of 0x100
	players[player].seen[1] = 0x100;
	players[player].seen[2] = 0x100;
	players[player].seen[3] = 0x100;
}

HRESULT c_client::function_3b57b9()
{
	friends_task = 0;
	blocked_task = 0;
	friends_file = 0;
	friends_file_task = 0;
	blocked_file = 0;
	blocked_file_task = 0;
	sequence = 1;
	for (dword i = 0; i < 4; i++)
	{
		memset(&players[i], 0, sizeof(s_player));
		players[i].flags |= PLAYER_NEW;
	}
	function_3cd0c0(random_id, sizeof(random_id));
	function_3cd0c0(random_key, sizeof(random_key));
	random_id[0] = (random_id[0] & 0xf) | 0x80;
	return 0;
}

void c_client::function_3b5834()
{
	if (friends_task != 0)
	{
		function_3b529e(friends_task);
		friends_task = 0;
	}
	if (blocked_task != 0)
	{
		function_3b529e(blocked_task);
		blocked_task = 0;
	}
	if (blocked_file_task != 0)
	{
		function_3b0670(blocked_file_task);
		blocked_file_task = 0;
	}
	if (blocked_file != 0)
	{
		function_3bf685(blocked_file);
		blocked_file = 0;
	}
	if (friends_file_task != 0)
	{
		function_3b0670(friends_file_task);
		friends_file_task = 0;
	}
	if (friends_file != 0)
	{
		function_3bf685(friends_file);
		friends_file = 0;
	}
	for (dword i = 0; i < 4; i++)
	{
		if (players[i].friends != 0)
		{
			function_3c20d7(players[i].friends);
			players[i].friends = 0;
		}
		if (players[i].blocked != 0)
		{
			function_3c20d7(players[i].blocked);
			players[i].blocked = 0;
		}
		if (players[i].task != 0)
		{
			function_3b529e(players[i].task);
			players[i].task = 0;
		}
		events.function_3b5799(i);
		if (players[i].peers != 0)
		{
			function_3a9dd2(i, players[i].peers);
			players[i].peers = 0;
		}
		if (players[i].team != 0)
		{
			function_3c20d2(players[i].team, TEAM_TAG);
			players[i].team = 0;
		}
	}
	memset(players, 0, sizeof(players));
}

HRESULT c_client::function_3b594b(long player, dword state, qword session, long size, long data)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	if (0 == (state & FRIEND_ONLINE))           // this way round only for the compiler
		state |= FRIEND_ONLINE | FRIEND_HIDDEN;
	state = function_3b576b(*(qword *)&online_users[player].id) << 5 | (state & ~FRIEND_GUESTS);
	function_3cf960(player, state, &session, size, data, ((players[player].state ^ state) & 0x10) || memcmp(&players[player].session, &session, 8) != 0);
	players[player].state = state;
	players[player].session = session;
	return 0;
}

HRESULT c_client::function_3b5a06(long player, dword first, dword *count, s_friend *out, dword *first_out, dword *after)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	dword copied = 0;
	if (function_3b53cb(player) && !(players[player].flags & PLAYER_BUSY))
	{
		s_friends_list *list = players[player].friends;
		dword total = list->count;
		while (total > 0 && list->entries[total - 1].version == -1)
			total--;
		if (first + *count > total)
		{
			if (*count >= total)
				first = 0;
			else
				first = total - *count;
		}
		s_friend *to = out;
		s_friend_entry *entry = &list->entries[first];
		s_friend_entry *end = &list->entries[total];
		while (entry < end)
		{
			if (to >= &out[*count])
				break;
			*to = entry->data;
			if (to->state & FRIEND_HIDDEN)
			{
				if (!(to->state & (FRIEND_INVITED_US | FRIEND_ACCEPTED)))
					to->state &= 0xfc000000;
				else
					to->state &= ~FRIEND_HIDDEN;
			}
			if (!(to->state & FRIEND_ONLINE))
			{
				to->state &= 0xf4000000;
				memset(&to->field_20, 0, 8);
				memset(to->session, 0, 8);
				to->title_id = 0;
				to->presence[0] = 0;
				memset(to->presence + 1, 0, 32);
			}
			entry++;
			copied++;
			to++;
		}
		if (to < &out[*count])
			memset(to, 0, (*count - copied) * sizeof(s_friend));
		*count = copied;
		if (first_out != 0)
			*first_out = first;
		if (after != 0)
		{
			if (total <= copied + first)
				*after = 0;
			else
				*after = total - copied - first;
		}
	}
	else
	{
		*count = 0;
		if (first_out != 0)
			*first_out = 0;
		if (after != 0)
			*after = 0;
	}
	return 0;
}
