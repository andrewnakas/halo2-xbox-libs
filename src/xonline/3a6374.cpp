// Online library: the peer list (asking the server to watch the peers, reading its news, taking over the list of the title,
// giving out the list), requests that travel with a message (create, continue, close), and sending and answering a game invite.
// @flags /O1 /Oi
#include "xl.h"

#define ONLINE_WRONG_SIZE            0x80150001 // a buffer, a list or an answer is too small
#define ONLINE_NOT_STARTED           0x80150005 // there is no client
#define ONLINE_UNEXPECTED            0x80150007
#define ONLINE_BAD_REPLY             0x8015000a // the server sent something else
#define FRIENDS_KNOWN_ALREADY        0x80152007 // a friend already, or a request is open
#define FRIENDS_NO_SUCH_USER         0x80152008
#define MESSAGES_NO_ATTRIBUTE        0x80155a03
#define TASK_DONE                    0x1500f0   // results of a task; 0 means that it goes on
#define TASK_NEWS                    0x1500f1   // there is something new to read, the task goes on
#define E_FAIL                       0x80004005
#define E_OUTOFMEMORY                0x8007000e
#define E_INVALIDARG                 0x80070057
#define E_USER_EXISTS                0x80070524 // ERROR_USER_EXISTS of Win32
#define E_NO_SUCH_USER               0x80070525 // ERROR_NO_SUCH_USER of Win32
#define E_TIMEOUT                    0x800705b4 // ERROR_TIMEOUT of Win32

// requests to the servers for presence and notification, and replies
#define SERVICE_PRESENCE             0          // places in the table of services
#define SERVICE_NOTIFICATION         1
#define REQUEST_WATCH_PEERS          0x412
#define REQUEST_STOP_WATCHING        0x413
#define REQUEST_PEER_NEWS            8
#define NEWS_OF_PEERS                6
#define NEWS_ROOM                    0x1870     // for the counters and the entries
#define REQUEST_GAME_INVITE          0x417
#define REQUEST_ANSWER_INVITE        0x3f4
#define REPLY_TEAM_RECRUIT           0x45a
#define REPLY_ANSWER_RECRUIT         0x45b

#define MOST_PEERS                   1000
#define PEER_TASK_START              0          // the request goes out at the next step
#define PEER_TASK_IDLE               3

// the bits of s_peer_flags
#define PEER_HIDDEN                  4
#define PEER_INVITED                 0x18000000 // received_invite | invite_accepted
#define PEER_OWN_STATE               0xfc000000 // made here from messages; the server sends the other bits

// the same places in the flags of a friend
#define FRIEND_ANSWERED_INVITE       0x30000000 // accepted or rejected
#define FRIEND_SENT_INVITE           0x4000000
#define USER_FRIENDS_CHANGED         8          // flag of s_user_state

// the types of messages
#define MESSAGE_FROM_TITLE           1          // the text or the file of a title
#define MESSAGE_FRIEND_REQUEST       2
#define MESSAGE_GAME_INVITE          3
#define MESSAGE_TEAM_RECRUIT         4
#define MESSAGE_COMPETITION_REMINDER 5
#define MESSAGE_COMPETITION_REQUEST  6
#define ATTRIBUTE_SESSION            0x581      // of an invitation: the session

#define INVITE_NO                    0          // answers to an invitation
#define INVITE_YES                   1
#define INVITE_REMOVE                2
#define TEST_TITLE                   0x4d2      // counts as another title even for itself

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	char *strncpy(char *, const char *, unsigned int);
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;
	byte unknown_0c[0x70 - 0xc];
};

struct s_session_id { dword part[2]; };  // 8 bytes, compared bytewise

struct s_peer_flags
{
	union
	{
		dword value;
		struct
		{
			dword online : 1;
			dword flag_1 : 1;
			dword hidden : 1;     // the peer wants to appear offline
			dword flag_3 : 1;
			dword joinable : 1;
			dword flag_5 : 3;
			dword team_recruit : 1; // from here to bit 11: there is a message of this type from the peer
			dword competition_reminder : 1;
			dword competition_request : 1;
			dword title_message : 1;
			dword flag_12 : 15;
			dword received_invite : 1; // to the session the peer is in
			dword invite_accepted : 1;
			dword invite_rejected : 1;
			dword flag_30 : 1;
			dword received_request : 1;
		};
	};
};

#pragma pack(push, 1)
struct s_peer_data                // 0x3d bytes, what the game reads
{
	qword id;
	dword field_8;
	s_peer_flags state;           // 0xc
	s_session_id session;         // 0x10
	dword title_id;
	byte size;                    // 0x1c: of the data the title of the peer has set
	byte data[0x20];              // 0x1d
};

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

struct s_peer_news                // news about the peers
{
	dword type;
	dword size;                   // 0x4
	byte unknown_08[0x2a - 8];
	HRESULT result;               // 0x2a
	byte unknown_2e[6];
	word entry_count;             // 0x34
	dword unknown_36;
	dword counter_count;          // 0x3a
	dword counters[1];            // 0x3e: the new counters of the user, then the entries
};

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

struct s_peer                     // 0x44 bytes
{
	s_peer_data data;
	s_peer *next;                 // 0x40
};

struct __single_inheritance c_client;
struct s_peer_task;
struct c_peer_list;
struct s_game_invite;
struct s_message_task;
struct s_draft;
typedef HRESULT (c_client::*task_callback)(s_peer_task *);
typedef void (c_client::*task_release)(s_peer_task *);
typedef HRESULT (c_client::*list_callback)(c_peer_list *);
typedef void (c_client::*list_cleanup)(c_peer_list *);
typedef HRESULT (c_client::*message_listener)(c_peer_list *, long user, long removed, s_game_invite *);
typedef void (c_client::*details_listener)(c_peer_list *, long user, s_game_invite *, void *task);
typedef HRESULT (c_client::*message_task_step)(s_message_task *);
typedef void (c_client::*message_task_cleanup)(s_message_task *);

struct s_peer_task                // 0x2c8 bytes, 0x1a50 for the news
{
	task_callback run;            // 0x0
	byte unknown_04[0xe8 - 4];
	qword received;               // 0xe8
	byte unknown_f0[0x164 - 0xf0];
	dword state;                  // 0x164: PEER_TASK_..
	HRESULT result;               // 0x168
	s_peer_request *body;         // 0x16c
	dword body_size;              // 0x170
	void *reply;                  // 0x174
	dword reply_size;             // 0x178
	dword unknown_17c;
	dword tag;                    // 0x180
	byte unknown_184[0x198 - 0x184];
	task_release release;         // 0x198
	dword unknown_19c;
	s_peer_news reply_data;       // 0x1a0
	byte unknown_1e2[0x2c8 - 0x1e2];
};

struct c_peer_pool
{
	s_peer peers[MOST_PEERS];     // 0x0
	s_peer *free;                 // 0x109a0
	s_peer *used;                 // 0x109a4

	void function_3a5d58(s_peer *peer);
	void function_3a6974();
};

struct s_peer_group               // 0x14 bytes: peers in the same session
{
	s_session_id session;
	byte invites;                 // 0x8: peers of the group whose invitation we have
	long joinable;
	dword count;                  // 0x10
};

struct s_peer_slot { dword order; s_peer *peer; s_peer_group *group; };
struct s_wanted_peer { qword id; dword order; dword unknown_c; };

struct c_peer_list
{
	list_callback run;            // 0x0
	list_cleanup cleanup;         // 0x4
	dword unknown_08;
	void *titles_task;            // 0xc: looks up the names of titles
	s_peer_task *watch_task;      // 0x10
	s_peer_task *stop_task;       // 0x14
	s_peer_task *news_task;       // 0x18
	long user;                    // 0x1c
	c_peer_pool pool;             // 0x20
	s_peer_slot slots[MOST_PEERS]; // 0x109c8
	dword slot_count;             // 0x138a8
	dword unknown_138ac;
	s_wanted_peer wanted[MOST_PEERS]; // 0x138b0: the list the title has put together
	dword wanted_count;           // 0x17730
	long submit_waiting;          // 0x17734: the wanted list has to be submitted later
	long changed;                 // 0x17738: has to be sorted before it is read
	dword watching;               // 0x1773c: the server has been asked to watch the peers
	s_peer_group groups[MOST_PEERS]; // 0x17740
	s_peer_group no_group;        // 0x1c560
	c_client *client;             // 0x1c574

	HRESULT function_3a5ef0(long slot, long name);
	void function_3a5f7c(long slot);
	HRESULT function_3a5fa9(long slot);
	void function_3a60ea(long slot);
	void function_3a6264();
	HRESULT function_3a6281();
	HRESULT function_3a6374();
	HRESULT function_3a641c();
	HRESULT function_3a64d4(s_peer_entry *entry, const void *data);
	HRESULT function_3a6cb6();
	HRESULT function_3a6dcf(long slot, long removed, s_game_invite *message);
};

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

struct s_message                  // 0x34 bytes in the list of messages; the listeners get it as s_game_invite
{
	qword sender;                 // 0x0
	byte unknown_08[0xc];
	dword number;
	byte unknown_18[0x24 - 0x18];
	byte type;                    // 0x24
	byte unknown_25[0x34 - 0x25];
};

// a request that travels with a message (see 3aa1a9.cpp)
struct s_message_task { dword unknown_00[2]; void *event; };

struct s_request_info
{
	HRESULT result;
	dword expected_reply;         // 0: only the result counts
	dword time;                   // of a friend request by name: when it was sent; else 0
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

// request: a request is open, not a friend yet; version: -1 while the friend is being removed
struct s_friend { qword id; byte unknown_08[0x18 - 8]; dword unknown_18; dword flag_0 : 30; dword request : 2; byte unknown_20[0x70 - 0x20]; long version; };
struct s_friend_list;

struct s_friend_task { dword unknown_00[2]; void *event; };

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0xc];
	dword flags;                  // 0xc
	byte unknown_10[0xc];
	qword last_session;           // 0x1c: the session the user has invited to
	byte unknown_24[8];
	s_friend_list *friends;       // 0x2c
	dword unknown_30;
	s_friend_task *task;          // 0x34
	byte unknown_38[8];
	s_message_task *request_by_name; // 0x40
	dword unknown_44;
};

#pragma pack(push, 2)
struct s_friend_data              // 0x56 bytes
{
	qword id;
	dword field_8;
	char name[0x14];              // 0xc
	qword field_20;
	qword session;                // 0x28
	dword title_id;               // 0x30
	byte unknown_34[0x56 - 0x34];
};
#pragma pack(pop)

struct c_events { long function_3bba92(long user); };

struct s_service_name { const char *service; dword method; dword path; dword unknown_0c[2]; };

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
	byte unknown_14d4[0x1580 - 0x14d4];
	c_events events;              // 0x1580
	byte unknown_1581[0x1840 - 0x1584];
	c_peer_list *peer_lists[4];   // 0x1840

	long function_3a666c(long user, s_message *message);
	void function_3a66cc(c_peer_list *list, long user, s_game_invite *message, void *task);
	void function_3a67ab(s_message_task *task, HRESULT result);
	HRESULT function_3a680e(s_message_task *task);
	HRESULT function_3a69a3(c_peer_list *list);
	HRESULT function_3a6ba5(c_peer_list *list, dword order, dword count, s_peer_data *out);
	HRESULT function_3a6f06(c_peer_list *list, long user, long removed, s_game_invite *message);
	void function_3a6f70(s_message_task *task);
	void function_3a6fb1(c_peer_list *list);
	HRESULT function_3a7074(c_peer_list *list);
	HRESULT function_3a7136(long service, dword request, dword size, dword expected_reply, dword reply_size, long user, s_draft *draft, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body);
	HRESULT function_3a71e3(long user, void *event, c_peer_list **out);
	HRESULT function_3a743d(long user, dword count, s_user_id *users, qword session, dword, s_draft *draft, void *event, s_message_task **out);
	HRESULT function_3a76ee(long user, s_game_invite *invite, long answer, void *event, s_message_task **out);

	s_user *function_3a0f6c();
	HRESULT function_3a5ce4(long type, long);
	HRESULT function_3a5d94(c_peer_list *list, dword order, dword count, s_user_id *users);
	HRESULT function_3a5e3f(c_peer_list *list);
	HRESULT function_3a5e69(const char *name, long user);
	HRESULT function_3a5ea6(s_peer_task *task);
	void function_3a5ecd(s_peer_task *task);
	HRESULT function_3a85d4(void *object, dword id, dword size, void *value, long, long);
	HRESULT function_3a88e3(long kind, long, long, long, long, long, long, s_draft **out);
	void function_3a89dd(s_draft *draft);
	HRESULT function_3a8a17(s_draft *draft, dword id, dword size, const void *value, long);
	HRESULT function_3a8cfa(s_draft *draft, dword id, dword size, void *value, long, long);
	void function_3a8ea5(long user, s_message **messages, dword *count);
	void function_3a8ec9(message_listener, details_listener, long user, c_peer_list *list);
	void function_3a8fac(message_listener, details_listener, long user, c_peer_list *list);
	qword function_3a9010(s_draft *draft);
	word function_3a901d(s_draft *draft);
	void function_3a9033(s_message_task *task);
	dword function_3a9044(s_draft *draft);
	void function_3a906b(s_message_task *task, dword length, void *out);
	HRESULT function_3a90cb(s_message_task *task);
	s_request_info *function_3a91fc(s_message_task *task);
	dword function_3a9208(void *task);
	HRESULT function_3a9212(s_message_task *task, dword **data, dword *size);
	HRESULT function_3a987c(const char *name, long user, s_draft *draft, dword count, const s_user_id *users);
	void function_3a9e2f(s_message_task *task);
	HRESULT function_3a9e34(s_message_task *task);
	HRESULT function_3aa83a(const char *service, HRESULT method, dword path, dword info_size, dword size, dword reply_size, long user, s_draft *draft, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body);
	HRESULT function_3ae672(s_peer_task *task);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b463b(void *event, void **out);
	HRESULT function_3b4cf9(long user, s_friend_data *);
	long function_3b53cb(long user);
	s_friend *function_3b5465(s_friend_list *list, qword id);
	void function_3b6ba0(s_friend_list *list, qword id, dword, dword);
	void function_3b6c6b(s_friend_list *list, qword id, qword session);
	void function_3b6ce2(s_friend_list *list);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c64d5(s_peer_task *task, HRESULT);
	void function_3c65ae(s_peer_task *task);
	void function_3c661e(s_peer_task *task, s_service_name *service, void *event);
	void function_3cf93f(long user, dword *names, dword count);
	dword function_3cfd65(void *address, long);
};

extern c_client *data_48480c;
extern s_service_name data_56af2c[];

HRESULT __stdcall function_3b46fc(long);
HRESULT __stdcall function_3b4722(long);
long __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();

// the named result keeps the three-way value of the byte compare
inline int compare_sessions(const void *a, const void *b) { int order = memcmp(a, b, 8); return order; }

// defined here too: the callers below rely on the registers it leaves alone
void c_peer_list::function_3a60ea(long slot)
{
	s_peer_group *group = slots[slot].group;
	s_peer *peer = slots[slot].peer;
	if (--group->count == 0)
		memset(&group->session, 0, 8);
	else if (peer->data.state.received_invite)
	{
		if (group->invites)
			group->invites--;
	}
}

HRESULT c_peer_list::function_3a6374()
{
	HRESULT result = 0;
	s_user *users = client->function_3a0f6c();
	if (stop_task->state == PEER_TASK_IDLE)
	{
		stop_task->body_size = 0x28;
		s_peer_request *body = stop_task->body;
		body->type = REQUEST_STOP_WATCHING;
		body->size = 8;
		body->user = user;
		body->id = users[user].id;
		if (client->function_3cfd65(body->address, 0) != 6)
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

HRESULT c_peer_list::function_3a641c()
{
	HRESULT result = 0;
	s_user *users = client->function_3a0f6c();
	if (news_task->state == PEER_TASK_IDLE)
	{
		news_task->body_size = 0x34;
		s_peer_request *body = news_task->body;
		body->type = REQUEST_PEER_NEWS;
		body->size = 0x14;
		body->user = user;
		body->id = users[user].id;
		body->kind = NEWS_OF_PEERS;
		body->field_2a = 0;
		body->most = MOST_PEERS;
		body->room = NEWS_ROOM;
		if (client->function_3cfd65(body->address, 0) != 6)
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

HRESULT c_peer_list::function_3a64d4(s_peer_entry *entry, const void *data)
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
							function_3a60ea(i);
						function_3a5fa9(i);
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

long c_client::function_3a666c(long user, s_message *message)
{
	s_message *messages;
	dword count;
	function_3a8ea5(user, &messages, &count);
	for (dword i = 0; i < count; i++)
		if (messages[i].sender == message->sender && messages[i].type == message->type && messages[i].number != message->number)
			return 0;
	return 1;
}

void c_client::function_3a66cc(c_peer_list *list, long, s_game_invite *in, void *task)
{
	s_message *message = (s_message *)in;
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
		if (message->type == MESSAGE_GAME_INVITE && SUCCEEDED(function_3a85d4(task, ATTRIBUTE_SESSION, 8, session, 0, 0)))
		{
			if (message->type == MESSAGE_GAME_INVITE && compare_sessions(session, &group->session) == 0)
			{
				if (!peer->data.state.received_invite)
					group->invites++;
				peer->data.state.received_invite = 1;
				peer->data.state.invite_accepted = 0;
				peer->data.state.invite_rejected = 0;
				list->changed = 1;
			}
		}
	}
}

void c_client::function_3a67ab(s_message_task *task, HRESULT result)
{
	s_request_info *info = function_3a91fc(task);
	dword user = function_3a9208(task);
	if (SUCCEEDED(result))
		result = TASK_DONE;
	else if (result == E_USER_EXISTS)
		result = FRIENDS_KNOWN_ALREADY;
	else if (result == E_NO_SUCH_USER)
		result = FRIENDS_NO_SUCH_USER;
	info->time = 0;
	info->result = result;
	states[user].request_by_name = 0;
	function_2d61cb(task->event);
}

HRESULT c_client::function_3a680e(s_message_task *task)
{
	s_request_info *info = function_3a91fc(task);
	HRESULT result = info->result;
	dword *data;
	dword size;
	if (result == 0)
	{
		result = function_3a9e34(task);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto failed;
		result = function_3a9212(task, &data, &size);
		if (FAILED(result))
			goto failed;
		if (info->expected_reply != 0)
		{
			if (size < 0x20)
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
			if (size < 0x24)
			{
				result = ONLINE_BAD_REPLY;
				goto failed;
			}
			result = data[8];
				break;
			case REPLY_ANSWER_RECRUIT:
			if (size < 0x24)
			{
				result = ONLINE_BAD_REPLY;
				goto failed;
			}
			result = data[8];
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
			result = TASK_DONE;
			goto failed;
		}
		info->result = TASK_DONE;
		result = 0;
	}
	else if (SUCCEEDED(result) && info->time != 0)
	{
		if (friends_task != 0)
		{
			result = function_3b065b(friends_task);
			if (FAILED(result))
				goto failed;
		}
		dword user = function_3a9208(task);
		if (states[user].task != 0)
		{
			result = function_3b065b(states[user].task);
			if (FAILED(result))
			{
failed:
				info->result = result;
				goto done;
			}
			if (result == TASK_NEWS)
				states[user].flags |= USER_FRIENDS_CHANGED;
		}
		if (info->time != 0)
		{
			if (function_3314b0() - info->time > 60000)
			{
				result = E_TIMEOUT;
				function_3a67ab(task, result);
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

HRESULT __stdcall function_3a695e(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	return data_48480c->function_3a5d94(list, order, count, users);
}

HRESULT __stdcall function_3a6969(c_peer_list *list)
{
	return data_48480c->function_3a5e3f(list);
}

void c_peer_pool::function_3a6974()
{
	memset(peers, 0, sizeof(peers));
	used = 0;
	for (dword i = 0; i < MOST_PEERS; i++)
		function_3a5d58(&peers[i]);
}

HRESULT c_client::function_3a69a3(c_peer_list *list)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (list->watch_task->state == PEER_TASK_IDLE && list->stop_task->state == PEER_TASK_IDLE)
	{
		if (list->wanted_count == 0)
			return list->function_3a6374();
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
				list->function_3a60ea(i);
				list->function_3a5f7c(i);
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
				result = list->function_3a5ef0(slot, i);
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
		result = list->function_3a6281();
		if (SUCCEEDED(result))
			list->submit_waiting = 0;
	}
	else
		list->submit_waiting = 1;
done:
	return result;
}

// an entry of the sorted list seen from its peer on: its own order stands in front
struct s_slot_view { s_peer *peer; s_peer_group *group; dword next_order; };

HRESULT c_client::function_3a6ba5(c_peer_list *list, dword order, dword count, s_peer_data *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	memset(out, 0, count * sizeof(s_peer_data));
	if (list->changed)
	{
		list->function_3a6264();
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

HRESULT c_peer_list::function_3a6cb6()
{
	s_peer_task *task = news_task;
	HRESULT result = task->result;
	qword received = task->received;
	if (SUCCEEDED(result))
	{
		s_peer_news *reply = &task->reply_data;
		if (received < 0x3e || received != reply->size + 0x20)
			goto bad;
		result = reply->result;
		if (FAILED(result))
		{
			result = ONLINE_UNEXPECTED;
			goto done;
		}
		client->function_3cf93f(user, reply->counters, reply->counter_count);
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
				function_3a64d4(entry, entry->data);
		}
		if (next != end)
bad:
			result = ONLINE_WRONG_SIZE;
	}
done:
	return result;
}

HRESULT c_peer_list::function_3a6dcf(long slot, long removed, s_game_invite *in)
{
	HRESULT result = 0;
	s_message *message = (s_message *)in;
	s_peer *peer = slots[slot].peer;
	s_peer_group *group = slots[slot].group;
	changed = 1;
	switch (message->type)
	{
	case MESSAGE_COMPETITION_REQUEST:
		if (removed)
		{
			if (client->function_3a666c(user, message))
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
			if (client->function_3a666c(user, message))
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
			if (client->function_3a666c(user, message))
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
			if (group->invites)
				group->invites--;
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
			if (client->function_3a666c(user, message))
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

HRESULT c_client::function_3a6f06(c_peer_list *list, long, long removed, s_game_invite *message)
{
	HRESULT result = 0;
	dword i;
	for (i = 0; i < list->slot_count; i++)
		if (list->slots[i].peer->data.id == message->id)
			break;
	if (i != list->slot_count)
		result = list->function_3a6dcf(i, removed, message);
	return result;
}

void c_client::function_3a6f70(s_message_task *task)
{
	s_request_info *info = function_3a91fc(task);
	if (info->time != 0)
		function_3a67ab(task, info->result);
	function_3a9e2f(task);
}

HRESULT __stdcall function_3a6f9b(c_peer_list *list)
{
	return data_48480c->function_3a69a3(list);
}

HRESULT __stdcall function_3a6fa6(c_peer_list *list, dword order, dword count, s_peer_data *peers)
{
	return data_48480c->function_3a6ba5(list, order, count, peers);
}

void c_client::function_3a6fb1(c_peer_list *list)
{
	if (list->titles_task != 0)
	{
		function_3b0670(list->titles_task);
		list->titles_task = 0;
	}
	if (list->watch_task != 0)
	{
		function_3c65ae(list->watch_task);
		list->watch_task = 0;
	}
	if (list->news_task != 0)
	{
		function_3c65ae(list->news_task);
		list->news_task = 0;
	}
	if (list->watching != 0)
	{
		if (SUCCEEDED(list->function_3a6374()))
		{
			dword start = function_3314b0();
			HRESULT result;
			do
			{
				result = function_3b065b(list->stop_task);
				if (function_3314b0() - start > 5000)
					break;
			}
			while (result == 0);
		}
	}
	if (list->stop_task != 0)
	{
		function_3c65ae(list->stop_task);
		list->stop_task = 0;
	}
	function_3a8fac(&c_client::function_3a6f06, &c_client::function_3a66cc, list->user, list);
	peer_lists[list->user] = 0;
	function_3c20d2(list, 0x808e);
}

HRESULT c_client::function_3a7074(c_peer_list *list)
{
	HRESULT result = list->changed ? TASK_NEWS : 0;
	HRESULT status;
	if (list->titles_task != 0 && function_3b065b(list->titles_task) == TASK_NEWS)
		result = TASK_NEWS;
	if (list->submit_waiting)
	{
		status = function_3a69a3(list);
		if (FAILED(status))
			goto failed;
	}
	if (list->watch_task->state != PEER_TASK_IDLE)
	{
		status = function_3b065b(list->watch_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->stop_task->state != PEER_TASK_IDLE)
	{
		status = function_3b065b(list->stop_task);
		if (FAILED(status))
			goto failed;
	}
	if (list->news_task->state != PEER_TASK_IDLE)
	{
		status = function_3b065b(list->news_task);
		if (status != 0)
		{
			if (FAILED(status))
				goto failed;
			status = list->function_3a6cb6();
			if (FAILED(status))
				goto failed;
			result = TASK_NEWS;
		}
	}
	if (events.function_3bba92(list->user))
	{
		status = list->function_3a641c();
		if (FAILED(status))
failed:
			result = status;
	}
	return result;
}

HRESULT c_client::function_3a7136(long service, dword request, dword size, dword expected_reply, dword reply_size, long user, s_draft *draft, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body)
{
	HRESULT result = function_3aa83a(data_56af2c[service].service, function_3a5ce4(service, request), data_56af2c[service].path, 0xc, size, reply_size, user, draft, &c_client::function_3a680e, &c_client::function_3a6f70, event, task, info, body);
	if (SUCCEEDED(result))
	{
		(*body)->type = request;
		(*body)->size = size - 0x20;
		(*body)->sequence = sequence++;
		function_3cfd65((*body)->address, 0);
		(*info)->result = 0;
		(*info)->expected_reply = expected_reply;
		(*info)->time = 0;
	}
	return result;
}

HRESULT c_client::function_3a71e3(long user, void *event, c_peer_list **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	c_peer_list *list = 0;
	HRESULT result = function_3a5e69("XOnlinePresenceInit", user);
	if (FAILED(result))
		goto done;
	function_3a0f6c();
	list = (c_peer_list *)function_3c20a0(sizeof(c_peer_list), 0x808e);
	if (list == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	function_3b064a(list);
	list->run = &c_client::function_3a7074;
	list->cleanup = &c_client::function_3a6fb1;
	list->user = user;
	list->pool.function_3a6974();

	s_peer_task *task;
	task = list->watch_task = (s_peer_task *)function_3c20a0(sizeof(s_peer_task), 0x809c);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	function_3c661e(task, &data_56af2c[SERVICE_PRESENCE], event);
	function_3c64d5(task, function_3b46fc(REQUEST_WATCH_PEERS));
	task->run = &c_client::function_3ae672;
	task->release = &c_client::function_3a5ecd;
	task->tag = 0x809c;
	task->state = PEER_TASK_IDLE;
	task->body_size = 0x1f6a;
	task->body = (s_peer_request *)function_3c20a0(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	task = list->stop_task = (s_peer_task *)function_3c20a0(sizeof(s_peer_task), 0x809d);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	function_3c661e(task, &data_56af2c[SERVICE_PRESENCE], event);
	function_3c64d5(task, function_3b46fc(REQUEST_STOP_WATCHING));
	task->run = &c_client::function_3ae672;
	task->release = &c_client::function_3a5ecd;
	task->tag = 0x809d;
	task->state = PEER_TASK_IDLE;
	task->body_size = 0x28;
	task->body = (s_peer_request *)function_3c20a0(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	task = list->news_task = (s_peer_task *)function_3c20a0(0x1a50, 0x809e);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	function_3c661e(task, &data_56af2c[SERVICE_NOTIFICATION], event);
	function_3c64d5(task, function_3b4722(REQUEST_PEER_NEWS));
	task->run = &c_client::function_3a5ea6;
	task->release = &c_client::function_3a5ecd;
	task->tag = 0x809e;
	task->state = PEER_TASK_IDLE;
	task->body_size = 0x34;
	task->body = (s_peer_request *)function_3c20a0(task->body_size, 0x8f);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = function_3b463b(event, &list->titles_task);
	if (FAILED(result))
		goto done;
	list->client = this;
	*out = list;
	peer_lists[user] = list;
	function_3a8ec9(&c_client::function_3a6f06, &c_client::function_3a66cc, user, list);
done:
	if (FAILED(result))
	{
		if (list != 0)
			function_3a6fb1(list);
	}
	return result;
}

HRESULT c_client::function_3a743d(long user, dword count, s_user_id *targets, qword session, dword, s_draft *draft, void *event, s_message_task **out)
{
	s_game_invite_request *body;
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	s_draft *own_draft = 0;
	s_request_info *info;
	qword given_session;
	dword length;
	*out = 0;
	result = function_3a5e69("XOnlineGameInviteSend", user);
	if (SUCCEEDED(result))
	{
		if (draft != 0)
		{
			if (function_3a8cfa(draft, ATTRIBUTE_SESSION, 8, &given_session, 0, 0) != MESSAGES_NO_ATTRIBUTE)
				goto check;
			if (function_3a901d(draft) < 1)
			{
				result = ONLINE_WRONG_SIZE;
				goto done;
			}
		}
		else
		{
			result = function_3a88e3(MESSAGE_GAME_INVITE, 1, 8, 0, 0, 0, 0, &own_draft);
			if (FAILED(result))
				goto done;
			draft = own_draft;
		}
		result = function_3a8a17(draft, ATTRIBUTE_SESSION, 8, &session, 0);
		if (FAILED(result))
			goto done;
check:
		result = function_3a987c("XOnlineGameInviteSend", user, draft, count, targets);
		if (FAILED(result))
			goto done;
		length = function_3a9044(draft);
		result = function_3a7136(SERVICE_PRESENCE, REQUEST_GAME_INVITE, (word)length + count * 8 + 0x3c, 0, 0x100, user, draft, event, &task, &info, &body);
		if (FAILED(result))
			goto done;
		body->user_id = online_users[user].id;
		body->target = function_3a9010(draft);
		body->title_id = title_id;
		body->flags = function_3a9208(draft);
		body->count = (word)count;
		body->draft_size = (word)length;
		qword *ids = body->targets;
		dword i;
		for (i = 0; i < count; i++)
			*ids++ = targets[i].id;
		function_3a906b(task, (word)length, ids);
		result = function_3a90cb(task);
		if (FAILED(result))
			goto done;
		if (own_draft != 0)
		{
			function_3a9033(task);
			own_draft = 0;
		}
		states[user].last_session = session;
		if (friends_task != 0 && function_3b53cb(user))
		{
			for (i = 0; i < count; i++)
			{
				s_friend *found = function_3b5465(states[user].friends, targets[i].id);
				if (found != 0 && found->version != -1 && !found->request)
					function_3b6ba0(states[user].friends, targets[i].id, FRIEND_ANSWERED_INVITE, FRIEND_SENT_INVITE);
			}
			states[user].flags |= USER_FRIENDS_CHANGED;
			function_2d61cb(states[user].task->event);
		}
		*out = task;
		task = 0;
	}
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

HRESULT c_client::function_3a76ee(long user, s_game_invite *invite, long answer, void *event, s_message_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_message_task *task = 0;
	*out = 0;
	result = function_3a5e69("XOnlineGameInviteAnswer", user);
	if (FAILED(result))
		goto done;
	s_request_info *info;
	s_game_invite_request *body;
	result = function_3a7136(SERVICE_PRESENCE, REQUEST_ANSWER_INVITE, 0x3a, 0, 0x100, user, 0, event, &task, &info, &body);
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
			s_friend_data entry;
			memset(&entry, 0, sizeof(entry));
			entry.id = invite->id;
			strncpy(entry.name, invite->name, 15);
			entry.title_id = invite->title_id;
			entry.session = invite->session;
			entry.field_20 = invite->field_28;
			result = function_3b4cf9(user, &entry);
			if (FAILED(result))
				goto done;
		}
	}
	else
		body->count = INVITE_NO;
	result = function_3a90cb(task);
	if (FAILED(result))
		goto done;
	if (friends_task != 0 && function_3b53cb(user))
	{
		function_3b6c6b(states[user].friends, invite->id, invite->session);
		if (answer == INVITE_YES)
			function_3b6ce2(states[user].friends);
		states[user].flags |= USER_FRIENDS_CHANGED;
		function_2d61cb(states[user].task->event);
	}
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3a6f70(task);
	return result;
}
#pragma pack(pop)
