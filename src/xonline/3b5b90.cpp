// Online library: the friends list, everything from the start of the service to its end. Blocking and unblocking a user, the tasks that
// keep the list of blocked users in a file, the order of the friends (comparing, sorting, moving one entry), changing single
// entries, removing, answering and inviting friends, the task that fetches the lists of all users, the news about friends, the task
// of one user, and the functions that create these tasks. The small functions at the top belong to the file before this one; the
// compiler has to see them (they keep registers, write nothing, and do not keep pointers), so the three chunks stand together here.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	unsigned int strlen(const char *);
	int __cdecl _stricmp(const char *, const char *);
}

#define E_FAIL 0x80004005
#define E_OUTOFMEMORY 0x8007000e
#define E_INVALIDARG 0x80070057
#define HTTP_OK 200
#define ONLINE_DONE 0x1500f0                 // the task is finished
#define ONLINE_NEWS 0x1500f1                 // there is something new for the title; the task goes on
#define ONLINE_IDLE 0x1500f2                 // nothing to do for now; the task goes on
#define ONLINE_E_BAD_PACKET 0x80150001       // sizes or counts in the server's data do not fit
#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started
#define ONLINE_E_BAD_REPLY 0x80150007
#define FRIENDS_E_OWN_REQUEST 0x80152004     // the user has asked himself and cannot answer
#define FRIENDS_E_NOT_FOUND 0x80152008       // not in the list of friends
#define FRIENDS_E_SELF 0x8015200a            // a user wants to block himself
#define FRIENDS_E_SAME_TITLE 0x8015200b      // the friend plays this title: nothing to keep for another one
#define FRIENDS_E_NOT_STARTED 0x8015200c     // the task for friends or for blocked users does not run

// results for a user in the reply with the lists; with all three the list of messages is read again
#define REPLY_USER_ERROR 0x80151200          // becomes the result of the user
#define REPLY_USER_NOTE 0x1512f0             // the same
#define REPLY_FETCH_MESSAGES 0x1512f1        // nothing else

#define NAME_SIZE 0x10
#define PRESENCE_SIZE 0x20
#define MOST_FRIENDS 100
#define MOST_BLOCKED 250
#define REQUEST_TIMEOUT 30000                // ms
#define RETRY_TIME 30000                     // ms after a failure
#define ANSWER_ROOM 0x100                    // for the head of an answer
#define LISTS_REPLY_SIZE 0x128c              // head, 100 friends with their names, 250 blocked users
#define TEST_TITLE 0x4d2                     // counts as another title even for itself

// messages to the presence server
#define MESSAGE_HEAD 0x20                    // size of the head, which is not counted in the size of a message
#define MESSAGE_REMOVE_FRIEND 0x3ed
#define MESSAGE_ACCEPT_FRIEND 0x3ee
#define MESSAGE_REFUSE_FRIEND 0x3ef
#define MESSAGE_BLOCK 0x3f0
#define MESSAGE_UNBLOCK 0x3f1
#define MESSAGE_WITHDRAW_INVITATIONS 0x3f3
#define MESSAGE_ANSWER_INVITATION 0x3f4
#define MESSAGE_LEAVE 0x400                  // a user is gone
#define MESSAGE_FETCH_LISTS 0x401
#define MESSAGE_0407 0x407
#define MESSAGE_WATCH_PEERS 0x412
#define MESSAGE_STOP_WATCHING 0x413

// tags of the memory blocks
#define FRIENDS_TASK_TAG 0x1f
#define FRIENDS_BODY_TAG 0x20
#define FRIENDS_LIST_TAG 0x2033
#define BLOCK_LIST_TAG 0x2034
#define OPEN_REQUEST_TAG 0x8021
#define BLOCK_CHANGE_TAG 0x8035
#define MESSAGE_LIST_TAG 0x8092
#define TEAM_TAG 0x80a6

// s_friends_task.kind
#define FRIENDS_TASK_REQUEST 0               // waits for one request; nothing makes it
#define FRIENDS_TASK_LISTS 1                 // fetches the lists of all users after the logon
#define FRIENDS_TASK_SENDER 2                // owns the messages under way
#define FRIENDS_TASK_OF_USER 3               // keeps the list of one user up to date
#define FRIENDS_TASK_BLOCK_LIST 4            // brings changes of the lists of blocked users into the file
#define FRIENDS_TASK_GET_BLOCKED 5           // reads the list of blocked users for the title

// s_friends_task.state
#define FRIENDS_STATE_OPEN 0                 // the file has to be opened
#define FRIENDS_STATE_FIND 1                 // when it is open the record is looked for
#define FRIENDS_STATE_FOUND 2                // when the record is there it is used
#define FRIENDS_STATE_CLOSE 3                // waits until the file is closed
#define FRIENDS_STATE_REPLY 4                // waits for the lists from the server
#define FRIENDS_STATE_RUNNING 5              // takes news about friends
#define FRIENDS_STATE_STOP 6                 // the title wants to end the task: one request may still end
#define FRIENDS_STATE_IDLE 7                 // waits for a change of the blocked users
#define FRIENDS_STATE_SAVE_OPEN 8            // the file has to be opened for saving
#define FRIENDS_STATE_SAVE 9
#define FRIENDS_STATE_SAVED 10               // when the list is stored: the next one, or the file is closed
#define FRIENDS_STATE_SAVE_CLOSE 11
#define FRIENDS_STATE_DONE 12

// s_player.flags
#define PLAYER_LISTS_FETCHED 1
#define PLAYER_NEW 2                         // the states in the list of friends are of an earlier logon
#define PLAYER_INVITES_OVER 4                // the user's invitations were withdrawn while no friends task ran
#define PLAYER_FRIENDS_CHANGED 8             // the title has to be told
#define PLAYER_BUSY 0x10                     // the task of the user is not in its steady state
#define PLAYER_NEWS_FETCHED 0x20             // no changes of the list wait at the server any more
#define PLAYER_READ_MESSAGES 0x40            // the list of messages has to be read from the server
#define PLAYER_MESSAGES_LOADING 0x80         // it is not complete yet

// s_friend_entry.state
#define FRIEND_ONLINE 1
#define FRIEND_HIDDEN 4                      // on, but wants to look as if not
#define FRIEND_SENT_INVITE 0x4000000         // the user has invited the friend
#define FRIEND_INVITED_US 0x8000000          // an invitation of the friend is open
#define FRIEND_ACCEPTED 0x10000000           // the friend's answer to the user's invitation
#define FRIEND_REFUSED 0x20000000
#define FRIEND_ASKED_BY_US 0x40000000        // friendship asked for by the user
#define FRIEND_ASKS_US 0x80000000            // or by the other one
#define FRIEND_OUR_INVITE_BITS 0x34000000    // the user's invitation and its answer
#define FRIEND_INVITE_BITS 0x3c000000
#define FRIEND_REQUEST_BITS 0xc0000000
#define FRIEND_OWN_BITS 0xfc000000           // kept here; the server sends the others with the friend's state

#define FRIEND_NO_VERSION -1                 // being removed, or known only from news about his state
#define FRIEND_NO_VERSION_2 -2               // handled the same; nothing here sets it
#define LIST_NOT_CHANGED -1                  // the version of a list that need not be stored

#define GUEST_NUMBER 3                       // in the flags of a user

// kinds of news about friends
#define NEWS_LIST_0 0                        // both are changes of the list
#define NEWS_LIST_1 1
#define NEWS_STATES 2
#define NEWS_INVITATIONS 3
#define NEWS_ANSWERS 4                       // to the user's invitations

// kinds of changes of the list
#define CHANGE_NOTHING 0
#define CHANGE_ASKED_BY_US 1                 // the user's request has arrived, or has failed
#define CHANGE_ASKS_US 2
#define CHANGE_FRIEND 3
#define CHANGE_REMOVED_4 4                   // both take the friend out of the list
#define CHANGE_REMOVED_5 5

// answers to a friend request and to an invitation
#define REQUEST_NO 0
#define REQUEST_YES 1
#define REQUEST_BLOCK 2                      // no, and never again
#define INVITE_NO 0
#define INVITE_YES 1
#define INVITE_REMOVE 2                      // takes the friend out of the list
#define MESSAGE_GAME_INVITE 3                // type of a message

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };
struct s_random_key { dword words[4]; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // low two bits: guest number
	char name[0x60];              // 0xc
	HRESULT result;               // 0x6c
};

struct s_friend_entry             // 0x74 bytes; the game reads the first 0x56, s_friend
{
	qword id;
	dword id_flags;               // 0x8
	char name[NAME_SIZE];         // 0xc
	dword state;                  // 0x1c: FRIEND_..
	qword field_20;
	qword session;                // 0x28: the friend is in it
	dword title_id;               // 0x30: what the friend plays
	byte presence_size;           // 0x34
	byte presence[PRESENCE_SIZE]; // 0x35: from the friend's title
	byte unknown_55[0x68 - 0x55];
	qword invited_session;        // 0x68: to which the friend has invited
	dword version;                // 0x70: of the list when the entry last changed, or FRIEND_NO_VERSION
};

struct s_friends_list
{
	qword user_id;
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];
	s_friend_entry entries[MOST_FRIENDS]; // 0x30
};

struct s_blocked { qword id; dword id_flags; dword unknown_0c; };

struct s_block_list
{
	qword user_id;
	dword version;                // 0x8
	word count;                   // 0xc
	byte unknown_0e[0x30 - 0xe];
	s_blocked entries[MOST_BLOCKED]; // 0x30
};

#pragma pack(push, 1)
struct s_reply_friend             // one friend in the reply of the server
{
	qword id;
	word name_size;               // 0x8
	byte kind;                    // 0xa: 0 a friend, 1 asked by the user, 2 has asked the user
};

struct s_friend { qword id; byte unknown_08[0x56 - 8]; };
#pragma pack(pop)

struct s_change                   // 0x18 bytes: a user to block or to unblock
{
	long block;
	dword unknown_04;
	qword id;                     // 0x8
	s_change *next;               // 0x10: they wait for the task that has the file
	dword unknown_14;
};

struct s_query                    // 0x14 bytes: looks for a record in a file
{
	dword found;
	dword more;                   // 0x4: the record has to be read from the disk
	void *key;                    // 0x8
	dword size;                   // 0xc
	void *data;                   // 0x10
};

struct __single_inheritance c_client;
struct s_friends_task;
typedef HRESULT (c_client::*task_callback)(s_friends_task *);
typedef void (c_client::*task_release)(s_friends_task *);

struct s_lists_body;
struct s_friends_message;

struct s_open_request             // 0x10 bytes: a message under way
{
	void *request;
	s_open_request *next;         // 0x4
	s_friends_message *body;      // 0x8
	dword on_heap;                // 0xc: this and the body are from the heap of the library
};

struct s_friends_task             // 0x64 bytes
{
	task_callback run;
	task_release cleanup;
	void *event;                  // 0x8
	dword kind;                   // 0xc: FRIENDS_TASK_..
	dword state;                  // 0x10: FRIENDS_STATE_..
	long player;                  // 0x14
	s_open_request *requests;     // 0x18
	s_query query;                // 0x1c
	s_block_list *list;           // 0x30: a list on its way to or from a file; also one of friends
	dword failed_at;              // 0x34: time of the last failure
	dword copy;                   // 0x38: used by the task of kind 0 only
	s_user *users;                // 0x3c: those of the logon
	s_lists_body *body;           // 0x40
	dword body_size;              // 0x44
	void *answer;                 // 0x48
	dword answer_size;            // 0x4c
	void *out;                    // 0x50: where the caller wants the blocked users
	union
	{
		dword *out_count;         // 0x54
		long event_number;        // under it the event is told about news
	};
	dword friends_open;           // 0x58: this task has opened the file
	dword blocked_open;           // 0x5c
	void *title_names_task;       // 0x60
};

struct s_leave_body               // 0x28 bytes: tells the server that a user is gone
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
};

struct s_leave_task;
struct s_leave_task               // 0x1c bytes
{
	HRESULT (c_client::*run)(s_leave_task *);
	void (c_client::*cleanup)(s_leave_task *);
	void *event;                  // 0x8
	s_friends_task *lists_task;   // 0xc: fetches the lists of the new users
	void *request;                // 0x10
	s_leave_body *body;           // 0x14
	dword count;                  // 0x18: users who are gone
};

struct s_message_list             // 0x1988 bytes
{
	void *task;                   // the request for messages under way
	void *unknown_04;
	long event_number;            // 0x8
	byte unknown_0c[0x1988 - 0xc];
};

struct s_message { qword sender; byte unknown_08[0x24 - 8]; byte type; };

struct s_player                   // 0x48 bytes
{
	qword id;
	dword sequence;               // 0x8: of the last question for the lists
	union
	{
		dword flags;              // 0xc: PLAYER_..
		struct { dword other_flags : 4; dword busy : 1; };   // busy = PLAYER_BUSY
	};
	dword state;                  // 0x10
	qword session;                // 0x14
	qword last_session;           // 0x1c: the invitations of the user are for it
	dword unknown_24;
	s_change *changes;            // 0x28: users to block or to unblock in the file
	s_friends_list *friends;      // 0x2c
	s_block_list *blocked;        // 0x30
	s_friends_task *task;         // 0x34
	s_message_list *messages;     // 0x38
	void *team;                   // 0x3c: what is known about the teams of the user
	void *request_by_name;        // 0x40: task of a friend request that waits for its answer
	dword unknown_44;
};

#pragma pack(push, 2)
struct s_friends_message          // a request
{
	dword message;
	dword size;                   // 0x4: of the part behind the address
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
	union
	{
		struct
		{
			qword target;         // 0x28
			union
			{
				dword block;      // 0x30: with a refusal: block the user, too
				struct { qword target_session; word accepted; };
			};
		};
		struct { qword session; word count; qword targets[1]; };
	};
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_lists_body               // asks for the lists of a user; the name follows
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
	word name_size;               // 0x28
	byte own_address[0x24];       // 0x2a
	dword random_id_0;            // 0x4e
	dword random_id_1;            // 0x52
	s_random_key random_key;      // 0x56
	dword friends_version;        // 0x66
	dword blocked_version;        // 0x6a
	byte unknown_6e[8];
	dword title_id;               // 0x76
	byte unknown_7a[0x98 - 0x7a];
};

struct s_lists_reply              // the lists of one user
{
	dword message;
	dword size;                   // 0x4: of the part behind the address
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	HRESULT result;               // 0x20
	dword friends_version;        // 0x24
	word friend_count;            // 0x28
	dword blocked_version;        // 0x2a
	word blocked_count;           // 0x2e
	byte data[1];                 // 0x30
};

struct s_notice                   // 0x3e bytes: news about the friends of a user
{
	dword message;
	dword size;                   // 0x4
	dword sequence;               // 0x8
	byte address[0x14];           // 0xc
	qword user_id;                // 0x20
	word kind;                    // 0x28: NEWS_..
	HRESULT result;               // 0x2a
	byte unknown_2e[6];
	word entry_count;             // 0x34
	dword unknown_36;
	dword counter_count;          // 0x3a
};                                // the counters follow, then the entries

struct s_entry_header { dword unknown_00; word size; };

struct s_change_entry             // a change of the list of friends
{
	dword version;
	qword id;                     // 0x4
	word kind;                    // 0xc: CHANGE_..
	HRESULT result;               // 0xe
	word name_size;               // 0x12
	char name[1];                 // 0x14
};

struct s_state_entry              // what a friend does; two blobs at the end
{
	qword id;
	dword title_id;               // 0x8
	dword state;                  // 0xc
	qword session;                // 0x10
	word first_size;              // 0x18
	word second_size;             // 0x1a
	byte data[1];                 // 0x1c
};

struct s_invite_entry             // 0x1c bytes: a friend invites the user
{
	qword id;
	qword session;                // 0x8
	dword title_id;               // 0x10
	qword field_14;
};

struct s_answer_entry { qword id; byte unknown_08[0x10]; word accepted; };   // 0x1a bytes
#pragma pack(pop)

typedef HRESULT (c_client::*add_callback)(void *, long player, long removed, s_message *message);

struct s_player_events { dword loading; byte unknown_04[0xb0 - 4]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0xd0 - 8];
	s_user *online_users;         // 0xd0
	byte unknown_d4[0x6b8 - 0xd4];
	byte user_marks[4];           // 0x6b8: bit 1: the servers have refused the user
	byte unknown_6bc[0x13a8 - 0x6bc];
	s_player players[4];          // 0x13a8
	dword sequence;               // 0x14c8: number of the next message
	s_friends_task *blocked_task; // 0x14cc
	s_friends_task *friends_task; // 0x14d0
	void *friends_file;           // 0x14d4
	void *friends_file_task;      // 0x14d8
	void *blocked_file;           // 0x14dc
	void *blocked_file_task;      // 0x14e0
	dword random_id_0;            // 0x14e4: these go to the server with the question for the lists
	dword random_id_1;            // 0x14e8
	s_random_key random_key;      // 0x14ec
	byte unknown_14fc[0x1584 - 0x14fc];
	s_player_events player_events[4]; // 0x1584: loading = the list of messages is not complete yet

	HRESULT friends_join_game(long player, s_friend_entry *who);
	HRESULT blocked_block_user(long player, s_user_id who);
	HRESULT blocked_unblock_user(long player, s_user_id who);
	HRESULT friends_sender_run(s_friends_task *task);
	HRESULT blocked_get_run(s_friends_task *task);
	HRESULT blocked_keeper_run(s_friends_task *task);
	long friends_compare(const s_friend_entry *a, const s_friend_entry *b);
	HRESULT friends_sort(s_friends_list *list);
	HRESULT friends_move_to_place(s_friends_list *list, dword index);
	HRESULT friends_message_removed(void *, long player, long removed, s_message *message);
	dword friends_get_latest(long player, dword count, s_friend *friends);
	void friends_player_task_end(s_friends_task *task);
	HRESULT friends_take_list(s_friends_list *list, word count, dword version, byte **data, byte *end);
	HRESULT friends_set_state(s_friends_list *list, qword id, dword title, dword state, qword session, word size, const byte *data, word more_size, const byte *more);
	HRESULT friends_set_entry(s_friends_list *list, qword id, const char *name, dword name_size, dword request, dword version);
	HRESULT friends_remove_entry(s_friends_list *list, qword id, dword version);
	void friends_change_marks(s_friends_list *list, qword id, dword clear, dword set);
	void friends_set_invitation(s_friends_list *list, qword id, dword title, qword session, qword field_20);
	void friends_clear_invitation(s_friends_list *list, qword id, qword session);
	void friends_forget_our_invitations(s_friends_list *list);
	HRESULT friends_remove(long player, const s_user_id *who);
	HRESULT friends_withdraw_invitations(long player, qword session, dword count, const s_friend *friends);

	HRESULT friends_answer_request(long player, const s_user_id *who, long answer);
	HRESULT friends_answer_invitation(long player, s_friend_entry *who, long answer);
	HRESULT friends_lists_run(s_friends_task *task);
	HRESULT friends_take_news(s_notice *notice, qword size);
	HRESULT friends_player_run(s_friends_task *task);
	HRESULT friends_make_task(s_friends_task **out, void *event, dword kind, long player);

	HRESULT friends_lists_start(s_user *users, void *event, s_friends_task **out);
	HRESULT friends_change_players(long, s_user *users, void *event, s_leave_task **out);
	HRESULT friends_start(void *event, s_friends_task **out);
	HRESULT friends_enumerate_start(long player, void *event, s_friends_task **out);
	HRESULT blocked_get_start(long player, long, void *event, s_friends_task **out, void *blocked, dword *count);
	HRESULT blocked_start(void *event, s_friends_task **out);

	void friends_request_by_name_done(void *task, HRESULT result);
	void messages_add_listener(add_callback, void *, long player, void *object);
	void messages_remove_listener(add_callback, void *, long player, void *object);
	void message_task_set_user(void *task, long, long player);
	void messages_free_list(long player, s_message_list *messages);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	void task_close(void *task);
	HRESULT title_names_start(void *event, void **title_names_task);
	HRESULT friends_request_run(s_friends_task *task);
	HRESULT friends_new_message(dword message, dword size, s_friends_message **out);
	HRESULT friends_send_message(s_friends_message *body, dword size, dword, s_friends_task *task, long, long);
	HRESULT friends_save_invitation(long player, s_friend_entry *who);
	HRESULT friends_leave_run(s_leave_task *task);
	void friends_leave_end(s_leave_task *task);
	HRESULT friends_file_open(s_friends_task *task);
	HRESULT friends_file_close(s_friends_task *task);
	void friends_file_release(s_friends_task *task);
	HRESULT blocked_file_open(s_friends_task *task);
	HRESULT blocked_file_close(s_friends_task *task);
	void blocked_file_release(s_friends_task *task);
	HRESULT friends_check_requests(s_friends_task *task);
	void friends_task_clean_up(s_friends_task *task);
	void friends_task_end(s_friends_task *task);
	long friends_task_exists(long player);
	s_player *friends_find_player(qword id);
	long friends_find_player_index(qword id);
	s_player *friends_find_player_by_sequence(dword sequence);
	s_friend_entry *friends_find(s_friends_list *list, qword id);
	HRESULT friends_fetch_waiting_news(s_friends_task *task);
	HRESULT blocked_take_list(s_block_list *list, word count, dword version, byte **data, byte *end);
	HRESULT blocked_add(s_block_list *list, qword id);
	HRESULT blocked_remove(s_block_list *list, qword id);
	long friends_list_is_valid(s_friends_list *list, long);
	long blocked_list_is_valid(s_block_list *list);
	HRESULT friends_copy(long player, dword first, dword *count, s_friend *friends, dword *, dword *);
	HRESULT web_request_get_results(void *task, void **data, dword *, qword *size, qword *total, dword *status, long);
	HRESULT web_request_send(long, long, const void *, void *reply, dword *reply_size, long, long, s_lists_body *body, dword size, dword timeout, void *event, long, s_open_request *);
	HRESULT cache_find(void *file, s_query *query);
	HRESULT cache_read(void *file, void *task, s_query *query);
	HRESULT cache_store(void *file, void *task, const void *key, const void *data, long);
	void *memory_allocate(dword size, dword tag);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	void memory_free_untagged(void *);
	void *heap_allocate(dword size, dword tag);
	void heap_free(void *);
	dword function_3cf929(long player);
	long function_3cf94a(long player, void *event);
	void function_3cf955(long player, long handle);
	void function_3cf93f(long player, dword *counters, dword count);
	long function_3cfd65(void *address, long);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
dword __stdcall function_3314b0();
long __stdcall online_presence_method(dword message);
dword __stdcall function_3cd17d(void *);
extern const byte g_online_no_session[8];
extern void *g_online_presence_paths;

// Makes a message with its head; the content follows behind.
// @retail 0x3b4bc3
HRESULT c_client::friends_new_message(dword message, dword size, s_friends_message **out)
{
	s_friends_message *body = (s_friends_message *)memory_allocate(size, FRIENDS_BODY_TAG);
	if (body == 0)
		return E_OUTOFMEMORY;
	body->message = message;
	body->size = size - MESSAGE_HEAD;
	body->sequence = sequence++;
	function_3cfd65(body->address, 0);
	*out = body;
	return 0;
}

// True if a friends task runs for this user.
// @retail 0x3b53cb
long c_client::friends_task_exists(long player)
{
	return players[player].task != 0;
}

// The friend with this id.
// @retail 0x3b5465
s_friend_entry *c_client::friends_find(s_friends_list *list, qword id)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			return &list->entries[i];
	return 0;
}

// Which method of the presence service a message to the presence server counts as. Each method has its own shortest time
// between two calls.
// @retail 0x3b46fc
long __stdcall online_presence_method(dword message)
{
	switch (message)
	{
	case MESSAGE_0407:
		return 0;
	case MESSAGE_WATCH_PEERS:
		return 3;
	case MESSAGE_STOP_WATCHING:
		return 4;
	}
	return 1;
}

// The state of the user with this id. If there is none it points behind the last.
// @retail 0x3b53e3
s_player *c_client::friends_find_player(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (players[i].id == id)
			break;
	return &players[i];
}

// The user whose question for the lists had this number.
// @retail 0x3b5439
s_player *c_client::friends_find_player_by_sequence(dword sequence)
{
	for (dword i = 0; i < 4; i++)
		if (players[i].sequence == sequence)
			return &players[i];
	return 0;
}

// The number of the user with this id, 4 if there is none.
// @retail 0x3b5414
long c_client::friends_find_player_index(qword id)
{
	dword i;
	for (i = 0; i < 4; i++)
		if (players[i].id == id)
			break;
	return i;
}

// Takes the list of blocked users from the answer of the server.
// @retail 0x3b552e
HRESULT c_client::blocked_take_list(s_block_list *list, word count, dword version, byte **data, byte *end)
{
	dword i;
	if (count > MOST_BLOCKED)
		return ONLINE_E_BAD_PACKET;
	list->count = count;
	list->version = version;
	for (i = 0; i < count; i++)
	{
		qword *id = (qword *)*data;
		*data += sizeof(qword);
		if (*data > end)
			return ONLINE_E_BAD_PACKET;
		list->entries[i].id = *id;
	}
	for (; i < MOST_BLOCKED; i++)
		list->entries[i].id = 0;
	return 0;
}

// Keeps the invitation of a friend who plays another title in a file, for when that title is started. An error if he plays this
// one.
// @retail 0x3b5b90
HRESULT c_client::friends_join_game(long player, s_friend_entry *who)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	if (friends_task != 0 && friends_task_exists(player))
	{
		if (who->title_id != title_id)
			return friends_save_invitation(player, who);
		return FRIENDS_E_SAME_TITLE;
	}
	return FRIENDS_E_NOT_STARTED;
}

// Tells the server that a user is blocked, and notes the change for the task that has the file.
// @retail 0x3b5bd8
HRESULT c_client::blocked_block_user(long player, s_user_id who)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_friends_message *body = 0;
	if (blocked_task == 0)
		return FRIENDS_E_NOT_STARTED;
	if (who.id == online_users[player].id)
		return FRIENDS_E_SELF;
	HRESULT result = friends_new_message(MESSAGE_BLOCK, 0x30, &body);
	if (FAILED(result))
		return result;
	body->user_id = players[player].id;
	body->target = who.id;
	s_change *change;
	if (players[player].changes == 0)
	{
		change = players[player].changes = (s_change *)memory_allocate_cleared(sizeof(s_change), BLOCK_CHANGE_TAG);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	else
	{
		s_change *last = players[player].changes;
		while (last->next != 0)
			last = last->next;
		change = last->next = (s_change *)memory_allocate_cleared(sizeof(s_change), BLOCK_CHANGE_TAG);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	change->block = 1;
	change->id = who.id;
	function_2d61cb(blocked_task->event);
	return friends_send_message(body, 0x30, ANSWER_ROOM, blocked_task, 0, 0);
}

// Tells the server that a user is no longer blocked, and notes the change for the task that has the file.
// @retail 0x3b5cf4
HRESULT c_client::blocked_unblock_user(long player, s_user_id who)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_friends_message *body = 0;
	if (blocked_task == 0)
		return FRIENDS_E_NOT_STARTED;
	if (who.id == online_users[player].id)
		return FRIENDS_E_SELF;
	HRESULT result = friends_new_message(MESSAGE_UNBLOCK, 0x30, &body);
	if (FAILED(result))
		return result;
	body->user_id = players[player].id;
	body->target = who.id;
	s_change *change;
	if (players[player].changes == 0)
	{
		change = players[player].changes = (s_change *)memory_allocate_cleared(sizeof(s_change), BLOCK_CHANGE_TAG);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	else
	{
		s_change *last = players[player].changes;
		while (last->next != 0)
			last = last->next;
		change = last->next = (s_change *)memory_allocate_cleared(sizeof(s_change), BLOCK_CHANGE_TAG);
		if (change == 0)
			return E_OUTOFMEMORY;
	}
	change->block = 0;
	change->id = who.id;
	function_2d61cb(blocked_task->event);
	return friends_send_message(body, 0x30, ANSWER_ROOM, blocked_task, 0, 0);
}

// Run of the task that owns the messages under way: frees those that are finished, and says whether any are left.
// @retail 0x3b5e0c
HRESULT c_client::friends_sender_run(s_friends_task *task)
{
	HRESULT result = friends_check_requests(task);
	if (FAILED(result))
		return result;
	return task->requests != 0 ? 0 : ONLINE_IDLE;
}

// Run of the task that reads the blocked users of a player from the file and copies them for the title. Changes that are noted
// for the first player are brought into the file before.
// @retail 0x3b5e30
HRESULT c_client::blocked_get_run(s_friends_task *task)
{
	HRESULT result = 0;
	long done = 0;
	switch (task->state)
	{
	case FRIENDS_STATE_OPEN:
		if (blocked_task != 0 && players[0].changes != 0)
		{
			result = task_continue(blocked_task);
			function_2d61cb(task->event);
			break;
		}
		else
		{
			result = blocked_file_open(task);
			if (result != 0)
			{
				if (result == 1 && blocked_task != 0)
					result = task_continue(blocked_task);
				function_2d61cb(task->event);
				goto finish;
			}
			else
				task->state = FRIENDS_STATE_FIND;
		}
	case FRIENDS_STATE_FIND:
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			break;
		memset(&task->query, 0, sizeof(task->query));
		task->query.key = task->list;
		task->query.data = task->list;
		task->query.size = sizeof(s_block_list);
		result = cache_find(blocked_file, &task->query);
		if (FAILED(result))
			goto failed;
		if (task->query.found != 0 && task->query.more != 0)
		{
			result = cache_read(blocked_file, blocked_file_task, &task->query);
			if (FAILED(result))
				goto failed;
		}
		task->state = FRIENDS_STATE_FOUND;
	case FRIENDS_STATE_FOUND:
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			break;
		if (task->query.found != 0)
		{
			s_block_list *list = task->list;
			memcpy(task->out, list->entries, sizeof(list->entries));
			*task->out_count = list->count;
		}
		result = blocked_file_close(task);
		if (FAILED(result))
			goto failed;
		task->state = FRIENDS_STATE_CLOSE;
	case FRIENDS_STATE_CLOSE:
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			break;
		blocked_file_release(task);
		task->state = FRIENDS_STATE_DONE;
	case FRIENDS_STATE_DONE:
		result = ONLINE_DONE;
		done = 1;
		break;
	}
finish:
	if (SUCCEEDED(result) && !done)
		result = 0;
	else
failed:
		friends_task_clean_up(task);
	return result;
}

// Run of the task that brings noted changes of the blocked users into the file, one player after the other. It is idle in
// between.
// @retail 0x3b5fd4
HRESULT c_client::blocked_keeper_run(s_friends_task *task)
{
	HRESULT result = 0;
	dword i;
	friends_check_requests(task);
	switch (task->state)
	{
	case FRIENDS_STATE_SAVED:
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		for (i = 0; i < 4; i++)
			if (players[i].changes != 0)
			{
				task->player = i;
				task->state = FRIENDS_STATE_FIND;
				function_2d61cb(task->event);
				goto done;
			}
		result = blocked_file_close(task);
		if (FAILED(result))
			goto failed;
		task->state = FRIENDS_STATE_CLOSE;
	case FRIENDS_STATE_CLOSE:
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		blocked_file_release(task);
		task->state = FRIENDS_STATE_IDLE;
		break;
	case FRIENDS_STATE_IDLE:
		for (i = 0; i < 4; i++)
			if (players[i].changes != 0)
			{
				task->state = FRIENDS_STATE_OPEN;
				task->player = i;
				break;
			}
		if (i >= 4)
			break;
	case FRIENDS_STATE_OPEN:
		result = blocked_file_open(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = FRIENDS_STATE_FIND;
	case FRIENDS_STATE_FIND:
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		memset(&task->query, 0, sizeof(task->query));
		task->query.key = task->list;
		task->query.data = task->list;
		task->query.size = sizeof(s_block_list);
		task->list->user_id = players[task->player].id;
		result = cache_find(blocked_file, &task->query);
		if (FAILED(result))
			goto failed;
		if (task->query.found != 0 && task->query.more != 0)
		{
			result = cache_read(blocked_file, blocked_file_task, &task->query);
			if (FAILED(result))
				goto failed;
		}
		else
			function_2d61cb(task->event);
		task->state = FRIENDS_STATE_FOUND;
		break;
	case FRIENDS_STATE_FOUND:
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		{
			s_block_list *list = task->list;
			while (players[task->player].changes != 0)
			{
				s_change *change = players[task->player].changes;
				players[task->player].changes = change->next;
				if (change->block)
					blocked_add(list, change->id);
				else
					blocked_remove(list, change->id);
				memory_free(change, BLOCK_CHANGE_TAG);
			}
			if (!blocked_list_is_valid(list))
				list->version = 0;
		}
		result = cache_store(blocked_file, blocked_file_task, task->list, task->list, 1);
		if (FAILED(result))
			goto failed;
		task->state = FRIENDS_STATE_SAVED;
		break;
	}
	result = 0;
finish:
	if (SUCCEEDED(result))
	{
done:
		result = 0;
		if ((task->requests == 0 && task->state == FRIENDS_STATE_IDLE) || task->state == FRIENDS_STATE_DONE)
			result = ONLINE_IDLE;
	}
	else
failed:
		friends_task_clean_up(task);
	return result;
}

// Order of two friends: who invites the user, has accepted, was invited, asks to be a friend, was asked, is online, plays this
// title; then by name. Those who are being removed come last.
// @retail 0x3b6262
long c_client::friends_compare(const s_friend_entry *a, const s_friend_entry *b)
{
	long difference = (a->version == FRIEND_NO_VERSION) - (b->version == FRIEND_NO_VERSION);
	if (difference != 0)
		return difference;
	if (a->state != b->state)
	{
		difference = (b->state & FRIEND_INVITED_US) - (a->state & FRIEND_INVITED_US);
		if (difference != 0)
			return difference;
		difference = (b->state & FRIEND_ACCEPTED) - (a->state & FRIEND_ACCEPTED);
		if (difference != 0)
			return difference;
		difference = ((b->state & FRIEND_SENT_INVITE) && !(b->state & FRIEND_REFUSED)) - ((a->state & FRIEND_SENT_INVITE) && !(a->state & FRIEND_REFUSED));
		if (difference != 0)
			return difference;
		difference = ((b->state >> 1) & FRIEND_ASKED_BY_US) - ((a->state >> 1) & FRIEND_ASKED_BY_US);   // FRIEND_ASKS_US, one place lower
		if (difference != 0)
			return difference;
		difference = (b->state & FRIEND_ASKED_BY_US) - (a->state & FRIEND_ASKED_BY_US);
		if (difference != 0)
			return difference;
	}
	long first = a->state & FRIEND_ONLINE;
	if (a->state & FRIEND_HIDDEN)
		first = 0;
	long second = b->state & FRIEND_ONLINE;
	if (b->state & FRIEND_HIDDEN)
		second = 0;
	difference = second - first;
	if (difference != 0)
		return difference;
	if (a->title_id != title_id)
		first = 0;
	if (b->title_id != title_id)
		second = 0;
	difference = second - first;
	if (difference != 0)
		return difference;
	return _stricmp(a->name, b->name);
}

// Sorts a list: one pass brings the first to the front, then each one is moved to its place.
// @retail 0x3b6362
HRESULT c_client::friends_sort(s_friends_list *list)
{
	if (list != 0)
	{
		s_friend_entry *friends = list->entries;
		if (friends != 0 && list->count > 0 && list->count <= MOST_FRIENDS)
		{
			dword count = list->count;
			s_friend_entry moved;
			dword i;
			for (i = count - 1; i > 0; i--)
				if (friends_compare(&friends[i - 1], &friends[i]) > 0)
				{
					moved = friends[i - 1];
					friends[i - 1] = friends[i];
					friends[i] = moved;
				}
			for (i = 2; i < count; i++)
			{
				dword at = i;
				moved = friends[i];
				while (friends_compare(&moved, &friends[at - 1]) < 0)
				{
					friends[at] = friends[at - 1];
					at--;
				}
				friends[at] = moved;
			}
		}
	}
	return 0;
}

// Moves one friend, who has changed, to his place in a sorted list.
// @retail 0x3b647e
HRESULT c_client::friends_move_to_place(s_friends_list *list, dword index)
{
	if (list != 0)
	{
		s_friend_entry *friends = list->entries;
		if (friends != 0)
		{
			dword count = list->count;
			if (count > index)
			{
				s_friend_entry moved = friends[index];
				dword at = index;
				while (at > 0 && friends_compare(&moved, &friends[at - 1]) < 0)
				{
					friends[at] = friends[at - 1];
					at--;
				}
				while (at < count - 1 && friends_compare(&moved, &friends[at + 1]) > 0)
				{
					friends[at] = friends[at + 1];
					at++;
				}
				friends[at] = moved;
			}
		}
	}
	return 0;
}

// Called for each message that comes or goes. When the invitation of a friend is removed his mark goes too, and the title is
// told.
// @retail 0x3b6554
HRESULT c_client::friends_message_removed(void *, long player, long removed, s_message *message)
{
	if (removed && message->type == MESSAGE_GAME_INVITE)
	{
		s_friends_list *list = players[player].friends;
		if (list != 0)
		{
			for (word i = 0; i < list->count; i++)
				if (list->entries[i].id == message->sender)
				{
					if (list->entries[i].state & FRIEND_INVITED_US)
					{
						list->entries[i].state &= ~FRIEND_INVITED_US;
						friends_sort(list);
						players[player].flags |= PLAYER_FRIENDS_CHANGED;
						function_2d61cb(players[player].task->event);
					}
					break;
				}
		}
	}
	return 0;
}

// Copies the friends of a player for the title and returns how many there are.
// @retail 0x3b65f8
dword c_client::friends_get_latest(long player, dword count, s_friend *friends)
{
	if (this == 0)
		return 0;
	friends_copy(player, 0, &count, friends, 0, 0);
	return count;
}

// Clean-up of the task of a player: lets it write the list into the file, then frees both.
// @retail 0x3b661a
void c_client::friends_player_task_end(s_friends_task *task)
{
	if (task->state != FRIENDS_STATE_DONE)
	{
		if (task->state == FRIENDS_STATE_RUNNING || task->state == FRIENDS_STATE_STOP)
			task->state = FRIENDS_STATE_SAVE_OPEN;
		while (task_continue(task) == 0)
			;
	}
	messages_remove_listener(&c_client::friends_message_removed, 0, task->player, task);
	friends_task_clean_up(task);
	players[task->player].flags &= ~PLAYER_BUSY;
	if (players[task->player].friends != 0)
	{
		memory_free_untagged(players[task->player].friends);
		players[task->player].friends = 0;
	}
	players[task->player].task = 0;
	memory_free(task, FRIENDS_TASK_TAG);
}

// Takes the list of friends from the answer of the server.
// @retail 0x3b66b5
HRESULT c_client::friends_take_list(s_friends_list *list, word count, dword version, byte **data, byte *end)
{
	if (count > MOST_FRIENDS)
		return ONLINE_E_BAD_PACKET;
	list->version = version;
	list->count = count;
	memset(list->entries, 0, sizeof(list->entries));
	for (dword i = 0; i < count; i++)
	{
		s_reply_friend *entry = (s_reply_friend *)*data;
		*data += sizeof(s_reply_friend);
		if (*data > end)
			return ONLINE_E_BAD_PACKET;
		list->entries[i].id = entry->id;
		if (entry->kind == 0)
			list->entries[i].state = 0;
		else if (entry->kind == 1)
			list->entries[i].state = FRIEND_ASKED_BY_US;
		else if (entry->kind == 2)
			list->entries[i].state = FRIEND_ASKS_US;
		else
			return ONLINE_E_BAD_REPLY;
		if (entry->name_size > NAME_SIZE || *data + entry->name_size > end)
			return ONLINE_E_BAD_PACKET;
		memcpy(list->entries[i].name, *data, entry->name_size);
		*data += entry->name_size;
		list->entries[i].version = version;
	}
	if (!friends_list_is_valid(list, 0))
		return ONLINE_E_BAD_REPLY;
	friends_sort(list);
	return 0;
}

// News of what a friend does: his state, title, session and the data of his title. The invitation of a friend counts only as
// long as he is in the session it was for.
// @retail 0x3b67c2
HRESULT c_client::friends_set_state(s_friends_list *list, qword id, dword title, dword state, qword session, word size, const byte *data, word more_size, const byte *more)
{
	if (id == 0)
		return E_INVALIDARG;
	dword i;
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			break;
	if (i == list->count)
	{
		if (list->count == MOST_FRIENDS)
		{
			i--;
			if (list->entries[i].version == FRIEND_NO_VERSION)
				memset(&list->entries[i], 0, sizeof(s_friend_entry));
			else
				return E_FAIL;
		}
		else
			list->count++;
		list->entries[i].version = FRIEND_NO_VERSION;
	}
	list->entries[i].id = id;
	list->entries[i].state = (list->entries[i].state & FRIEND_OWN_BITS) | state;
	list->entries[i].session = session;
	list->entries[i].title_id = title;
	list->entries[i].presence_size = (byte)size + (byte)more_size;
	if (memcmp(&list->entries[i].session, &list->entries[i].invited_session, 8) != 0)
		list->entries[i].state &= ~FRIEND_INVITED_US;
	else if (memcmp(&list->entries[i].session, g_online_no_session, 8) != 0)
		list->entries[i].state |= FRIEND_INVITED_US;
	if (memcmp(&list->entries[i].session, g_online_no_session, 8) != 0)
	{
		long player = friends_find_player_index(list->user_id);
		if (memcmp(&list->entries[i].session, &players[player].session, 8) == 0)
			list->entries[i].state &= ~FRIEND_INVITE_BITS;
	}
	if (size > 0 && data != 0)
		memcpy(list->entries[i].presence, data, size);
	if (more_size > 0 && more != 0)
		memcpy(list->entries[i].presence + size, more, more_size);
	memset(list->entries[i].presence + size + more_size, 0, PRESENCE_SIZE - more_size - size);
	friends_move_to_place(list, i);
	return 0;
}

// Adds a friend or a request to the list, or changes the entry if the news is not older than it.
// @retail 0x3b699d
HRESULT c_client::friends_set_entry(s_friends_list *list, qword id, const char *name, dword name_size, dword request, dword version)
{
	if (id == 0 || name_size > NAME_SIZE || name_size == 0)
		return E_INVALIDARG;
	dword i;
	for (i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
			break;
	if (i == list->count)
	{
		if (list->count == MOST_FRIENDS)
		{
			i--;
			if (list->entries[i].version == FRIEND_NO_VERSION)
				memset(&list->entries[i], 0, sizeof(s_friend_entry));
			else
				return E_FAIL;
		}
		else
			list->count++;
	}
	if (version >= list->entries[i].version || list->entries[i].version == FRIEND_NO_VERSION || list->entries[i].version == FRIEND_NO_VERSION_2)
	{
		list->entries[i].id = id;
		list->entries[i].state = (list->entries[i].state & ~FRIEND_REQUEST_BITS) | request;
		list->entries[i].version = version;
		if (name_size > 0 && name != 0)
		{
			memcpy(list->entries[i].name, name, name_size);
			if (name_size < NAME_SIZE)
				list->entries[i].name[name_size] = 0;
			else
				list->entries[i].name[NAME_SIZE - 1] = 0;
		}
		if (version != FRIEND_NO_VERSION && version != FRIEND_NO_VERSION_2)
			list->version++;
		friends_move_to_place(list, i);
	}
	return 0;
}

// Takes a friend out of the list if the news is not older than his entry. Without a version he is only marked and moves to the
// end.
// @retail 0x3b6ad2
HRESULT c_client::friends_remove_entry(s_friends_list *list, qword id, dword version)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			if (version != FRIEND_NO_VERSION && version != FRIEND_NO_VERSION_2)
			{
				if (version >= list->entries[i].version || list->entries[i].version == FRIEND_NO_VERSION || list->entries[i].version == FRIEND_NO_VERSION_2)
				{
					for (i++; i < list->count; i++)
						list->entries[i - 1] = list->entries[i];
					list->count--;
					list->version++;
					memset(&list->entries[list->count], 0, sizeof(s_friend_entry));
				}
			}
			else
			{
				list->entries[i].state &= ~FRIEND_INVITE_BITS;
				list->entries[i].version = version;
				memset(&list->entries[i].invited_session, 0, 8);
				friends_move_to_place(list, i);
			}
			break;
		}
	return 0;
}

// Clears and sets marks of one friend.
// @retail 0x3b6ba0
void c_client::friends_change_marks(s_friends_list *list, qword id, dword clear, dword set)
{
	dword count = list->count;
	for (dword i = 0; i < count; i++)
		if (list->entries[i].id == id)
		{
			list->entries[i].state = (list->entries[i].state & ~clear) | set;
			friends_move_to_place(list, i);
			break;
		}
}

// A friend has invited the user: keeps the session and marks him.
// @retail 0x3b6bf2
void c_client::friends_set_invitation(s_friends_list *list, qword id, dword title, qword session, qword field_20)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			list->entries[i].session = session;
			list->entries[i].field_20 = field_20;
			list->entries[i].title_id = title;
			list->entries[i].invited_session = session;
			list->entries[i].state |= FRIEND_INVITED_US;
			friends_move_to_place(list, i);
			break;
		}
}

// The invitation of a friend is answered or over, if he is still in that session.
// @retail 0x3b6c6b
void c_client::friends_clear_invitation(s_friends_list *list, qword id, qword session)
{
	for (dword i = 0; i < list->count; i++)
		if (list->entries[i].id == id)
		{
			if (memcmp(&session, &list->entries[i].session, 8) == 0)
			{
				list->entries[i].state &= ~FRIEND_INVITED_US;
				memset(&list->entries[i].field_20, 0, 8);
				memset(&list->entries[i].invited_session, 0, 8);
				friends_move_to_place(list, i);
			}
			break;
		}
}

// Clears the marks of the user's own invitations and of the answers to them.
// @retail 0x3b6ce2
void c_client::friends_forget_our_invitations(s_friends_list *list)
{
	for (dword i = 0; i < list->count; i++)
		list->entries[i].state &= ~FRIEND_OUR_INVITE_BITS;
	friends_sort(list);
}

// Tells the server that a friend is removed, and marks him in the list.
// @retail 0x3b6d0e
HRESULT c_client::friends_remove(long player, const s_user_id *who)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_friends_message *body = 0;
	if (friends_task == 0)
	{
		result = FRIENDS_E_NOT_STARTED;
		goto done;
	}
	if (friends_task_exists(player) && friends_find(players[player].friends, who->id) == 0)
	{
		result = 1;
		goto done;
	}
	result = friends_new_message(MESSAGE_REMOVE_FRIEND, 0x30, &body);
	if (FAILED(result))
		goto done;
	body->user_id = players[player].id;
	body->target = who->id;
	result = friends_send_message(body, 0x30, ANSWER_ROOM, friends_task, 0, 0);
	if (FAILED(result))
		goto done;
	if (friends_task_exists(player))
	{
		friends_remove_entry(players[player].friends, who->id, FRIEND_NO_VERSION);
		friends_sort(players[player].friends);
		players[player].flags |= PLAYER_FRIENDS_CHANGED;
		function_2d61cb(players[player].task->event);
	}
done:
	return result;
}

// Takes back the user's invitations to his present session: those to the friends given, or all of them if the count is 0.
// Nothing is sent if none of them was invited.
// @retail 0x3b6e23
HRESULT c_client::friends_withdraw_invitations(long player, qword session, dword count, const s_friend *friends)
{
	HRESULT result;
	dword i;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_friends_message *body = 0;
	if (friends_task != 0 && (count == 0 || friends_task_exists(player)))
	{
		if (memcmp(&players[player].session, &session, 8) != 0 || memcmp(&session, g_online_no_session, 8) == 0)
		{
			result = 0;
			goto done;
		}
		if (count != 0)
		{
			for (i = 0; i < count; i++)
			{
				s_friend_entry *found = friends_find(players[player].friends, friends[i].id);
				if (found != 0 && (found->state & FRIEND_SENT_INVITE))
					break;
			}
			if (i == count)
			{
				result = 0;
				goto done;
			}
		}
		else
		{
			s_friends_list *list = players[player].friends;
			if (list != 0)
			{
				for (i = 0; i < list->count; i++)
					if (list->entries[i].state & FRIEND_SENT_INVITE)
						break;
				if (i == list->count)
				{
					result = 0;
					goto done;
				}
			}
		}
		result = friends_new_message(MESSAGE_WITHDRAW_INVITATIONS, count * 8 + 0x32, &body);
		if (FAILED(result))
			goto done;
			body->user_id = players[player].id;
		body->session = session;
		body->count = (word)count;
		{
			qword *targets = body->targets;
			for (i = 0; i < count; i++)
				targets[i] = friends[i].id;
		}
		result = friends_send_message(body, count * 8 + 0x32, ANSWER_ROOM, friends_task, 0, 0);
		if (FAILED(result))
			goto done;
		if (friends_task_exists(player))
		{
			if (count > 0)
			{
				for (i = 0; i < count; i++)
					friends_change_marks(players[player].friends, friends[i].id, FRIEND_OUR_INVITE_BITS, 0);
			}
			else
				friends_forget_our_invitations(players[player].friends);
			players[player].flags |= PLAYER_FRIENDS_CHANGED;
			function_2d61cb(players[player].task->event);
		}
		else
			players[player].flags |= PLAYER_INVITES_OVER;
	}
	else
		result = FRIENDS_E_NOT_STARTED;
done:
	return result;
}

// Answers a friend request: yes, no, or no and never again.
// @retail 0x3b7003
HRESULT c_client::friends_answer_request(long player, const s_user_id *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_friends_message *body = 0;
	dword size = 0;
	if (friends_task == 0)
	{
		result = FRIENDS_E_NOT_STARTED;
		goto done;
	}
	if (friends_task_exists(player))
	{
		s_friend_entry *found = friends_find(players[player].friends, who->id);
		if (found == 0)
		{
			result = FRIENDS_E_NOT_FOUND;
			goto done;
		}
		if (found->state & FRIEND_ASKED_BY_US)
		{
			result = FRIENDS_E_OWN_REQUEST;
			goto done;
		}
		if (!(found->state & FRIEND_ASKS_US))
		{
			result = 1;
			goto done;
		}
	}
	switch (answer)
	{
	case REQUEST_NO:
	case REQUEST_BLOCK:
		size = 0x34;
		result = friends_new_message(MESSAGE_REFUSE_FRIEND, size, &body);
		if (FAILED(result))
			goto done;
		body->user_id = players[player].id;
		body->target = who->id;
		body->block = answer == REQUEST_BLOCK;
		break;
	case REQUEST_YES:
		size = 0x30;
		result = friends_new_message(MESSAGE_ACCEPT_FRIEND, size, &body);
		if (FAILED(result))
			goto done;
		body->user_id = players[player].id;
		body->target = who->id;
		break;
	}
	result = friends_send_message(body, size, ANSWER_ROOM, friends_task, 0, 0);
	if (FAILED(result))
		goto done;
	if (friends_task_exists(player))
	{
		if (answer == REQUEST_YES)
			friends_sort(players[player].friends);
		else if (answer == REQUEST_NO || answer == REQUEST_BLOCK)
		{
			friends_remove_entry(players[player].friends, who->id, FRIEND_NO_VERSION);
			friends_sort(players[player].friends);
		}
		players[player].flags |= PLAYER_FRIENDS_CHANGED;
		function_2d61cb(players[player].task->event);
	}
done:
	return result;
}

// Answers the invitation of a friend; the third answer removes the friend. With a yes to another title the invitation is kept
// in a file, and the user's own invitations are forgotten.
// @retail 0x3b71e4
HRESULT c_client::friends_answer_invitation(long player, s_friend_entry *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_friends_message *reply = 0;
	s_friends_message *body = 0;
	if (friends_task != 0 && friends_task_exists(player))
	{
		s_friend_entry *found = friends_find(players[player].friends, who->id);
		if (found == 0)
		{
			result = FRIENDS_E_NOT_FOUND;
			goto done;
		}
		if (answer == INVITE_REMOVE)
		{
			result = friends_new_message(MESSAGE_REMOVE_FRIEND, 0x30, &body);
			if (FAILED(result))
				goto done;
			body->user_id = players[player].id;
			body->target = who->id;
			result = friends_send_message(body, 0x30, ANSWER_ROOM, friends_task, 0, 0);
			if (FAILED(result))
				goto done;
			if (friends_task_exists(player))
			{
				friends_remove_entry(players[player].friends, who->id, FRIEND_NO_VERSION);
				friends_sort(players[player].friends);
				players[player].flags |= PLAYER_FRIENDS_CHANGED;
				function_2d61cb(players[player].task->event);
			}
		}
		else if (found->state & FRIEND_INVITED_US)
		{
			if (memcmp(&found->session, g_online_no_session, 8) == 0)
				{
				found->state &= ~FRIEND_INVITED_US;
				result = 0;
			}
			else if (memcmp(&found->session, &who->session, 8) == 0)
			{
				result = friends_new_message(MESSAGE_ANSWER_INVITATION, 0x3a, &reply);
				if (FAILED(result))
					goto done;
				reply->user_id = players[player].id;
				reply->target = who->id;
				reply->target_session = who->session;
				players[player].flags |= PLAYER_FRIENDS_CHANGED;
				if (answer == INVITE_NO)
				{
					reply->accepted = 0;
					friends_clear_invitation(players[player].friends, who->id, who->session);
				}
				else if (answer == INVITE_YES)
				{
					reply->accepted = 1;
					if (who->title_id != title_id || title_id == TEST_TITLE)
					{
						result = friends_save_invitation(player, who);
						if (FAILED(result))
							goto done;
					}
					friends_clear_invitation(players[player].friends, who->id, who->session);
					friends_forget_our_invitations(players[player].friends);
					players[player].flags |= PLAYER_FRIENDS_CHANGED;
					function_2d61cb(players[player].task->event);
				}
				result = friends_send_message(reply, 0x3a, ANSWER_ROOM, friends_task, 0, 0);
			}
			else
				result = 0;
		}
		else
			result = 0;
	}
	else
		result = FRIENDS_E_NOT_STARTED;
done:
	return result;
}

// Run after a logon: takes the versions of the saved lists from the files, asks the server for the lists of all players at
// once, and saves those that have changed.
// @retail 0x3b7462
HRESULT c_client::friends_lists_run(s_friends_task *task)
{
	HRESULT result = 0;
	dword i;
	switch (task->state)
	{
	case FRIENDS_STATE_SAVED:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		if (task->list != 0)
		{
			memory_free_untagged(task->list);
			task->list = 0;
		}
		for (i = 0; i < 4; i++)
		{
			if (players[i].friends != 0 && !friends_task_exists(i))
			{
				if (players[i].friends->version == LIST_NOT_CHANGED)
				{
					memory_free_untagged(players[i].friends);
					players[i].friends = 0;
				}
				else
				{
					task->list = (s_block_list *)players[i].friends;
					players[i].friends = 0;
					result = cache_store(friends_file, friends_file_task, task->list, task->list, 1);
					if (FAILED(result))
						goto failed;
					break;
				}
			}
			if (players[i].blocked != 0)
			{
				if (players[i].blocked->version == LIST_NOT_CHANGED)
				{
					memory_free_untagged(players[i].blocked);
					players[i].blocked = 0;
				}
				else
				{
					task->list = players[i].blocked;
					players[i].blocked = 0;
					result = cache_store(blocked_file, blocked_file_task, task->list, task->list, 1);
					if (FAILED(result))
						goto failed;
					break;
				}
			}
		}
		if (task->list != 0)
			goto zero;
		result = friends_file_close(task);
		if (FAILED(result))
			goto failed;
		result = blocked_file_close(task);
		if (FAILED(result))
			goto failed;
		task->state = FRIENDS_STATE_CLOSE;
	case FRIENDS_STATE_CLOSE:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		result = task_continue(blocked_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		friends_file_release(task);
		blocked_file_release(task);
		task->state = FRIENDS_STATE_DONE;
	case FRIENDS_STATE_DONE:
		result = ONLINE_DONE;
		goto failed;
	case FRIENDS_STATE_REPLY:
		{
			s_lists_reply *data = 0;
			dword status = 0;
			dword count = 0;
			qword size, total;
			s_lists_reply *reply;
			result = task_continue(task->requests->request);
			if (result == 0)
				goto zero;
			if (FAILED(result))
				goto failed;
			if (result != ONLINE_DONE)
				goto finish;
			result = web_request_get_results(task->requests->request, (void **)&data, 0, &size, &total, &status, 0);
			if (FAILED(result))
				goto failed;
			if (data == 0 || status != HTTP_OK)
			{
				result = E_FAIL;
				goto failed;
			}
			for (i = 0; i < 4; i++)
				if (players[i].id != 0 && !(players[i].flags & PLAYER_LISTS_FETCHED))
					count++;
			reply = data;
			for (dword k = 0, offset = 0; k < count; k++)
			{
				s_player *state;
				byte *cursor, *end;
				dword j;
				offset += MESSAGE_HEAD;
				if (offset > size || reply->size < 0x10)
				{
					result = ONLINE_E_BAD_PACKET;
					goto failed;
				}
				offset += reply->size;
				if (offset > size)
				{
					result = ONLINE_E_BAD_PACKET;
					goto failed;
				}
				state = friends_find_player_by_sequence(reply->sequence);
				if (state == 0)
				{
					result = ONLINE_E_BAD_PACKET;
					goto failed;
				}
				cursor = reply->data;
				end = cursor + reply->size - 0x10;
				if (FAILED(reply->result) || reply->result == REPLY_USER_NOTE || reply->result == REPLY_FETCH_MESSAGES)
				{
					switch (reply->result)
					{
					case REPLY_USER_ERROR:
					case REPLY_USER_NOTE:
					case REPLY_FETCH_MESSAGES:
						for (j = 0; j < 4; j++)
							if (task->users[j].id == state->id && !(task->users[j].flags & GUEST_NUMBER))
								break;
						if (j < 4)
						{
							players[j].flags |= PLAYER_READ_MESSAGES;
							if (reply->result != REPLY_FETCH_MESSAGES)
							{
								if (SUCCEEDED(task->users[j].result))
									task->users[j].result = reply->result;
								user_marks[j] |= 1;
							}
						}
						break;
					default:
						result = reply->result;
						goto finish;
					}
				}
				if (state->friends->version != reply->friends_version)
				{
					result = friends_take_list(state->friends, reply->friend_count, reply->friends_version, &cursor, end);
					if (FAILED(result))
						goto failed;
				}
				else if (state->friends->version != 0)
					state->friends->version = LIST_NOT_CHANGED;
				if (state->blocked->version != reply->blocked_version)
				{
					result = blocked_take_list(state->blocked, reply->blocked_count, reply->blocked_version, &cursor, end);
					if (FAILED(result))
						goto failed;
					if (cursor != end)
					{
						result = ONLINE_E_BAD_PACKET;
						goto failed;
					}
				}
				else if (state->blocked->version != 0)
					state->blocked->version = LIST_NOT_CHANGED;
				state->flags |= PLAYER_LISTS_FETCHED;
				reply = (s_lists_reply *)((byte *)reply + reply->size + MESSAGE_HEAD);
			}
			task_close(task->requests->request);
			heap_free(task->requests);
			task->requests = 0;
			function_2d61cb(task->event);
			task->state = FRIENDS_STATE_SAVED;
			goto zero;
		}
	case FRIENDS_STATE_OPEN:
		result = friends_file_open(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		result = blocked_file_open(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = FRIENDS_STATE_FIND;
	case FRIENDS_STATE_FIND:
		{
			result = task_continue(friends_file_task);
			if (result != ONLINE_DONE)
				goto finish;
			result = task_continue(blocked_file_task);
			if (result != ONLINE_DONE)
				goto finish;
			for (i = 0; i < 4; i++)
				if (players[i].id != 0 && !(players[i].flags & PLAYER_LISTS_FETCHED))
				{
					memset(&task->query, 0, sizeof(task->query));
					task->query.key = players[i].friends;
					result = cache_find(friends_file, &task->query);
					if (FAILED(result))
						goto failed;
					memset(&task->query, 0, sizeof(task->query));
					task->query.key = players[i].blocked;
					result = cache_find(blocked_file, &task->query);
					if (FAILED(result))
						goto failed;
				}
			s_lists_body *body = task->body;
			for (i = 0; i < 4; i++)
				if (players[i].id != 0 && !(players[i].flags & PLAYER_LISTS_FETCHED))
				{
					dword length = strlen(task->users[i].name) + 1;
					memset(body, 0, length + sizeof(s_lists_body));
					body->message = MESSAGE_FETCH_LISTS;
					body->size = length + sizeof(s_lists_body) - MESSAGE_HEAD;
					body->sequence = sequence++;
					function_3cfd65(body->address, 0);
					players[i].sequence = body->sequence;
					body->user_id = players[i].id;
					body->title_id = title_id;
					body->name_size = (word)length;
					function_3cd17d(&body->own_address);
					body->random_id_0 = random_id_0;
					body->random_id_1 = random_id_1;
					body->random_key = random_key;
					body->friends_version = players[i].friends->version;
					body->blocked_version = players[i].blocked->version;
					memcpy(body + 1, task->users[i].name, length);
					body = (s_lists_body *)((byte *)(body + 1) + length);
				}
			s_open_request *request = (s_open_request *)heap_allocate(sizeof(s_open_request), OPEN_REQUEST_TAG);
			if (request == 0)
			{
				result = E_OUTOFMEMORY;
				goto finish;
			}
			request->body = 0;
			request->on_heap = 1;
			result = web_request_send(1, online_presence_method(MESSAGE_FETCH_LISTS), g_online_presence_paths, task->answer, &task->answer_size, 0, 0, task->body, task->body_size, REQUEST_TIMEOUT, task->event, 1, request);
			if (SUCCEEDED(result))
			{
				request->next = task->requests;
				task->requests = request;
				task->state = FRIENDS_STATE_REPLY;
				goto zero;
			}
			heap_free(request);
		}
		break;
	default:
		goto zero;
	}
finish:
	if (SUCCEEDED(result))
zero:
		result = 0;
	else
failed:
		friends_task_clean_up(task);
	return result;
}

// Takes the news about friends from the notification server: changes of the list, states, invitations, answers. The counters
// that come with them go to the network library.
// @retail 0x3b7b95
HRESULT c_client::friends_take_news(s_notice *notice, qword size)
{
	HRESULT result;
	if (size < sizeof(s_notice) || size != notice->size + MESSAGE_HEAD)
	{
		result = ONLINE_E_BAD_PACKET;
		goto done;
	}
	result = notice->result;
	if (FAILED(result))
	{
		result = ONLINE_E_BAD_REPLY;
		goto done;
	}
	{
		s_player *state = friends_find_player(notice->user_id);
		byte *end = (byte *)notice + notice->size + MESSAGE_HEAD;
		byte *data = (byte *)((dword *)(notice + 1) + notice->counter_count);
		if (data > end)
		{
			result = ONLINE_E_BAD_PACKET;
			goto done;
		}
		function_3cf93f(friends_find_player_index(notice->user_id), (dword *)(notice + 1), notice->counter_count);
		for (word i = 0; i < notice->entry_count; i++)
		{
			s_entry_header *header = (s_entry_header *)data;
			data += sizeof(s_entry_header);
			if (data > end)
			{
				result = ONLINE_E_BAD_PACKET;
				goto done;
			}
			byte *next = data + header->size;
			switch (notice->kind)
			{
			case NEWS_LIST_0:
			case NEWS_LIST_1:
				{
					s_change_entry *entry = (s_change_entry *)data;
					byte *name = data + 0x14;
					data += 0x14;
					if (data > end || data > next)
					{
						result = ONLINE_E_BAD_PACKET;
						goto done;
					}
					dword name_size = entry->name_size;
					data += name_size;
					if (data > end || data > next)
					{
						result = ONLINE_E_BAD_PACKET;
						goto done;
					}
					switch (entry->kind)
					{
					case CHANGE_NOTHING:
						break;
					case CHANGE_ASKED_BY_US:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(state->friends, entry->id, (char *)name, name_size, FRIEND_ASKED_BY_US, entry->version);
						if (state->request_by_name != 0)
							friends_request_by_name_done(state->request_by_name, entry->result);
						break;
					case CHANGE_ASKS_US:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(state->friends, entry->id, (char *)name, name_size, FRIEND_ASKS_US, entry->version);
						break;
					case CHANGE_FRIEND:
						if (SUCCEEDED(entry->result))
							result = friends_set_entry(state->friends, entry->id, (char *)name, name_size, 0, entry->version);
						break;
					case CHANGE_REMOVED_4:
					case CHANGE_REMOVED_5:
						if (SUCCEEDED(entry->result))
							result = friends_remove_entry(state->friends, entry->id, entry->version);
						break;
					default:
						result = E_INVALIDARG;
						break;
					}
				}
				break;
			case NEWS_STATES:
				{
					s_state_entry *entry = (s_state_entry *)data;
					byte *blob = data + 0x1c;
					data += 0x1c;
					if (data > end || data > next)
					{
						result = ONLINE_E_BAD_PACKET;
						goto done;
					}
					data += entry->second_size + entry->first_size;
					if (data > end || data > next)
					{
						result = ONLINE_E_BAD_PACKET;
						goto done;
					}
					if (entry->second_size <= 8 && entry->first_size <= 0x18)
						friends_set_state(state->friends, entry->id, entry->title_id, entry->state, entry->session, entry->second_size, entry->data + entry->first_size, entry->first_size, blob);
				}
				break;
			case NEWS_INVITATIONS:
				{
					s_invite_entry *entry = (s_invite_entry *)data;
					data += sizeof(s_invite_entry);
					if (data > end || data > next)
					{
						result = ONLINE_E_BAD_PACKET;
						goto done;
					}
					friends_set_invitation(state->friends, entry->id, entry->title_id, entry->session, entry->field_14);
				}
				break;
			case NEWS_ANSWERS:
				{
					s_answer_entry *entry = (s_answer_entry *)data;
					data += sizeof(s_answer_entry);
					if (data > end || data > next)
					{
						result = ONLINE_E_BAD_PACKET;
						goto done;
					}
					if (entry->accepted == 0)
						friends_change_marks(state->friends, entry->id, 0, FRIEND_REFUSED);
					else
						friends_change_marks(state->friends, entry->id, 0, FRIEND_ACCEPTED);
				}
				break;
			}
			if (data != next)
			{
				result = ONLINE_E_BAD_PACKET;
				goto done;
			}
		}
		if (data != end)
			result = ONLINE_E_BAD_PACKET;
	}
done:
	return result;
}

// Run of the task of one player: asks for news when some wait and tells the title when the list has changed. At the end it
// writes the list into the file.
// @retail 0x3b7e92
HRESULT c_client::friends_player_run(s_friends_task *task)
{
	HRESULT result;
	s_notice *data = 0;
	dword status = 0;
	players[task->player].flags |= PLAYER_BUSY;
	if (task->title_names_task != 0 && task_continue(task->title_names_task) == ONLINE_NEWS)
		players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
	switch (task->state)
	{
	case FRIENDS_STATE_SAVE_OPEN:
		result = friends_file_open(task);
		if (result != 0)
		{
			function_2d61cb(task->event);
			goto finish;
		}
		task->state = FRIENDS_STATE_SAVE;
	case FRIENDS_STATE_SAVE:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		{
			s_friends_list *list = players[task->player].friends;
			if (list != 0)
			{
				if (!friends_list_is_valid(list, 0))
					list->version = 0;
				task->list = (s_block_list *)players[task->player].friends;
				players[task->player].friends = 0;
				result = cache_store(friends_file, friends_file_task, task->list, task->list, 1);
				if (FAILED(result))
					goto failed;
			}
		}
		task->state = FRIENDS_STATE_SAVED;
	case FRIENDS_STATE_SAVED:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		if (task->list != 0)
		{
			memory_free_untagged(task->list);
			task->list = 0;
		}
		result = friends_file_close(task);
		if (FAILED(result))
			goto failed;
		task->state = FRIENDS_STATE_SAVE_CLOSE;
	case FRIENDS_STATE_SAVE_CLOSE:
		result = task_continue(friends_file_task);
		if (result != ONLINE_DONE)
			goto finish;
		friends_file_release(task);
		task->state = FRIENDS_STATE_DONE;
	case FRIENDS_STATE_DONE:
		result = ONLINE_DONE;
		goto failed;
	case FRIENDS_STATE_STOP:
		if (task->requests == 0)
		{
			task->state = FRIENDS_STATE_SAVE_OPEN;
			function_2d61cb(task->event);
			break;
		}
	case FRIENDS_STATE_RUNNING:
		if (memcmp(&players[task->player].last_session, &players[task->player].session, 8) != 0)
		{
			friends_forget_our_invitations(players[task->player].friends);
			players[task->player].last_session = players[task->player].session;
			players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
		}
		if (task->requests == 0)
		{
			if (!(players[task->player].flags & PLAYER_NEWS_FETCHED) && !(function_3cf929(task->player) & 3))
			{
				players[task->player].flags |= PLAYER_NEWS_FETCHED;
				players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
				function_2d61cb(task->event);
				break;
			}
			if (task->failed_at == 0 || function_3314b0() - task->failed_at >= RETRY_TIME)
			{
				task->failed_at = 0;
				result = friends_fetch_waiting_news(task);
				if (FAILED(result))
				{
					task->failed_at = function_3314b0();
					goto finish;
				}
				if (task->requests != 0)
					function_2d61cb(task->event);
			}
		}
		if (task->requests != 0)
		{
			qword size, total;
			result = task_continue(task->requests->request);
			if (result == 0)
				goto finish;
			if (result == ONLINE_DONE)
			{
				result = web_request_get_results(task->requests->request, (void **)&data, 0, &size, &total, &status, 0);
				if (data == 0 || status != HTTP_OK)
				{
					task->failed_at = function_3314b0();
					result = ONLINE_E_BAD_REPLY;
				}
			}
			else if (FAILED(result))
				task->failed_at = function_3314b0();
			if (SUCCEEDED(result))
			{
				if (SUCCEEDED(friends_take_news(data, size)))
					players[task->player].flags |= PLAYER_FRIENDS_CHANGED;
				else
					task->failed_at = function_3314b0();
			}
			if (task->requests != 0)
			{
				task_close(task->requests->request);
				heap_free(task->requests);
				task->requests = 0;
			}
		}
		if (task->state == FRIENDS_STATE_STOP)
		{
			task->state = FRIENDS_STATE_SAVE_OPEN;
			function_2d61cb(task->event);
			players[task->player].flags &= ~PLAYER_FRIENDS_CHANGED;
			break;
		}
		if (task->failed_at == 0 || function_3314b0() - task->failed_at >= RETRY_TIME)
		{
			result = friends_fetch_waiting_news(task);
			if (FAILED(result))
				goto failed;
		}
	default:
		result = 0;
		goto finish;
	}
	goto ready;
finish:
	if (SUCCEEDED(result))
	{
ready:
		if ((players[task->player].flags & PLAYER_FRIENDS_CHANGED) && (players[task->player].flags & PLAYER_NEWS_FETCHED) && task->state == FRIENDS_STATE_RUNNING)
		{
			players[task->player].flags &= ~PLAYER_FRIENDS_CHANGED;
			result = ONLINE_NEWS;
		}
		else
			result = 0;
		players[task->player].busy = task->state != FRIENDS_STATE_RUNNING;
	}
	else
failed:
		friends_task_clean_up(task);
	return result;
}

// Makes a task of one of the six kinds.
// @retail 0x3b82cc
HRESULT c_client::friends_make_task(s_friends_task **out, void *event, dword kind, long player)
{
	*out = (s_friends_task *)memory_allocate_cleared(sizeof(s_friends_task), FRIENDS_TASK_TAG);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->event = event;
	switch (kind)
	{
	case FRIENDS_TASK_REQUEST:
		(*out)->run = &c_client::friends_request_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_LISTS:
		(*out)->run = &c_client::friends_lists_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_SENDER:
		(*out)->run = &c_client::friends_sender_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_OF_USER:
		(*out)->run = &c_client::friends_player_run;
		(*out)->cleanup = &c_client::friends_player_task_end;
		break;
	case FRIENDS_TASK_BLOCK_LIST:
		(*out)->run = &c_client::blocked_keeper_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	case FRIENDS_TASK_GET_BLOCKED:
		(*out)->run = &c_client::blocked_get_run;
		(*out)->cleanup = &c_client::friends_task_end;
		break;
	}
	(*out)->kind = kind;
	(*out)->player = player;
	(*out)->requests = 0;
	(*out)->friends_open = 0;
	(*out)->blocked_open = 0;
	(*out)->title_names_task = 0;
	(*out)->failed_at = 0;
	(*out)->copy = 0;
	return 0;
}

// Makes the task that fetches the lists after a logon, with memory for the lists of each new player.
// @retail 0x3b839a
HRESULT c_client::friends_lists_start(s_user *users, void *event, s_friends_task **out)
{
	HRESULT result;
	s_friends_task *task = (s_friends_task *)out;   // the value is only for the compiler; the next call sets it
	dword count = 0;
	*out = 0;
	result = friends_make_task(&task, event, FRIENDS_TASK_LISTS, 0);
	if (FAILED(result))
		goto failed;
	task->state = FRIENDS_STATE_OPEN;
	task->users = users;
	for (dword i = 0; i < 4; i++)
		if (task->users[i].id != 0 && !(task->users[i].flags & GUEST_NUMBER) && !(players[i].flags & PLAYER_LISTS_FETCHED))
		{
			memset(&players[i], 0, sizeof(players[i]));
			players[i].id = task->users[i].id;
			players[i].flags |= PLAYER_NEW;
			count++;
			players[i].friends = (s_friends_list *)memory_allocate_cleared(sizeof(s_friends_list), FRIENDS_LIST_TAG);
			if (players[i].friends == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].friends->user_id = task->users[i].id;
			players[i].blocked = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), BLOCK_LIST_TAG);
			if (players[i].blocked == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].blocked->user_id = task->users[i].id;
			players[i].messages = (s_message_list *)memory_allocate_cleared(sizeof(s_message_list), MESSAGE_LIST_TAG);
			if (players[i].messages == 0)
			{
				result = E_OUTOFMEMORY;
				goto failed;
			}
			players[i].flags |= PLAYER_MESSAGES_LOADING;
			player_events[i].loading = 1;
			task->body_size += strlen(users[i].name) + 1 + sizeof(s_lists_body);
		}
	if (count > 0)
	{
		task->body = (s_lists_body *)memory_allocate(task->body_size, FRIENDS_BODY_TAG);
		if (task->body == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
		task->answer_size = count * LISTS_REPLY_SIZE + ANSWER_ROOM;
		task->answer = memory_allocate(task->answer_size, FRIENDS_BODY_TAG);
		if (task->answer == 0)
		{
			result = E_OUTOFMEMORY;
			goto failed;
		}
	}
	else
		task->state = FRIENDS_STATE_DONE;
	*out = task;
failed:
	if (FAILED(result))
		friends_task_clean_up(task);
	return result;
}

// After a change of the users: moves what is known about those who stay to their new places, frees the rest, and makes the task
// that tells the server who is gone and fetches the lists of the new ones.
// @retail 0x3b8568
HRESULT c_client::friends_change_players(long, s_user *users, void *event, s_leave_task **out)
{
	HRESULT result;
	*out = 0;
	s_leave_task *task = (s_leave_task *)memory_allocate_cleared(sizeof(s_leave_task), FRIENDS_TASK_TAG);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task_init(task);
	task->run = &c_client::friends_leave_run;
	task->cleanup = &c_client::friends_leave_end;
	task->event = event;
	task->body = (s_leave_body *)memory_allocate_cleared(4 * sizeof(s_leave_body), FRIENDS_BODY_TAG);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->count = 0;
	{
		dword i, j;
		s_player old[4];
		memcpy(old, players, sizeof(old));
		for (i = 0; i < 4; i++)
		{
			memset(&players[i], 0, sizeof(players[i]));
			players[i].flags |= PLAYER_NEW;
		}
		for (i = 0; i < 4; i++)
		{
			qword id = old[i].id;
			if (id == 0)
				continue;
			if (old[i].messages != 0 && old[i].messages->event_number != 0)
			{
				function_3cf955(i, old[i].messages->event_number);
				old[i].messages->event_number = 0;
			}
			for (j = 0; j < 4; j++)
				if (id == users[j].id && !(users[j].flags & GUEST_NUMBER))
				{
					players[j] = old[i];
					if (i != j)
					{
						if (old[i].task != 0)
							friends_task_clean_up(old[i].task);
						if (old[i].messages != 0 && old[i].messages->task != 0)
							message_task_set_user(old[i].messages->task, i, j);
					}
					goto next;
				}
			if (old[i].messages != 0)
			{
				messages_free_list(i, old[i].messages);
				old[i].messages = 0;
			}
			if (old[i].team != 0)
			{
				memory_free(old[i].team, TEAM_TAG);
				old[i].team = 0;
			}
			if (old[i].task != 0)
				friends_task_clean_up(old[i].task);
			if (old[i].friends != 0)
			{
				memory_free_untagged(old[i].friends);
				old[i].friends = 0;
			}
			if (old[i].blocked != 0)
			{
				memory_free_untagged(old[i].blocked);
				old[i].blocked = 0;
			}
			s_leave_body *body = &task->body[task->count];
			body->message = MESSAGE_LEAVE;
			body->size = 8;
			body->sequence = sequence++;
			function_3cfd65(body->address, 0);
			body->user_id = id;
			task->count++;
next:
			;
		}
	}
	result = friends_lists_start(users, event, &task->lists_task);
	if (SUCCEEDED(result))
	{
		*out = task;
		function_2d61cb(task->event);
		task = 0;
	}
done:
	if (task != 0)
		friends_leave_end(task);
	return result;
}

// Makes the task that owns the messages of the friends service.
// @retail 0x3b87be
HRESULT c_client::friends_start(void *event, s_friends_task **out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	*out = 0;
	HRESULT result = friends_make_task(&friends_task, event, FRIENDS_TASK_SENDER, 0);
	if (SUCCEEDED(result))
		*out = friends_task;
	return result;
}

// Makes the task that keeps the list of one player up to date. Reads the list from the file and waits for that; the states of
// an earlier logon are cleared.
// @retail 0x3b87f3
HRESULT c_client::friends_enumerate_start(long player, void *event, s_friends_task **out)
{
	HRESULT result;
	dword i;
	s_friends_list *list;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	*out = 0;
	s_friends_task *task = 0;
	if (friends_task == 0)
	{
		result = FRIENDS_E_NOT_STARTED;
		goto done;
	}
	result = friends_make_task(&task, event, FRIENDS_TASK_OF_USER, player);
	if (FAILED(result))
		goto failed;
	while ((result = friends_file_open(task)) == 1)
	{
		if (friends_task != 0)
		{
			result = task_continue(friends_task);
			if (FAILED(result))
				goto failed;
		}
		for (i = 0; i < 4; i++)
			if (players[i].task != 0)
			{
				result = task_continue(players[i].task);
				if (FAILED(result))
					goto failed;
				if (result == ONLINE_NEWS)
					players[i].flags |= PLAYER_FRIENDS_CHANGED;
			}
	}
	if (FAILED(result))
		goto failed;
	do
		result = task_continue(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	players[player].friends = (s_friends_list *)memory_allocate_cleared(sizeof(s_friends_list), FRIENDS_LIST_TAG);
	if (players[player].friends == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	players[player].friends->user_id = players[player].id;
	memset(&task->query, 0, sizeof(task->query));
	task->query.key = players[player].friends;
	task->query.data = players[player].friends;
	task->query.size = sizeof(s_friends_list);
	result = cache_find(friends_file, &task->query);
	if (FAILED(result))
		goto failed;
	if (task->query.found != 0)
	{
		if (task->query.more != 0)
		{
			result = cache_read(friends_file, friends_file_task, &task->query);
			if (FAILED(result))
				goto failed;
		}
	}
	else
	{
		result = E_FAIL;
		goto failed;
	}
	do
		result = task_continue(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	list = players[player].friends;
	if (players[player].flags & PLAYER_NEW)
	{
		players[player].flags &= ~(PLAYER_NEW | PLAYER_INVITES_OVER);
		for (i = 0; i < list->count; i++)
		{
			list->entries[i].state &= FRIEND_REQUEST_BITS;
			list->entries[i].title_id = 0;
			memset(&list->entries[i].session, 0, 8);
			memset(&list->entries[i].field_20, 0, 8);
			memset(&list->entries[i].invited_session, 0, 8);
		}
		friends_sort(list);
	}
	else if (players[player].flags & PLAYER_INVITES_OVER)
	{
		players[player].flags &= ~PLAYER_INVITES_OVER;
		friends_forget_our_invitations(list);
	}
	for (i = 0; i < list->count; i++)
		if (memcmp(&players[player].session, g_online_no_session, 8) != 0 && memcmp(&list->entries[i].session, &players[player].session, 8) == 0)
			list->entries[i].state &= ~FRIEND_INVITE_BITS;
	friends_file_close(task);
	do
		result = task_continue(friends_file_task);
	while (result == 0);
	if (FAILED(result))
		goto failed;
	friends_file_release(task);
	players[player].flags &= ~(PLAYER_FRIENDS_CHANGED | PLAYER_NEWS_FETCHED);
	task->state = FRIENDS_STATE_RUNNING;
	function_2d61cb(event);
	task->body_size = 0x34;
	task->body = (s_lists_body *)memory_allocate(task->body_size, FRIENDS_BODY_TAG);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	task->answer_size = 0x800;
	task->answer = memory_allocate(task->answer_size, FRIENDS_BODY_TAG);
	if (task->answer == 0)
	{
		result = E_OUTOFMEMORY;
		goto failed;
	}
	result = title_names_start(event, &task->title_names_task);
	if (FAILED(result))
		goto failed;
	messages_add_listener(&c_client::friends_message_removed, 0, player, task);
	if (event != 0)
		task->event_number = function_3cf94a(player, event);
	*out = task;
	players[player].task = task;
	goto done;
failed:
	if (task != 0)
	{
		task->state = FRIENDS_STATE_DONE;
		friends_player_task_end(task);
	}
done:
	return result;
}

// Makes the task that reads the blocked users of a player for the title.
// @retail 0x3b8b4f
HRESULT c_client::blocked_get_start(long player, long, void *event, s_friends_task **out, void *blocked, dword *count)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	*out = 0;
	*count = 0;
	memset(blocked, 0, 4000);
	s_friends_task *task = 0;
	result = friends_make_task(&task, event, FRIENDS_TASK_GET_BLOCKED, player);
	if (FAILED(result))
		goto done;
	task->state = FRIENDS_STATE_OPEN;
	task->out = blocked;
	task->out_count = count;
	task->list = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), BLOCK_LIST_TAG);
	if (task->list == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->list->user_id = players[player].id;
	function_2d61cb(event);
	*out = task;
	task = 0;
done:
	if (task != 0)
		friends_task_end(task);
	return result;
}

// Makes the task that keeps the blocked users in the file.
// @retail 0x3b8c0b
HRESULT c_client::blocked_start(void *event, s_friends_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	s_friends_task *task = 0;
	*out = 0;
	result = friends_make_task(&task, event, FRIENDS_TASK_BLOCK_LIST, 0);
	if (FAILED(result))
		goto done;
	task->state = FRIENDS_STATE_IDLE;
	task->list = (s_block_list *)memory_allocate_cleared(sizeof(s_block_list), BLOCK_LIST_TAG);
	if (task->list == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	*out = task;
	blocked_task = task;
	task = 0;
done:
	if (task != 0)
		friends_task_end(task);
	return result;
}
