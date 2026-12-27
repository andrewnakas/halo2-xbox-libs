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

	void add_free(s_peer *peer);
	void reset();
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

	HRESULT fill_slot(long slot, long name);
	void free_slot(long slot);
	HRESULT join_group(long slot);
	void leave_group(long slot);
	void sort();
	HRESULT prepare_request();
	HRESULT prepare_stop_request();
	HRESULT prepare_news_request();
	HRESULT update_peer(s_peer_entry *entry, const void *data);
	HRESULT read_news();
	HRESULT apply_message(long slot, long removed, s_game_invite *message);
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

struct c_events { long events_peer_news_wait(long user); };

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

	long messages_is_only_one(long user, s_message *message);
	void presence_invite_details(c_peer_list *list, long user, s_game_invite *message, void *task);
	void friends_request_by_name_done(s_message_task *task, HRESULT result);
	HRESULT message_request_step(s_message_task *task);
	HRESULT presence_submit(c_peer_list *list);
	HRESULT presence_get_latest(c_peer_list *list, dword order, dword count, s_peer_data *out);
	HRESULT presence_message_changed(c_peer_list *list, long user, long removed, s_game_invite *message);
	void message_request_close(s_message_task *task);
	void presence_close(c_peer_list *list);
	HRESULT presence_step(c_peer_list *list);
	HRESULT message_request_new(long service, dword request, dword size, dword expected_reply, dword reply_size, long user, s_draft *draft, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body);
	HRESULT presence_start(long user, void *event, c_peer_list **out);
	HRESULT game_invite_send(long user, dword count, s_user_id *users, qword session, dword, s_draft *draft, void *event, s_message_task **out);
	HRESULT game_invite_answer(long user, s_game_invite *invite, long answer, void *event, s_message_task **out);

	s_user *logon_get_users();
	HRESULT message_get_method(long type, long);
	HRESULT presence_add_names(c_peer_list *list, dword order, dword count, s_user_id *users);
	HRESULT presence_clear_names(c_peer_list *list);
	HRESULT logon_check_user(const char *name, long user);
	HRESULT notification_continue(s_peer_task *task);
	void presence_free_body(s_peer_task *task);
	HRESULT messages_get_attribute(void *object, dword id, dword size, void *value, long, long);
	HRESULT messages_draft_new(long kind, long, long, long, long, long, long, s_draft **out);
	void messages_draft_free(s_draft *draft);
	HRESULT messages_draft_set(s_draft *draft, dword id, dword size, const void *value, long);
	HRESULT messages_draft_get(s_draft *draft, dword id, dword size, void *value, long, long);
	void messages_get_list(long user, s_message **messages, dword *count);
	void messages_add_listener(message_listener, details_listener, long user, c_peer_list *list);
	void messages_remove_listener(message_listener, details_listener, long user, c_peer_list *list);
	qword messages_draft_get_context(s_draft *draft);
	word messages_draft_free_places(s_draft *draft);
	void messages_draft_hand_over(s_message_task *task);
	dword messages_draft_size(s_draft *draft);
	void messages_draft_write(s_message_task *task, dword length, void *out);
	HRESULT message_task_send(s_message_task *task);
	s_request_info *message_task_get_info(s_message_task *task);
	dword message_task_get_user(void *task);
	HRESULT message_task_get_reply(s_message_task *task, dword **data, dword *size);
	HRESULT messages_check_nothing(const char *name, long user, s_draft *draft, dword count, const s_user_id *users);
	void message_task_close_carrier(s_message_task *task);
	HRESULT message_task_step_carrier(s_message_task *task);
	HRESULT message_task_new_carrier(const char *service, HRESULT method, dword path, dword info_size, dword size, dword reply_size, long user, s_draft *draft, message_task_step run, message_task_cleanup cleanup, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body);
	HRESULT teams_request_step(s_peer_task *task);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT title_names_start(void *event, void **out);
	HRESULT friends_save_invitation(long user, s_friend_data *);
	long friends_task_exists(long user);
	s_friend *friends_find(s_friend_list *list, qword id);
	void friends_change_marks(s_friend_list *list, qword id, dword, dword);
	void friends_clear_invitation(s_friend_list *list, qword id, qword session);
	void friends_forget_our_invitations(s_friend_list *list);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	void service_task_set_method(s_peer_task *task, HRESULT);
	void service_task_close(s_peer_task *task);
	void service_task_init(s_peer_task *task, s_service_name *service, void *event);
	void function_3cf93f(long user, dword *names, dword count);
	dword function_3cfd65(void *address, long);
};

extern c_client *g_online_client;
extern s_service_name g_online_message_services[];

HRESULT __stdcall online_presence_method(long);
HRESULT __stdcall online_notification_method(long);
long __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();

// the named result keeps the three-way value of the byte compare
inline int compare_sessions(const void *a, const void *b) { int order = memcmp(a, b, 8); return order; }

// defined here too: the callers below rely on the registers it leaves alone
// @retail 0x3a60ea
void c_peer_list::leave_group(long slot)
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

// Fills in the request that tells the server to watch nobody any more; an error without a gateway.
// @retail 0x3a6374
HRESULT c_peer_list::prepare_stop_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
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

// Fills in the request for news about the watched players, unless the last one still runs.
// @retail 0x3a641c
HRESULT c_peer_list::prepare_news_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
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
void c_client::presence_invite_details(c_peer_list *list, long, s_game_invite *in, void *task)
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
		if (message->type == MESSAGE_GAME_INVITE && SUCCEEDED(messages_get_attribute(task, ATTRIBUTE_SESSION, 8, session, 0, 0)))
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

// Ends the waiting of a friend request by name. The errors "exists" and "no such user" of the server get their public codes.
// @retail 0x3a67ab
void c_client::friends_request_by_name_done(s_message_task *task, HRESULT result)
{
	s_request_info *info = message_task_get_info(task);
	dword user = message_task_get_user(task);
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

// Continues a request that carries a message and checks the reply. A friend request by name then waits up to 60 s until the
// friends service knows the result.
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
			result = task_continue(friends_task);
			if (FAILED(result))
				goto failed;
		}
		dword user = message_task_get_user(task);
		if (states[user].task != 0)
		{
			result = task_continue(states[user].task);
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

// an entry of the sorted list seen from its peer on: its own order stands in front
struct s_slot_view { s_peer *peer; s_peer_group *group; dword next_order; };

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
HRESULT c_peer_list::apply_message(long slot, long removed, s_game_invite *in)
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
HRESULT c_client::presence_message_changed(c_peer_list *list, long, long removed, s_game_invite *message)
{
	HRESULT result = 0;
	dword i;
	for (i = 0; i < list->slot_count; i++)
		if (list->slots[i].peer->data.id == message->id)
			break;
	if (i != list->slot_count)
		result = list->apply_message(i, removed, message);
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
	messages_remove_listener(&c_client::presence_message_changed, &c_client::presence_invite_details, list->user, list);
	peer_lists[list->user] = 0;
	memory_free(list, 0x808e);
}

// Continues the requests of the list. Tells the title if there is something new, and asks for the news when the counters of the
// user show that there are some.
// @retail 0x3a7074
HRESULT c_client::presence_step(c_peer_list *list)
{
	HRESULT result = list->changed ? TASK_NEWS : 0;
	HRESULT status;
	if (list->titles_task != 0 && task_continue(list->titles_task) == TASK_NEWS)
		result = TASK_NEWS;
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
			result = TASK_NEWS;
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

// Makes a request to one of the services in the table, with the head filled in and room for a reply. The caller adds the rest.
// @retail 0x3a7136
HRESULT c_client::message_request_new(long service, dword request, dword size, dword expected_reply, dword reply_size, long user, s_draft *draft, void *event, s_message_task **task, s_request_info **info, s_game_invite_request **body)
{
	HRESULT result = message_task_new_carrier(g_online_message_services[service].service, message_get_method(service, request), g_online_message_services[service].path, 0xc, size, reply_size, user, draft, &c_client::message_request_step, &c_client::message_request_close, event, task, info, body);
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
	service_task_init(task, &g_online_message_services[SERVICE_PRESENCE], event);
	service_task_set_method(task, online_presence_method(REQUEST_WATCH_PEERS));
	task->run = &c_client::teams_request_step;
	task->release = &c_client::presence_free_body;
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
	service_task_init(task, &g_online_message_services[SERVICE_PRESENCE], event);
	service_task_set_method(task, online_presence_method(REQUEST_STOP_WATCHING));
	task->run = &c_client::teams_request_step;
	task->release = &c_client::presence_free_body;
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
	service_task_init(task, &g_online_message_services[SERVICE_NOTIFICATION], event);
	service_task_set_method(task, online_notification_method(REQUEST_PEER_NEWS));
	task->run = &c_client::notification_continue;
	task->release = &c_client::presence_free_body;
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
	messages_add_listener(&c_client::presence_message_changed, &c_client::presence_invite_details, user, list);
done:
	if (FAILED(result))
	{
		if (list != 0)
			presence_close(list);
	}
	return result;
}

// Invites users to a session. The session becomes an attribute of the message if the caller has not set it.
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
	dword length;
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
			result = messages_draft_new(MESSAGE_GAME_INVITE, 1, 8, 0, 0, 0, 0, &own_draft);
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
		result = message_request_new(SERVICE_PRESENCE, REQUEST_GAME_INVITE, (word)length + count * 8 + 0x3c, 0, 0x100, user, draft, event, &task, &info, &body);
		if (FAILED(result))
			goto done;
		body->user_id = online_users[user].id;
		body->target = messages_draft_get_context(draft);
		body->title_id = title_id;
		body->flags = message_task_get_user(draft);
		body->count = (word)count;
		body->draft_size = (word)length;
		qword *ids = body->targets;
		dword i;
		for (i = 0; i < count; i++)
			*ids++ = targets[i].id;
		messages_draft_write(task, (word)length, ids);
		result = message_task_send(task);
		if (FAILED(result))
			goto done;
		if (own_draft != 0)
		{
			messages_draft_hand_over(task);
			own_draft = 0;
		}
		states[user].last_session = session;
		if (friends_task != 0 && friends_task_exists(user))
		{
			for (i = 0; i < count; i++)
			{
				s_friend *found = friends_find(states[user].friends, targets[i].id);
				if (found != 0 && found->version != -1 && !found->request)
					friends_change_marks(states[user].friends, targets[i].id, FRIEND_ANSWERED_INVITE, FRIEND_SENT_INVITE);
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
		messages_draft_free(own_draft);
		own_draft = 0;
	}
	if (task != 0)
		message_request_close(task);
	return result;
}

// Answers an invitation. An invitation to another title that is accepted is saved for the start of that title.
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
	result = message_request_new(SERVICE_PRESENCE, REQUEST_ANSWER_INVITE, 0x3a, 0, 0x100, user, 0, event, &task, &info, &body);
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
		friends_clear_invitation(states[user].friends, invite->id, invite->session);
		if (answer == INVITE_YES)
			friends_forget_our_invitations(states[user].friends);
		states[user].flags |= USER_FRIENDS_CHANGED;
		function_2d61cb(states[user].task->event);
	}
	*out = task;
	task = 0;
done:
	if (task != 0)
		message_request_close(task);
	return result;
}
#pragma pack(pop)
