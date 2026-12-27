// The online library's exported entries: each forwards to the client object. Startup and cleanup of the client,
// the results of the logon steps, the ciphered tickets, the lookup of the logon servers' names,
// and the request for a service ticket (sent as a datagram, repeated with growing timeouts).
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	void *__stdcall HeapCreate(dword, dword, dword);
	int __stdcall HeapDestroy(void *);
	dword __stdcall GetLastError();
	__declspec(dllimport) extern byte XboxHDKey[16];
}

// Results of the public functions and of the tasks: 0 = goes on
#define E_OUTOFMEMORY                  0x8007000e
#define E_FAIL                         0x80004005
#define STATUS_LOGON_FAILURE           0xc000006d  // the answer is not to be trusted: wait for another one
#define STATUS_INSUFFICIENT_RESOURCES  0xc000009a
#define ONLINE_DONE                    0x1500f0    // the task has ended well
#define ONLINE_NOT_LOGGED_ON           0x80150002
#define ONLINE_NOT_STARTED             0x80150005  // there is no client
#define ONLINE_NO_MEMORY               0x80150008
#define ONLINE_USER_REFUSED            0x80151006  // user unknown, or wrong key
#define LOGON_NAME_NOT_FOUND           0x80151903
#define LOGON_NAME_TIMEOUT             0x80151904
#define LOGON_TICKET_FAILED            0x80151908  // the ticket for users and console
#define LOGON_TICKET_TIMEOUT           0x80151909
// Error codes in the answers of the ticket servers (Kerberos, RFC 1510)
#define KDC_ERR_C_PRINCIPAL_UNKNOWN    6
#define KDC_ERR_PREAUTH_FAILED         0x18
#define KDC_ERR_PREAUTH_REQUIRED       0x19
#define KRB_AP_ERR_SKEW                0x25        // our clock is wrong; the answer has set it
// Sockets
#define AF_INET                        2
#define WSAEINPROGRESS                 0x2734
#define WSAETIMEDOUT                   0x274c
#define PORT_KERBEROS                  0x5800      // 88 in network order
// How far a step of the logon is (the two-bit fields of s_logon_task)
#define STEP_DONE                      2
#define STEP_FAILED                    3
// What became of a request for a ticket (the three-bit fields of s_logon_task)
#define REQUEST_SENT                   1
#define REQUEST_DONE                   2
#define REQUEST_REFUSED                3           // or a bad answer
#define REQUEST_NOT_SENT               4
#define REQUEST_NOT_RECEIVED           5
#define REQUEST_NO_MEMORY              6
#define REQUEST_TIMED_OUT              7
// States of the tasks that get tickets
#define TICKET_LOOKUP                  6           // waits for the address of the server
#define TICKET_ANSWER                  8           // waits for the answer, repeats the request
#define TICKET_DONE                    99
// States of the cache files
#define FILE_OPENING                   1
#define FILE_NONE                      8           // not to be used
// Services by number
#define SERVICE_PRESENCE               1
#define SERVICE_FILE_NAMES             14
#define SERVICE_PROBE                  20          // the second server that finds out the kind of router
// States of the look-up of a server
#define SERVER_NEW                     0
#define SERVER_ASKED                   1
#define SERVER_TIMED_OUT               2
#define SERVER_NOT_FOUND               3
#define SERVER_KNOWN                   4
// The kinds of router, seen from other consoles
#define NAT_OPEN                       1
#define NAT_MODERATE                   2           // the second server did not reach us
#define NAT_STRICT                     3           // a new port for each target
// User flags
#define GUEST_NUMBER                   3           // 0 = the user himself

// stores value if *slot holds expected; returns what was there
inline long exchange_if(long *slot, long value, long expected)
{
	__asm
	{
		mov eax, expected
		mov ecx, slot
		mov edx, value
		cmpxchg [ecx], edx
	}
}

#pragma pack(push, 4)
struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // low two bits: guest number
	byte unknown_0c[0x50 - 0xc];
	byte key[16];                 // 0x50
	byte unknown_60[0x10];
};

struct s_service_ticket { byte unknown_00[0x30]; dword count; };

struct s_service                  // 0x14 bytes
{
	dword id;
	dword address;
	dword port;                   // only its lower half
	long result;
	s_service_ticket *ticket;
};

struct s_address { short family; word port; dword address; byte zero[8]; };
struct s_buffer { dword size; void *data; };
struct s_overlapped { dword internal, internal_high, offset, offset_high; void *event; };

struct s_addresses                // 0x28 bytes: answer of a name lookup
{
	long status;
	dword count;
	dword list[8];
};

struct s_server                   // 0x44 bytes: a server of the logon service
{
	char name[0x18];
	long state;                   // 0x18
	s_addresses addresses;        // 0x1c
};

struct __single_inheritance c_client;
struct s_lookup;
typedef HRESULT (c_client::*lookup_callback)(s_lookup *);
struct s_lookup                   // 0x18 bytes: a task that looks up the address of a server
{
	lookup_callback run;
	void (c_client::*cleanup)(s_lookup *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	s_server *server;             // 0x10
	s_addresses *answer;          // 0x14
};

struct s_ticket                   // 0x568 bytes
{
	dword machine_id_low, machine_id_high;
	byte unknown_08[0xa8 - 8];
	void *previous;               // 0xa8: the ticket for the users before this one
	void *account;                // 0xac
	byte unknown_b0[0x568 - 0xb0];
};

struct s_receive { byte unknown_00[0x38]; };

struct s_ticket_task              // 0x670 bytes: asks for a service ticket
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	dword refused;                // 0x14
	dword attempt;                // 0x18
	dword deadline;               // 0x1c
	byte timer[0x14];             // 0x20
	long for_console;             // 0x34
	void *user;                   // 0x38
	s_lookup lookup;              // 0x3c
	s_addresses *addresses;       // 0x54
	s_overlapped send;            // 0x58
	s_buffer buffer;              // 0x6c
	s_receive receive;            // 0x74
	byte reply[0x5c0];            // 0xac
	s_ticket *ticket;             // 0x66c
};

struct s_console_task             // 0xb4 bytes: the step that logs the console and its users on
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x88 - 0x10];
	void *request;                // 0x88
	byte unknown_8c[0xa4 - 0x8c];
	dword cached;                 // 0xa4
	byte unknown_a8[4];
	void *old_ticket;             // 0xac
	void *ticket;                 // 0xb0
};

struct s_services_task            // 0x698 bytes
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x684 - 0x10];
	dword cached;                 // 0x684
	byte unknown_688[0x694 - 0x688];
	void *ticket;                 // 0x694
};

struct s_logon_task               // 0x414 bytes
{
	byte unknown_00[0xc];
	HRESULT result;               // 0xc
	byte unknown_10[0x30 - 0x10];
	dword no_network : 1;         // 0x30: from here to error the details of what went wrong
	dword unknown_console : 1;
	dword refused_console : 1;
	dword no_memory : 1;
	dword refused_user : 3;       // its lowest bit; the upper two are the state of the router
	dword machine_state : 3;      // 7
	dword ticket_state : 3;       // 10
	dword services_state : 3;     // 13
	dword machine_lookup : 2;     // 16
	dword ticket_lookup : 2;      // 18
	dword services_lookup : 2;    // 20
	dword flag_22 : 10;
	dword error;                  // 0x34
	byte unknown_38[0x4c - 0x38];
	long socket;                  // 0x4c
	byte unknown_50[0xbc - 0x50];
	long user_results[4];         // 0xbc
	s_user users[4];              // 0xcc
	s_service services[16];       // 0x28c
	dword ticket_count;           // 0x3cc
	void *tickets[16];            // 0x3d0
	dword unknown_410;
};

struct s_certificate              // of the running executable
{
	byte unknown_00[8];
	dword title_id;               // 0x8
	byte unknown_0c[0xa0 - 0xc];
	dword region;                 // 0xa0
	byte unknown_a4[8];
	dword version;                // 0xac
	byte unknown_b0[0x1d4 - 0xb0];
	dword domain;                 // 0x1d4
};

struct s_content_task { byte unknown_00[0x164]; void *file_task; byte unknown_168[8]; void *field_170; };
struct s_texts { byte unknown_00[0x14d0]; void *file_task; };
struct c_events { void events_init(void *client); };

struct s_logon_record             // 0x204 bytes: who is on, for the title started next
{
	char kind;                    // always 'L'
	byte version;
	word size;
	s_user users[4];              // 0x4
	dword services[16];           // 0x1c4
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	dword title_region;           // 0xc
	char serial[12];              // 0x10
	dword domain[2];              // 0x1c: four letters, null-terminated
	dword machine_id_low;         // 0x24
	dword machine_id_high;        // 0x28
	byte unknown_2c[0x94 - 0x2c];
	long settings;                // 0x94: the part of the hard disk that holds settings and accounts
	void *heap;                   // 0x98
	dword unknown_9c;
	byte asn_module[0x20];        // 0xa0: description of the messages of the ticket servers
	void *logon_event;            // 0xc0
	s_logon_task *current;        // 0xc4
	s_logon_task *logon;          // 0xc8
	s_logon_task *change;         // 0xcc
	s_user *online_users;         // 0xd0
	s_service services[16];       // 0xd4
	s_user users[4];              // 0x214
	s_user kept_users[4];         // 0x3d4
	dword user_count;             // 0x594
	s_user *user_list[4];         // 0x598
	byte unknown_5a8[0x5ec - 0x5a8];
	s_server servers[3];          // 0x5ec
	byte unknown_6b8[0x724 - 0x6b8];
	void *account_file, *account_file_task;   // 0x724: which user was logged on when
	dword account_file_state;     // 0x72c
	void *ticket_file, *ticket_file_task;     // 0x730
	dword ticket_file_state;      // 0x738
	byte unknown_73c[0xca8 - 0x73c];
	void *services_file, *services_file_task;   // 0xca8
	dword services_file_state;    // 0xcb0
	byte unknown_cb4[0x1398 - 0xcb4];
	s_content_task *content_task; // 0x1398
	long content_busy;            // 0x139c: the task is the search for new content
	byte unknown_13a0[0x14d8 - 0x13a0];
	void *friends_file_task;      // 0x14d8
	dword unknown_14dc;
	void *blocked_file_task;      // 0x14e0
	byte unknown_14e4[0x1580 - 0x14e4];
	c_events events;              // 0x1580
	byte unknown_1581[0x1850 - 0x1581];
	dword title_1850;             // 0x1850: the title for signed files
	dword team_title;             // 0x1854: 0 = this one
	dword title_1858;             // 0x1858: the title for messages
	dword title_count;            // 0x185c: of further titles
	byte unknown_1860[0x10];
	void *caches[13];             // 0x1870
	s_texts *texts;               // 0x18a4
	byte unknown_18a8[0x1ba0 - 0x18a8];

	HRESULT client_start(dword *heap_size);
	long client_flush_files();
	HRESULT console_get_serial(byte *serial);
	void client_stop();
	HRESULT server_lookup_get_result(s_lookup *lookup, s_addresses **addresses);
	HRESULT ticket_request_get_result(s_ticket_task *task, s_ticket **ticket);
	void console_ticket_free(s_console_task *task);
	HRESULT console_ticket_get_result(s_console_task *task, void **ticket, dword *cached);
	HRESULT services_ticket_get_result(s_services_task *task, void **ticket, dword *cached);
	void logon_drop_tickets(s_logon_task *task);
	HRESULT logon_get_result(s_logon_task *task);
	HRESULT logon_change_get_results(s_logon_task *task, long *results);
	s_user *logon_get_users();
	long logon_find_user(qword id);
	long logon_is_complete();
	long router_get_type();
	HRESULT logon_save(s_logon_record *record);
	void account_file_close();
	void ticket_file_close();
	void services_file_close();
	void ticket_key_cipher(byte *block, byte *digest);
	long ticket_key_decipher(byte *block, byte *digest);
	HRESULT server_lookup_continue(s_lookup *lookup);
	void server_lookup_cancel(s_lookup *lookup);
	HRESULT server_lookup_start(long index, void *event, s_lookup *lookup);
	HRESULT ticket_request_send(s_ticket_task *task);
	HRESULT ticket_request_continue(s_ticket_task *task);

	HRESULT service_get_info(long, long);
	HRESULT logon_start(long, long, long, long, long);
	HRESULT logon_change_start(long, long, long);
	HRESULT title_update_start(long);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	HRESULT task_close(void *task);
	long accounts_unseal(void *account, const void *vector);
	HRESULT accounts_list(long, long);
	HRESULT content_start(long, long, long);
	HRESULT match_session_get_info(long, long, long);
	HRESULT match_search_get_results(long, long, long);
	HRESULT match_search_parse(long, long, long, long);
	HRESULT match_search_results_length(long, long, long);
	HRESULT match_session_delete(qword session, long, long);
	HRESULT match_session_create(long, long, long, long, long, long, long, long);
	HRESULT match_session_update(qword, long, long, long, long, long, long, long, long);
	HRESULT match_search_start(long, long, long, long, long, long, long);
	HRESULT match_session_find(qword, long, long);
	HRESULT title_is_same(long);
	HRESULT title_is_same_publisher(long);
	HRESULT notification_get(long, long, long);
	HRESULT friends_enumerate_finish(long);
	HRESULT friends_get_title_name(long, long, long, long);
	HRESULT friends_get_accepted_invitation(long);
	HRESULT notification_set_state(qword, long, long, long, long);
	HRESULT friends_join_game(long, long);
	HRESULT blocked_block_user(long, xuid_t);
	HRESULT blocked_unblock_user(long, xuid_t);
	HRESULT friends_get_latest(long, long, long);
	HRESULT friends_remove(long, long);
	HRESULT friends_withdraw_invitations(qword, long, long, long);
	HRESULT friends_answer_request(long, long, long);
	HRESULT friends_answer_invitation(long, long, long);
	HRESULT friends_start(long, long);
	HRESULT friends_enumerate_start(long, long, long);
	HRESULT blocked_get_start(long, long, long, long, long, long);
	HRESULT blocked_start(long, long);
	HRESULT feedback_send(long, xuid_t, long, long, long, long);
	HRESULT stats_read_get_result(long, long, long, long, long);
	HRESULT stats_write_start(long, long, long, long);
	HRESULT stats_read_start(long, long, long, long);
	void *cache_get_open_task(void *);
	HRESULT cache_close(void *);
	HRESULT cache_save_and_close(void *, void *task);
	HRESULT cache_open(long kind, long compare, long event, long pooled, void **file, void **task);
	void heap_free(void *);
	HRESULT socket_transfer_get_result(s_receive *, dword *size, long flags, long buffers);
	HRESULT socket_transfer_start(s_receive *, long send);
	HRESULT socket_transfer_init(long socket, s_buffer *, long count, long flags, void *event, s_receive *);
	HRESULT ticket_encode_request(long for_console, void *user, void *data, dword *size, s_ticket *);
	HRESULT ticket_decode_reply(void *data, dword size, s_ticket *);
	void function_3cf913(void *);
	dword function_3cfbd1(dword address, dword close);
	void function_3cf990(void *timer, void *event, dword milliseconds);
	HRESULT console_get_id(dword *out);
};

extern c_client *g_online_client;
extern long g_online_client_lock;
extern const char *const g_online_ticket_server_names[3];
extern dword g_online_ticket_tries;
extern dword g_online_ticket_timeouts[];
extern const byte g_online_user_cipher_start[8], g_online_cipher_key_tail[16], g_online_cipher_key_head[16], g_online_disk_cipher_start[8], g_online_ticket_digest_key[16];

void __stdcall function_2d6426(dword milliseconds);
void __stdcall function_2d6f96(const void *key, dword key_size, const void *, dword, const void *, dword, void *digest);   // XcHMAC
long __stdcall function_2d6f9c(dword index, dword *type, void *data, dword size, dword *result_size);                     // ExQueryNonVolatileSetting
void __stdcall function_36d1f4(dword cipher, dword size, void *out, const void *in, void *table, dword encrypt, void *feedback);   // XcBlockCryptCBC
void __stdcall function_36d1fa(dword cipher, void *table, const void *key);                                               // XcKeyTable
void __stdcall function_36d200(void *key, dword size);                                                                    // XcDESKeyParity
dword __stdcall function_3314b0();
void __stdcall kerberos_init_module(void *);
int __cdecl online_print(char *, unsigned int, const char *, ...);
void *__stdcall online_allocate(dword size, dword tag);
void __stdcall online_free(void *, dword tag);
long __stdcall function_3cd125(s_server *, void *event, s_addresses **);
long __stdcall function_3cd13c(s_addresses *);
long __stdcall function_3cd263(long socket, s_buffer *, long count, dword *sent, long, const s_address *, long, s_overlapped *, long);
long __stdcall function_3cd58d(dword version, void *);
void __stdcall function_3cd688();
dword __stdcall function_3cd718();
long __stdcall function_3cf8ae();
void __stdcall function_3cf8fc(long);
long __stdcall function_3cf9d6(long disk, dword sector, void *, dword size);

// Lets a task go on. 0 = not finished yet.
// @retail 0x3a0620
HRESULT __stdcall XOnlineTaskContinue(void *task)
{
	return g_online_client->task_continue(task);
}

// Ends a task and frees it.
// @retail 0x3a062b
HRESULT __stdcall XOnlineTaskClose(void *task)
{
	return g_online_client->task_close(task);
}

// The accounts on the hard disk and on the memory units.
// @retail 0x3a0636
HRESULT __stdcall XOnlineGetUsers(long users, long count)
{
	return g_online_client->accounts_list(users, count);
}

// Starts the logon of up to four users to a list of services.
// @retail 0x3a0641
HRESULT __stdcall XOnlineLogon(long users, long services, long service_count, long event, long task)
{
	return g_online_client->logon_start(users, services, service_count, event, task);
}

// The result of the logon.
// @retail 0x3a0650
HRESULT __stdcall XOnlineLogonTaskGetResults(s_logon_task *task)
{
	return g_online_client->logon_get_result(task);
}

// Starts a change of the users who are logged on.
// @retail 0x3a065b
HRESULT __stdcall XOnlineChangeLogonUsers(long users, long event, long task)
{
	return g_online_client->logon_change_start(users, event, task);
}

// The result of the change, and one for each user.
// @retail 0x3a0666
HRESULT __stdcall XOnlineChangeLogonUsersTaskGetResults(s_logon_task *task, long *results)
{
	return g_online_client->logon_change_get_results(task, results);
}

// The four places of the users who are logged on, 0 if there is no logon.
// @retail 0x3a0671
s_user *__stdcall XOnlineGetLogonUsers()
{
	return g_online_client->logon_get_users();
}

// Result and address of a service of the logon.
// @retail 0x3a067c
HRESULT __stdcall XOnlineGetServiceInfo(long service, long info)
{
	return g_online_client->service_get_info(service, info);
}

// Writes down who is logged on, for the next title.
// @retail 0x3a0687
HRESULT __stdcall XOnlineSaveLogonState(s_logon_record *record)
{
	return g_online_client->logon_save(record);
}

// Leaves the title and starts its update program. The caller gives a number that is passed on.
// @retail 0x3a0692
HRESULT __stdcall online_launch_update(long reason)
{
	return g_online_client->title_update_start(reason);
}

// Asks whether there is new content for the title.
// @retail 0x3a069d
HRESULT __stdcall XOnlineOfferingIsNewContentAvailable(long flags, long event, long task)
{
	return g_online_client->content_start(flags, event, task);
}

// @retail 0x3a06a8
HRESULT __stdcall XOnlineMatchSessionCreate(long a, long b, long c, long d, long attribute_count, long attributes, long event, long task)
{
	return g_online_client->match_session_create(a, b, c, d, attribute_count, attributes, event, task);
}

// @retail 0x3a06b7
HRESULT __stdcall XOnlineMatchSessionUpdate(qword session, long c, long d, long e, long f, long attribute_count, long attributes, long event, long task)
{
	return g_online_client->match_session_update(session, c, d, e, f, attribute_count, attributes, event, task);
}

// @retail 0x3a06e7
HRESULT __stdcall XOnlineMatchSessionGetInfo(long answer, long session, long key)
{
	return g_online_client->match_session_get_info(answer, session, key);
}

// @retail 0x3a06f2
HRESULT __stdcall XOnlineMatchSessionDelete(qword session, long event, long task)
{
	return g_online_client->match_session_delete(session, event, task);
}

// @retail 0x3a0710
HRESULT __stdcall XOnlineMatchSessionFindFromID(qword session, long event, long task)
{
	return g_online_client->match_session_find(session, event, task);
}

// @retail 0x3a072e
HRESULT __stdcall XOnlineMatchSearch(long view, long row_count, long attribute_count, long attributes, long answer_limit, long event, long task)
{
	return g_online_client->match_search_start(view, row_count, attribute_count, attributes, answer_limit, event, task);
}

// @retail 0x3a073d
HRESULT __stdcall XOnlineMatchSearchGetResults(long task, long rows, long count)
{
	return g_online_client->match_search_get_results(task, rows, count);
}

// @retail 0x3a0748
HRESULT __stdcall XOnlineMatchSearchParse(long row, long size, long columns, long out)
{
	return g_online_client->match_search_parse(row, size, columns, out);
}

// @retail 0x3a0753
HRESULT __stdcall XOnlineMatchSearchResultsLen(long rows, long count, long columns)
{
	return g_online_client->match_search_results_length(rows, count, columns);
}

// True for the number of the running title.
// @retail 0x3a075e
HRESULT __stdcall XOnlineTitleIdIsSameTitle(long title_id)
{
	return g_online_client->title_is_same(title_id);
}

// True if the upper half of a title's number is that of the running title.
// @retail 0x3a0769
HRESULT __stdcall online_title_id_is_same_publisher(long title_id)
{
	return g_online_client->title_is_same_publisher(title_id);
}

// Sets what others see of a user: his state, his game and some data of the title.
// @retail 0x3a0774
HRESULT __stdcall XOnlineNotificationSetState(qword user_and_state, long session_low, long session_high, long size, long data)
{
	return g_online_client->notification_set_state(user_and_state, session_low, session_high, size, data);
}

// @retail 0x3a0798
HRESULT __stdcall XOnlineGetNotificationEx(long user, long notice, long flags)
{
	return g_online_client->notification_get(user, notice, flags);
}

// @retail 0x3a07a3
HRESULT __stdcall XOnlineFriendsStartup(long event, long task)
{
	return g_online_client->friends_start(event, task);
}

// @retail 0x3a07ae
HRESULT __stdcall XOnlineFriendsEnumerate(long user, long event, long task)
{
	return g_online_client->friends_enumerate_start(user, event, task);
}

// @retail 0x3a07b9
HRESULT __stdcall XOnlineFriendsEnumerateFinish(long task)
{
	return g_online_client->friends_enumerate_finish(task);
}

// @retail 0x3a07c4
HRESULT __stdcall XOnlineFriendsGetLatest(long user, long count, long friends)
{
	return g_online_client->friends_get_latest(user, count, friends);
}

// @retail 0x3a07cf
HRESULT __stdcall XOnlineFriendsGetTitleName(long text_id, long language, long size, long text)
{
	return g_online_client->friends_get_title_name(text_id, language, size, text);
}

// @retail 0x3a07da
HRESULT __stdcall XOnlineFriendsRemove(long user, long who)
{
	return g_online_client->friends_remove(user, who);
}

// The game calls it by this name, but it only takes invitations back; sending them is `XOnlineGameInviteSend`.
// @retail 0x3a07e5
HRESULT __stdcall XOnlineFriendsGameInvite(qword user_and_session, long session_high, long count, long friends)
{
	return g_online_client->friends_withdraw_invitations(user_and_session, session_high, count, friends);
}

// @retail 0x3a0806
HRESULT __stdcall XOnlineFriendsAnswerRequest(long user, long who, long answer)
{
	return g_online_client->friends_answer_request(user, who, answer);
}

// @retail 0x3a0811
HRESULT __stdcall XOnlineFriendsAnswerGameInvite(long user, long friend_, long answer)
{
	return g_online_client->friends_answer_invitation(user, friend_, answer);
}

// @retail 0x3a081c
HRESULT __stdcall XOnlineFriendsJoinGame(long user, long friend_)
{
	return g_online_client->friends_join_game(user, friend_);
}

// @retail 0x3a0827
HRESULT __stdcall XOnlineFriendsGetAcceptedGameInvite(long invite)
{
	return g_online_client->friends_get_accepted_invitation(invite);
}

// @retail 0x3a0832
HRESULT __stdcall XOnlineMutelistGet(long user, long unused, long event, long task, long blocked, long count)
{
	return g_online_client->blocked_get_start(user, unused, event, task, blocked, count);
}

// @retail 0x3a0841
HRESULT __stdcall XOnlineMutelistStartup(long event, long task)
{
	return g_online_client->blocked_start(event, task);
}

// @retail 0x3a084c
HRESULT __stdcall XOnlineMutelistAdd(long user, xuid_t who)
{
	return g_online_client->blocked_block_user(user, who);
}

// @retail 0x3a086e
HRESULT __stdcall XOnlineMutelistRemove(long user, xuid_t who)
{
	return g_online_client->blocked_unblock_user(user, who);
}

// @retail 0x3a0890
HRESULT __stdcall XOnlineFeedbackSend(long user, xuid_t about, long kind, long text, long event, long task)
{
	return g_online_client->feedback_send(user, about, kind, text, event, task);
}

// @retail 0x3a08c0
HRESULT __stdcall XOnlineStatWrite(long row_count, long rows, long event, long task)
{
	return g_online_client->stats_write_start(row_count, rows, event, task);
}

// @retail 0x3a08cb
HRESULT __stdcall XOnlineStatRead(long row_count, long rows, long event, long task)
{
	return g_online_client->stats_read_start(row_count, rows, event, task);
}

// @retail 0x3a08d6
HRESULT __stdcall XOnlineStatReadGetResult(long task, long row_count, long rows, long room, long out)
{
	return g_online_client->stats_read_get_result(task, row_count, rows, room, out);
}

// The number of the console's account, in two halves; 0 before the console has one.
// @retail 0x3a08e5
HRESULT c_client::console_get_id(dword *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	out[0] = machine_id_low;
	out[1] = machine_id_high;
	return 0;
}

__forceinline long get_settings(long disk, dword sector, void *data, dword size)
{
	return function_3cf9d6(disk, sector, data, size);
}

// Sets up the client: heap, title, names of the ticket servers, the saved account of the console, the file with the users of
// earlier logons.
// @retail 0x3a0904
HRESULT c_client::client_start(dword *heap_size)
{
	byte sector[0x1ec];

	if (heap_size != 0 && *heap_size != 0)
		heap = HeapCreate(0, 0x1000, *heap_size);
	else
		heap = HeapCreate(0, 0x1000, 0x20000);
	if (heap == 0)
		return E_OUTOFMEMORY;

	s_certificate *certificate = *(s_certificate **)0x10118;
	title_id = certificate->title_id;
	title_version = certificate->version;
	title_region = certificate->region;
	if (certificate->domain != 0)
		domain[0] = certificate->domain;
	memcpy(serial, "999999999999", 12);
	title_1850 = title_id;
	team_title = 0;
	title_1858 = title_id;
	title_count = 0;
	for (dword i = 0; i < 3; i++)
		online_print(servers[i].name, sizeof(servers[i].name), g_online_ticket_server_names[i], *(char *)domain == 0 ? "" : ".", domain);

	settings = function_3cf8ae();
	if (settings == -1)
		return E_FAIL;
	if (FAILED(cache_open(0, 0, 0, 0, &account_file, &account_file_task)))
		account_file_close();
	else
		account_file_state = FILE_OPENING;
	if (get_settings(settings, (domain[0] == 'VRSG' ? 12 : 0) + 1, sector, sizeof(sector)) != 0)
	{
		memcpy(&machine_id_low, sector, 0x70);
		if (accounts_unseal(&machine_id_low, g_online_user_cipher_start) == 0)
			memset(&machine_id_low, 0, 0x6c);
	}
	kerberos_init_module(asn_module);
	function_3cf913(this);
	references = 1;
	return 0;
}

// Ends the work on all cache files and writes them out, before the end or a restart. True if no file of friends, texts or
// content was busy.
// @retail 0x3a0a96
long c_client::client_flush_files()
{
	long idle = 1;
	if (account_file_task != 0)
		task_close(account_file_task);
	if (ticket_file_task != 0)
		task_close(ticket_file_task);
	if (services_file_task != 0)
		task_close(services_file_task);
	if (friends_file_task != 0)
	{
		task_close(friends_file_task);
		idle = 0;
	}
	if (blocked_file_task != 0)
	{
		task_close(blocked_file_task);
		idle = 0;
	}
	if (texts != 0 && texts->file_task != 0)
	{
		task_close(texts->file_task);
		idle = 0;
	}
	if (content_task != 0)
	{
		if (content_busy == 0)
		{
			if (content_task->file_task != 0)
			{
				task_close(content_task->file_task);
				idle = 0;
			}
			if (content_task->field_170 != 0)
			{
				task_close(content_task->field_170);
				idle = 0;
			}
		}
		else if (content_task->file_task != 0)
		{
			task_close(content_task->file_task);
			idle = 0;
		}
	}
	for (int i = 0; i < 13; i++)
	{
		if (caches[i] != 0)
		{
			if (FAILED(cache_close(caches[i])))
			{
				void *task = cache_get_open_task(caches[i]);
				if (task != 0 && SUCCEEDED(cache_save_and_close(caches[i], task)))
					while (task_continue(task) == 0)
						;
			}
			caches[i] = 0;
		}
	}
	return idle;
}

// The twelve digits of the serial number.
// @retail 0x3a0bc4
HRESULT c_client::console_get_serial(byte *serial)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = 0;
	dword type;
	long status = function_2d6f9c(0x100, &type, serial, 12, (dword *)&serial);
	if (status != 0)
		result = status;
	return result;
}

// Gives back what client_start has set up.
// @retail 0x3a0bfa
void c_client::client_stop()
{
	if (settings != -1)
		function_3cf8fc(settings);
	account_file_close();
	client_flush_files();
	HeapDestroy(heap);
	heap = 0;
	function_3cf913(0);
}

__forceinline HRESULT last_error()
{
	HRESULT result = HRESULT_FROM_WIN32(GetLastError());
	if (SUCCEEDED(result))
		result = E_FAIL;
	return result;
}

// Starts the network and makes the client; further calls only count.
// @retail 0x3a0c39
HRESULT __stdcall XOnlineStartup(dword *heap_size)
{
	byte network[0x190];

	while (try_lock(&g_online_client_lock) != 0)
		function_2d6426(0);
	HRESULT result = 0;
	if (function_3cd58d(0x200, network) != 0)
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		if (SUCCEEDED(result))
			result = E_FAIL;
	}
	if (result == 0)
	{
		c_client *client = g_online_client;
		if (client == 0)
		{
			client = (c_client *)online_allocate(sizeof(c_client), 0x8001);
			if (client == 0)
				result = E_OUTOFMEMORY;
			else
			{
				memset(client, 0, sizeof(c_client));
				result = client->client_start(heap_size);
				if (FAILED(result))
				{
					client->client_stop();
					online_free(client, 0x8001);
					client = 0;
				}
				else
					g_online_client = client;
			}
		}
		else
			client->references++;
		if (FAILED(result))
			function_3cd688();
		else
			client->events.events_init(client);
	}
	g_online_client_lock = 0;
	return result;
}

// The last call for a client frees it.
// @retail 0x3a0d36
HRESULT __stdcall XOnlineCleanup()
{
	HRESULT result = 0;
	while (try_lock(&g_online_client_lock) != 0)
		function_2d6426(0);
	c_client *client = g_online_client;
	if (client == 0)
		result = ONLINE_NOT_STARTED;
	else
	{
		client->events.events_init(0);
		if (--client->references == 0)
		{
			client->client_stop();
			online_free(client, 0x8001);
			g_online_client = 0;
		}
		function_3cd688();
	}
	g_online_client_lock = 0;
	return result;
}

// The addresses of the server if its name was found.
// @retail 0x3a0da5
HRESULT c_client::server_lookup_get_result(s_lookup *lookup, s_addresses **addresses)
{
	if (lookup->result == ONLINE_DONE)
		*addresses = &lookup->server->addresses;
	else
		*addresses = 0;
	return lookup->result;
}

// Hands over the ticket; the one it was built on is freed.
// @retail 0x3a0dcd
HRESULT c_client::ticket_request_get_result(s_ticket_task *task, s_ticket **ticket)
{
	if (task->result == ONLINE_DONE)
	{
		if (task->ticket->previous != 0)
		{
			heap_free(task->ticket->previous);
			task->ticket->previous = 0;
		}
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// Cleanup of the task that gets the ticket for users and console.
// @retail 0x3a0e21
void c_client::console_ticket_free(s_console_task *task)
{
	if (task->request != 0)
		task_close(task->request);
	if (task->old_ticket != 0)
		heap_free(task->old_ticket);
	if (task->ticket != 0)
		heap_free(task->ticket);
	heap_free(task);
}

// Hands over the ticket, and says whether it is a saved one.
// @retail 0x3a0e6a
HRESULT c_client::console_ticket_get_result(s_console_task *task, void **ticket, dword *cached)
{
	if (task->result == ONLINE_DONE)
	{
		*cached = task->cached;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// Hands over the ticket of the services, and says whether it is a saved one.
// @retail 0x3a0ea2
HRESULT c_client::services_ticket_get_result(s_services_task *task, void **ticket, dword *cached)
{
	if (task->result == ONLINE_DONE)
	{
		*cached = task->cached;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// Forgets the tickets of the services that a logon has so far.
// @retail 0x3a0eda
void c_client::logon_drop_tickets(s_logon_task *task)
{
	dword i;
	for (i = 0; i < task->ticket_count; i++)
		heap_free(task->tickets[i]);
	task->ticket_count = 0;
	for (i = 0; i < 16; i++)
		task->services[i].result = 1;
}

// @retail 0x3a0f2c
HRESULT c_client::logon_get_result(s_logon_task *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	return task->result;
}

// The result of a change of users, and one for each user.
// @retail 0x3a0f41
HRESULT c_client::logon_change_get_results(s_logon_task *task, long *results)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (results != 0)
		memcpy(results, task->user_results, sizeof(task->user_results));
	return task->result;
}

// @retail 0x3a0f6c
s_user *c_client::logon_get_users()
{
	if (this == 0)
		return 0;
	return online_users;
}

// The place of a user who is logged on himself, not as a guest; -1 = none.
// @retail 0x3a0f7a
long c_client::logon_find_user(qword id)
{
	for (dword i = 0; i < 4; i++)
		if (online_users[i].id == id && !(online_users[i].flags & GUEST_NUMBER))
			return i;
	return -1;
}

// True once a logon has come to its end and its users are known.
// @retail 0x3a0fa8
long c_client::logon_is_complete()
{
	if (this == 0)
		return 0;
	return online_users != 0;
}

// How the home router treats other consoles: 1 open, 2 moderate, 3 strict. Also 1 as long as that is not known.
// @retail 0x3a0fb8
long c_client::router_get_type()
{
	long result = NAT_OPEN;
	if (this == 0)
		return NAT_OPEN;

	union { byte bytes[4]; dword value; } address = { 0 };
	long other_service = 0;
	dword close = 0;
	for (int i = 0; i < 16; i++)
	{
		if (services[i].id == SERVICE_PROBE)
		{
			if (FAILED(services[i].result))
				return NAT_OPEN;
			address.value = services[i].address;
			close = services[i].ticket->count == 1;
		}
		else if (SUCCEEDED(services[i].result))
			other_service = 1;
	}
	// without the two services, or as long as the probe runs, the answer is "open"
	if (address.value != 0 && other_service)
	{
		switch (function_3cfbd1(address.value, close))
		{
		case 0:
		case 1:
			return NAT_OPEN;
		case 3:
			result = NAT_STRICT;
			break;
		case 2:
			result = NAT_MODERATE;
			break;
		}
	}
	else
		result = NAT_OPEN;
	return result;
}

// Writes users and services of the logon into a record for the title that is started next.
// @retail 0x3a105a
HRESULT c_client::logon_save(s_logon_record *record)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (logon == 0)
		result = ONLINE_NOT_LOGGED_ON;
	else
	{
		memset(record, 0, sizeof(*record));
		record->kind = 'L';
		record->version = 1;
		record->size = sizeof(*record);
		if (online_users != 0)
			memcpy(record->users, online_users, sizeof(record->users));
		else
			memcpy(record->users, logon->users, sizeof(record->users));
		dword *ids = record->services;   // without those that the logon adds by itself
		dword count = 0;
		for (dword i = 0; i < 16; i++)
		{
			dword id = logon->services[i].id;
			if (id != 0 && id != SERVICE_PRESENCE && id != SERVICE_FILE_NAMES)
				ids[count++] = id;
		}
	}
	return result;
}

// Closes the file that says which user was logged on when. It is not used any more then.
// @retail 0x3a10f7
void c_client::account_file_close()
{
	if (account_file_task != 0)
	{
		task_close(account_file_task);
		account_file_task = 0;
	}
	if (account_file != 0)
	{
		cache_close(account_file);
		account_file = 0;
	}
	account_file_state = FILE_NONE;
}

// Closes the file with the tickets for users and console. It is not used any more then.
// @retail 0x3a1134
void c_client::ticket_file_close()
{
	if (ticket_file_task != 0)
	{
		task_close(ticket_file_task);
		ticket_file_task = 0;
	}
	if (ticket_file != 0)
	{
		cache_close(ticket_file);
		ticket_file = 0;
	}
	ticket_file_state = FILE_NONE;
}

// Closes the file with the tickets of the services. It is not used any more then.
// @retail 0x3a1171
void c_client::services_file_close()
{
	if (services_file_task != 0)
	{
		task_close(services_file_task);
		services_file_task = 0;
	}
	if (services_file != 0)
	{
		cache_close(services_file);
		services_file = 0;
	}
	services_file_state = FILE_NONE;
}

// @retail 0x3a11ae
long __stdcall XOnlineGetNatType()
{
	return g_online_client->router_get_type();
}

// the start value of the cipher, which it changes
struct s_feedback { dword words[2]; };

// ciphers 16 bytes with DES; the three keys are made of a secret of 16 bytes
__forceinline void cipher_block(byte *block, const byte *secret, const byte *start, long encrypt)
{
	byte key[24];
	byte table[0x180];
	s_feedback feedback = *(const s_feedback *)start;
	function_2d6f96(g_online_cipher_key_head, 16, secret, 16, 0, 0, key);
	function_2d6f96(g_online_cipher_key_tail, 16, secret, 16, 0, 0, key + 4);
	function_36d200(key, sizeof(key));
	function_36d1fa(1, table, key);
	function_36d1f4(1, 16, block, block, table, encrypt, &feedback);
}

// ciphers the block with the keys of all users, then with the key of the hard disk; the digest is of the plain block
// @retail 0x3a11b9
void c_client::ticket_key_cipher(byte *block, byte *digest)
{
	function_2d6f96(g_online_ticket_digest_key, 16, block, 16, 0, 0, digest);
	for (dword i = 0; i < user_count; i++)
		cipher_block(block, user_list[i]->key, g_online_user_cipher_start, 1);
	cipher_block(block, XboxHDKey, g_online_disk_cipher_start, 1);
}

// the way back; tells whether the digest fits
// @retail 0x3a1308
long c_client::ticket_key_decipher(byte *block, byte *digest)
{
	byte key[24];
	byte table[0x180];
	byte own_digest[20];

	{
		const byte *secret = XboxHDKey;
		s_feedback feedback = *(const s_feedback *)g_online_disk_cipher_start;
		function_2d6f96(g_online_cipher_key_head, 16, secret, 16, 0, 0, key);
		function_2d6f96(g_online_cipher_key_tail, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	for (long i = user_count - 1; i >= 0; i--)
	{
		const byte *secret = user_list[i]->key;
		s_feedback feedback = *(const s_feedback *)g_online_user_cipher_start;
		function_2d6f96(g_online_cipher_key_head, 16, secret, 16, 0, 0, key);
		function_2d6f96(g_online_cipher_key_tail, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	function_2d6f96(g_online_ticket_digest_key, 16, block, 16, 0, 0, own_digest);
	return memcmp(own_digest, digest, sizeof(own_digest)) == 0;
}

// Looks whether the name service has answered and notes the result at the server.
// @retail 0x3a1459
HRESULT c_client::server_lookup_continue(s_lookup *lookup)
{
	s_server *server = lookup->server;
	s_addresses *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer == 0)
		{
			dword state = server->state;
			if (state >= SERVER_KNOWN)
				lookup->result = ONLINE_DONE;
			else if (state == SERVER_TIMED_OUT)
				lookup->result = LOGON_NAME_TIMEOUT;
			else if (state == SERVER_NOT_FOUND)
				lookup->result = LOGON_NAME_NOT_FOUND;
		}
		else if (answer->status != WSAEINPROGRESS)
		{
			if (answer->status == 0)
			{
				memcpy(&server->addresses, answer, sizeof(server->addresses));
				server->state = SERVER_KNOWN;
				lookup->result = ONLINE_DONE;
			}
			else if (answer->status == WSAETIMEDOUT)
			{
				current->error = WSAETIMEDOUT;
				server->state = SERVER_TIMED_OUT;
				lookup->result = LOGON_NAME_TIMEOUT;
			}
			else
			{
				current->error = answer->status;
				server->state = SERVER_NOT_FOUND;
				lookup->result = LOGON_NAME_NOT_FOUND;
			}
			lookup->answer = 0;
			function_3cd13c(answer);
		}
	}
	return lookup->result;
}

// Gives up a look-up that still runs.
// @retail 0x3a1512
void c_client::server_lookup_cancel(s_lookup *lookup)
{
	s_addresses *answer = lookup->answer;
	if (lookup->result == 0)
	{
		if (answer != 0)
		{
			function_3cd13c(answer);
			lookup->server->state = SERVER_NEW;
		}
		lookup->result = LOGON_NAME_TIMEOUT;
	}
	lookup->answer = 0;
	lookup->server = 0;
}

// Looks up a ticket server: 0 for accounts of consoles, 1 for the ticket of users and console, 2 for the services. An earlier
// success is used again.
// @retail 0x3a1544
HRESULT c_client::server_lookup_start(long index, void *event, s_lookup *lookup)
{
	HRESULT result = 0;
	memset(lookup, 0, sizeof(*lookup));
	s_server *server = &servers[index];
	task_init(lookup);
	lookup->result = 0;
	lookup->run = &c_client::server_lookup_continue;
	lookup->cleanup = &c_client::server_lookup_cancel;
	lookup->server = server;
	for (;;)
	{
		switch ((dword)exchange_if(&server->state, SERVER_ASKED, SERVER_NEW))
		{
		case SERVER_NOT_FOUND:
			exchange_if(&server->state, SERVER_NEW, SERVER_NOT_FOUND);
			continue;
		case SERVER_TIMED_OUT:
			exchange_if(&server->state, SERVER_NEW, SERVER_TIMED_OUT);
			continue;
		case SERVER_ASKED:
			lookup->result = 0;
			result = 0;
			break;
		case SERVER_KNOWN:
		case 5:
			lookup->result = ONLINE_DONE;
			result = 0;
			break;
		case SERVER_NEW:
		{
			lookup->event = event;
			HRESULT status = function_3cd125(server, event, &lookup->answer);
			if (status != 0 || lookup->answer == 0)
			{
				server->state = SERVER_NOT_FOUND;
				lookup->answer = 0;
				status = LOGON_NAME_NOT_FOUND;
			}
			result = status;
			lookup->result = status;
			break;
		}
		}
		break;
	}
	return result;
}

__forceinline long send_to(long socket, s_buffer *buffers, long count, dword *sent, long flags, const s_address *address, long address_size, s_overlapped *overlapped, long done)
{
	return function_3cd263(socket, buffers, count, sent, flags, address, address_size, overlapped, done);
}

// Sends the request as a datagram. Each try goes to the next address of the server.
// @retail 0x3a1630
HRESULT c_client::ticket_request_send(s_ticket_task *task)
{
	byte data[0x5c0];
	dword size = sizeof(data);

	HRESULT result = ticket_encode_request(task->for_console, task->user, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
	}
	else
	{
		s_address address;
		address.family = AF_INET;
		address.address = task->addresses->list[task->attempt % task->addresses->count];
		address.port = PORT_KERBEROS;
		s_buffer buffer;
		buffer.size = size;
		buffer.data = data;
		task->send.event = task->event;
		if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == -1)
		{
			current->ticket_state = REQUEST_NOT_SENT;
			current->error = function_3cd718();
			result = LOGON_TICKET_FAILED;
		}
		else
		{
			current->ticket_state = REQUEST_SENT;
			task->deadline = function_3314b0() + g_online_ticket_timeouts[task->attempt];
			function_3cf990(task->timer, task->event, g_online_ticket_timeouts[task->attempt]);
		}
	}
	return result;
}

// Waits for the address, then for the answer. The request is repeated after a time without answer, and up to twice if our clock
// was wrong or the server wants proof of the key.
// @retail 0x3a174c
HRESULT c_client::ticket_request_continue(s_ticket_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case TICKET_LOOKUP:
		result = server_lookup_continue(&task->lookup);
		if (result == ONLINE_DONE)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->ticket_lookup = STEP_DONE;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			socket_transfer_init(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			result = ticket_request_send(task);
			if (FAILED(result))
			{
				task->result = result;
				break;
			}
			result = socket_transfer_start(&task->receive, 0);
			if (FAILED(result))
			{
				current->ticket_state = REQUEST_NOT_SENT;
				current->error = result;
				task->result = LOGON_TICKET_FAILED;
				break;
			}
			task->state = TICKET_ANSWER;
		}
		else if (FAILED(result))
		{
			current->ticket_lookup = STEP_FAILED;
			task->result = result;
		}
		break;
	case TICKET_ANSWER:
		result = task_continue(&task->receive);
		if (result == ONLINE_DONE)
		{
			dword size = 0;
			socket_transfer_get_result(&task->receive, &size, 0, 0);
			result = ticket_decode_reply(task->reply, size, task->ticket);
			dword code = result & 0xffff;
			if (code == KRB_AP_ERR_SKEW || code == KDC_ERR_PREAUTH_REQUIRED)
			{
				if (task->refused < 2)
				{
					task->refused++;
					result = ticket_request_send(task);
					if (FAILED(result))
					{
						task->result = result;
						break;
					}
					result = socket_transfer_start(&task->receive, 0);
					if (FAILED(result))
					{
						current->ticket_state = REQUEST_NOT_SENT;
						current->error = result;
						task->result = LOGON_TICKET_FAILED;
						break;
					}
				}
				else
				{
					current->ticket_state = REQUEST_REFUSED;
					current->error = result;
					task->result = LOGON_TICKET_FAILED;
					break;
				}
			}
			else if (result == STATUS_LOGON_FAILURE)
			{
				result = socket_transfer_start(&task->receive, 0);
				if (FAILED(result))
				{
					current->ticket_state = REQUEST_NOT_SENT;
					current->error = result;
					task->result = LOGON_TICKET_FAILED;
					break;
				}
			}
			else if (result == STATUS_INSUFFICIENT_RESOURCES)
			{
				current->ticket_state = REQUEST_NO_MEMORY;
				task->result = ONLINE_NO_MEMORY;
				break;
			}
			else if (FAILED(result))
			{
				current->ticket_state = REQUEST_REFUSED;
				current->error = result;
				if (task->for_console == 0 && (code == KDC_ERR_C_PRINCIPAL_UNKNOWN || code == KDC_ERR_PREAUTH_FAILED))
				{
					current->refused_user |= 1;
					task->result = ONLINE_USER_REFUSED;
					break;
				}
				task->result = LOGON_TICKET_FAILED;
				break;
			}
			else
			{
				current->ticket_state = REQUEST_DONE;
				task->state = TICKET_DONE;
				task->result = ONLINE_DONE;
				if (task->ticket->account != 0)
				{
					heap_free(task->ticket->account);
					task->ticket->account = 0;
				}
			}
		}
		else if (FAILED(result))
		{
			current->ticket_state = REQUEST_NOT_RECEIVED;
			current->error = result;
			task->result = LOGON_TICKET_FAILED;
		}
		else if (function_3314b0() >= task->deadline)
		{
			task->attempt++;
			if (task->attempt >= g_online_ticket_tries)
			{
				current->ticket_state = REQUEST_TIMED_OUT;
				task->result = LOGON_TICKET_TIMEOUT;
			}
			else
			{
				result = ticket_request_send(task);
				if (FAILED(result))
					task->result = result;
			}
		}
		break;
	}
	if (task->result != 0)
		task->state = TICKET_DONE;
	return task->result;
}
