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
struct c_events { void function_3bbcd3(void *client); };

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

	HRESULT function_3a0904(dword *heap_size);
	long function_3a0a96();
	HRESULT function_3a0bc4(byte *serial);
	void function_3a0bfa();
	HRESULT function_3a0da5(s_lookup *lookup, s_addresses **addresses);
	HRESULT function_3a0dcd(s_ticket_task *task, s_ticket **ticket);
	void function_3a0e21(s_console_task *task);
	HRESULT function_3a0e6a(s_console_task *task, void **ticket, dword *cached);
	HRESULT function_3a0ea2(s_services_task *task, void **ticket, dword *cached);
	void function_3a0eda(s_logon_task *task);
	HRESULT function_3a0f2c(s_logon_task *task);
	HRESULT function_3a0f41(s_logon_task *task, long *results);
	s_user *function_3a0f6c();
	long function_3a0f7a(qword id);
	long function_3a0fa8();
	long function_3a0fb8();
	HRESULT function_3a105a(s_logon_record *record);
	void function_3a10f7();
	void function_3a1134();
	void function_3a1171();
	void function_3a11b9(byte *block, byte *digest);
	long function_3a1308(byte *block, byte *digest);
	HRESULT function_3a1459(s_lookup *lookup);
	void function_3a1512(s_lookup *lookup);
	HRESULT function_3a1544(long index, void *event, s_lookup *lookup);
	HRESULT function_3a1630(s_ticket_task *task);
	HRESULT function_3a174c(s_ticket_task *task);

	HRESULT function_3a38b7(long, long);
	HRESULT function_3a4fd5(long, long, long, long, long);
	HRESULT function_3a55d3(long, long, long);
	HRESULT function_3b05ef(long);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b0670(void *task);
	long function_3b07d9(void *account, const void *vector);
	HRESULT function_3b0a87(long, long);
	HRESULT function_3b0fbe(long, long, long);
	HRESULT function_3b314c(long, long, long);
	HRESULT function_3b317e(long, long, long);
	HRESULT function_3b31f8(long, long, long, long);
	HRESULT function_3b32f9(long, long, long);
	HRESULT function_3b381f(qword session, long, long);
	HRESULT function_3b3a94(long, long, long, long, long, long, long, long);
	HRESULT function_3b3b0f(qword, long, long, long, long, long, long, long, long);
	HRESULT function_3b3b64(long, long, long, long, long, long, long);
	HRESULT function_3b3b7a(qword, long, long);
	HRESULT function_3b4740(long);
	HRESULT function_3b474f(long);
	HRESULT function_3b4763(long, long, long);
	HRESULT function_3b499a(long);
	HRESULT function_3b49bd(long, long, long, long);
	HRESULT function_3b49ce(long);
	HRESULT function_3b594b(qword, long, long, long, long);
	HRESULT function_3b5b90(long, long);
	HRESULT function_3b5bd8(long, xuid_t);
	HRESULT function_3b5cf4(long, xuid_t);
	HRESULT function_3b65f8(long, long, long);
	HRESULT function_3b6d0e(long, long);
	HRESULT function_3b6e23(qword, long, long, long);
	HRESULT function_3b7003(long, long, long);
	HRESULT function_3b71e4(long, long, long);
	HRESULT function_3b87be(long, long);
	HRESULT function_3b87f3(long, long, long);
	HRESULT function_3b8b4f(long, long, long, long, long, long);
	HRESULT function_3b8c0b(long, long);
	HRESULT function_3b8efe(long, xuid_t, long, long, long, long);
	HRESULT function_3ba817(long, long, long, long, long);
	HRESULT function_3bb567(long, long, long, long);
	HRESULT function_3bb741(long, long, long, long);
	void *function_3beca2(void *);
	HRESULT function_3bf685(void *);
	HRESULT function_3c0596(void *, void *task);
	HRESULT function_3c0ff8(long kind, long compare, long event, long pooled, void **file, void **task);
	void function_3c210d(void *);
	HRESULT function_3c2282(s_receive *, dword *size, long flags, long buffers);
	HRESULT function_3c248a(s_receive *, long send);
	HRESULT function_3c2507(long socket, s_buffer *, long count, long flags, void *event, s_receive *);
	HRESULT function_3c3d33(long for_console, void *user, void *data, dword *size, s_ticket *);
	HRESULT function_3c406d(void *data, dword size, s_ticket *);
	void function_3cf913(void *);
	dword function_3cfbd1(dword address, dword close);
	void function_3cf990(void *timer, void *event, dword milliseconds);
};

extern c_client *data_48480c;
extern long data_484810;
extern const char *const data_4653c0[3];
extern dword data_4653cc;
extern dword data_4653d4[];
extern const byte data_56ae28[8], data_56ae58[16], data_56ae6c[16], data_56ae80[8], data_56ae8c[16];

void __stdcall function_2d6426(dword milliseconds);
void __stdcall function_2d6f96(const void *key, dword key_size, const void *, dword, const void *, dword, void *digest);   // XcHMAC
long __stdcall function_2d6f9c(dword index, dword *type, void *data, dword size, dword *result_size);                     // ExQueryNonVolatileSetting
void __stdcall function_36d1f4(dword cipher, dword size, void *out, const void *in, void *table, dword encrypt, void *feedback);   // XcBlockCryptCBC
void __stdcall function_36d1fa(dword cipher, void *table, const void *key);                                               // XcKeyTable
void __stdcall function_36d200(void *key, dword size);                                                                    // XcDESKeyParity
dword __stdcall function_3314b0();
void __stdcall function_3bbd36(void *);
int __cdecl function_3c1133(char *, unsigned int, const char *, ...);
void *__stdcall function_3c205d(dword size, dword tag);
void __stdcall function_3c2073(void *, dword tag);
long __stdcall function_3cd125(s_server *, void *event, s_addresses **);
long __stdcall function_3cd13c(s_addresses *);
long __stdcall function_3cd263(long socket, s_buffer *, long count, dword *sent, long, const s_address *, long, s_overlapped *, long);
long __stdcall function_3cd58d(dword version, void *);
void __stdcall function_3cd688();
dword __stdcall function_3cd718();
long __stdcall function_3cf8ae();
void __stdcall function_3cf8fc(long);
long __stdcall function_3cf9d6(long disk, dword sector, void *, dword size);

HRESULT __stdcall function_3a0620(void *task)
{
	return data_48480c->function_3b065b(task);
}

HRESULT __stdcall function_3a062b(void *task)
{
	return data_48480c->function_3b0670(task);
}

HRESULT __stdcall function_3a0636(long users, long count)
{
	return data_48480c->function_3b0a87(users, count);
}

HRESULT __stdcall function_3a0641(long users, long services, long service_count, long event, long task)
{
	return data_48480c->function_3a4fd5(users, services, service_count, event, task);
}

HRESULT __stdcall function_3a0650(s_logon_task *task)
{
	return data_48480c->function_3a0f2c(task);
}

HRESULT __stdcall function_3a065b(long users, long event, long task)
{
	return data_48480c->function_3a55d3(users, event, task);
}

HRESULT __stdcall function_3a0666(s_logon_task *task, long *results)
{
	return data_48480c->function_3a0f41(task, results);
}

s_user *__stdcall function_3a0671()
{
	return data_48480c->function_3a0f6c();
}

HRESULT __stdcall function_3a067c(long service, long info)
{
	return data_48480c->function_3a38b7(service, info);
}

HRESULT __stdcall function_3a0687(s_logon_record *record)
{
	return data_48480c->function_3a105a(record);
}

HRESULT __stdcall function_3a0692(long reason)
{
	return data_48480c->function_3b05ef(reason);
}

HRESULT __stdcall function_3a069d(long flags, long event, long task)
{
	return data_48480c->function_3b0fbe(flags, event, task);
}

HRESULT __stdcall function_3a06a8(long a, long b, long c, long d, long attribute_count, long attributes, long event, long task)
{
	return data_48480c->function_3b3a94(a, b, c, d, attribute_count, attributes, event, task);
}

HRESULT __stdcall function_3a06b7(qword session, long c, long d, long e, long f, long attribute_count, long attributes, long event, long task)
{
	return data_48480c->function_3b3b0f(session, c, d, e, f, attribute_count, attributes, event, task);
}

HRESULT __stdcall function_3a06e7(long answer, long session, long key)
{
	return data_48480c->function_3b314c(answer, session, key);
}

HRESULT __stdcall function_3a06f2(qword session, long event, long task)
{
	return data_48480c->function_3b381f(session, event, task);
}

HRESULT __stdcall function_3a0710(qword session, long event, long task)
{
	return data_48480c->function_3b3b7a(session, event, task);
}

HRESULT __stdcall function_3a072e(long view, long row_count, long attribute_count, long attributes, long answer_limit, long event, long task)
{
	return data_48480c->function_3b3b64(view, row_count, attribute_count, attributes, answer_limit, event, task);
}

HRESULT __stdcall function_3a073d(long task, long rows, long count)
{
	return data_48480c->function_3b317e(task, rows, count);
}

HRESULT __stdcall function_3a0748(long row, long size, long columns, long out)
{
	return data_48480c->function_3b31f8(row, size, columns, out);
}

HRESULT __stdcall function_3a0753(long rows, long count, long columns)
{
	return data_48480c->function_3b32f9(rows, count, columns);
}

HRESULT __stdcall function_3a075e(long title_id)
{
	return data_48480c->function_3b4740(title_id);
}

HRESULT __stdcall function_3a0769(long title_id)
{
	return data_48480c->function_3b474f(title_id);
}

HRESULT __stdcall function_3a0774(qword user_and_state, long session_low, long session_high, long size, long data)
{
	return data_48480c->function_3b594b(user_and_state, session_low, session_high, size, data);
}

HRESULT __stdcall function_3a0798(long user, long notice, long flags)
{
	return data_48480c->function_3b4763(user, notice, flags);
}

HRESULT __stdcall function_3a07a3(long event, long task)
{
	return data_48480c->function_3b87be(event, task);
}

HRESULT __stdcall function_3a07ae(long user, long event, long task)
{
	return data_48480c->function_3b87f3(user, event, task);
}

HRESULT __stdcall function_3a07b9(long task)
{
	return data_48480c->function_3b499a(task);
}

HRESULT __stdcall function_3a07c4(long user, long count, long friends)
{
	return data_48480c->function_3b65f8(user, count, friends);
}

HRESULT __stdcall function_3a07cf(long text_id, long language, long size, long text)
{
	return data_48480c->function_3b49bd(text_id, language, size, text);
}

HRESULT __stdcall function_3a07da(long user, long who)
{
	return data_48480c->function_3b6d0e(user, who);
}

HRESULT __stdcall function_3a07e5(qword user_and_session, long session_high, long count, long friends)
{
	return data_48480c->function_3b6e23(user_and_session, session_high, count, friends);
}

HRESULT __stdcall function_3a0806(long user, long who, long answer)
{
	return data_48480c->function_3b7003(user, who, answer);
}

HRESULT __stdcall function_3a0811(long user, long friend_, long answer)
{
	return data_48480c->function_3b71e4(user, friend_, answer);
}

HRESULT __stdcall function_3a081c(long user, long friend_)
{
	return data_48480c->function_3b5b90(user, friend_);
}

HRESULT __stdcall function_3a0827(long invite)
{
	return data_48480c->function_3b49ce(invite);
}

HRESULT __stdcall function_3a0832(long user, long unused, long event, long task, long blocked, long count)
{
	return data_48480c->function_3b8b4f(user, unused, event, task, blocked, count);
}

HRESULT __stdcall function_3a0841(long event, long task)
{
	return data_48480c->function_3b8c0b(event, task);
}

HRESULT __stdcall function_3a084c(long user, xuid_t who)
{
	return data_48480c->function_3b5bd8(user, who);
}

HRESULT __stdcall function_3a086e(long user, xuid_t who)
{
	return data_48480c->function_3b5cf4(user, who);
}

HRESULT __stdcall function_3a0890(long user, xuid_t about, long kind, long text, long event, long task)
{
	return data_48480c->function_3b8efe(user, about, kind, text, event, task);
}

HRESULT __stdcall function_3a08c0(long row_count, long rows, long event, long task)
{
	return data_48480c->function_3bb567(row_count, rows, event, task);
}

HRESULT __stdcall function_3a08cb(long row_count, long rows, long event, long task)
{
	return data_48480c->function_3bb741(row_count, rows, event, task);
}

HRESULT __stdcall function_3a08d6(long task, long row_count, long rows, long room, long out)
{
	return data_48480c->function_3ba817(task, row_count, rows, room, out);
}

// the client as this method sees it: its front only
struct c_client_head { byte unknown_00[0x24]; dword machine_id_low, machine_id_high; HRESULT function_3a08e5(dword *out); };
HRESULT c_client_head::function_3a08e5(dword *out)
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

HRESULT c_client::function_3a0904(dword *heap_size)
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
		function_3c1133(servers[i].name, sizeof(servers[i].name), data_4653c0[i], *(char *)domain == 0 ? "" : ".", domain);

	settings = function_3cf8ae();
	if (settings == -1)
		return E_FAIL;
	if (FAILED(function_3c0ff8(0, 0, 0, 0, &account_file, &account_file_task)))
		function_3a10f7();
	else
		account_file_state = FILE_OPENING;
	if (get_settings(settings, (domain[0] == 'VRSG' ? 12 : 0) + 1, sector, sizeof(sector)) != 0)
	{
		memcpy(&machine_id_low, sector, 0x70);
		if (function_3b07d9(&machine_id_low, data_56ae28) == 0)
			memset(&machine_id_low, 0, 0x6c);
	}
	function_3bbd36(asn_module);
	function_3cf913(this);
	references = 1;
	return 0;
}

long c_client::function_3a0a96()
{
	long idle = 1;
	if (account_file_task != 0)
		function_3b0670(account_file_task);
	if (ticket_file_task != 0)
		function_3b0670(ticket_file_task);
	if (services_file_task != 0)
		function_3b0670(services_file_task);
	if (friends_file_task != 0)
	{
		function_3b0670(friends_file_task);
		idle = 0;
	}
	if (blocked_file_task != 0)
	{
		function_3b0670(blocked_file_task);
		idle = 0;
	}
	if (texts != 0 && texts->file_task != 0)
	{
		function_3b0670(texts->file_task);
		idle = 0;
	}
	if (content_task != 0)
	{
		if (content_busy == 0)
		{
			if (content_task->file_task != 0)
			{
				function_3b0670(content_task->file_task);
				idle = 0;
			}
			if (content_task->field_170 != 0)
			{
				function_3b0670(content_task->field_170);
				idle = 0;
			}
		}
		else if (content_task->file_task != 0)
		{
			function_3b0670(content_task->file_task);
			idle = 0;
		}
	}
	for (int i = 0; i < 13; i++)
	{
		if (caches[i] != 0)
		{
			if (FAILED(function_3bf685(caches[i])))
			{
				void *task = function_3beca2(caches[i]);
				if (task != 0 && SUCCEEDED(function_3c0596(caches[i], task)))
					while (function_3b065b(task) == 0)
						;
			}
			caches[i] = 0;
		}
	}
	return idle;
}

HRESULT c_client::function_3a0bc4(byte *serial)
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

void c_client::function_3a0bfa()
{
	if (settings != -1)
		function_3cf8fc(settings);
	function_3a10f7();
	function_3a0a96();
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

HRESULT __stdcall function_3a0c39(dword *heap_size)
{
	byte network[0x190];

	while (try_lock(&data_484810) != 0)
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
		c_client *client = data_48480c;
		if (client == 0)
		{
			client = (c_client *)function_3c205d(sizeof(c_client), 0x8001);
			if (client == 0)
				result = E_OUTOFMEMORY;
			else
			{
				memset(client, 0, sizeof(c_client));
				result = client->function_3a0904(heap_size);
				if (FAILED(result))
				{
					client->function_3a0bfa();
					function_3c2073(client, 0x8001);
					client = 0;
				}
				else
					data_48480c = client;
			}
		}
		else
			client->references++;
		if (FAILED(result))
			function_3cd688();
		else
			client->events.function_3bbcd3(client);
	}
	data_484810 = 0;
	return result;
}

HRESULT __stdcall function_3a0d36()
{
	HRESULT result = 0;
	while (try_lock(&data_484810) != 0)
		function_2d6426(0);
	c_client *client = data_48480c;
	if (client == 0)
		result = ONLINE_NOT_STARTED;
	else
	{
		client->events.function_3bbcd3(0);
		if (--client->references == 0)
		{
			client->function_3a0bfa();
			function_3c2073(client, 0x8001);
			data_48480c = 0;
		}
		function_3cd688();
	}
	data_484810 = 0;
	return result;
}

HRESULT c_client::function_3a0da5(s_lookup *lookup, s_addresses **addresses)
{
	if (lookup->result == ONLINE_DONE)
		*addresses = &lookup->server->addresses;
	else
		*addresses = 0;
	return lookup->result;
}

HRESULT c_client::function_3a0dcd(s_ticket_task *task, s_ticket **ticket)
{
	if (task->result == ONLINE_DONE)
	{
		if (task->ticket->previous != 0)
		{
			function_3c210d(task->ticket->previous);
			task->ticket->previous = 0;
		}
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

void c_client::function_3a0e21(s_console_task *task)
{
	if (task->request != 0)
		function_3b0670(task->request);
	if (task->old_ticket != 0)
		function_3c210d(task->old_ticket);
	if (task->ticket != 0)
		function_3c210d(task->ticket);
	function_3c210d(task);
}

HRESULT c_client::function_3a0e6a(s_console_task *task, void **ticket, dword *cached)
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

HRESULT c_client::function_3a0ea2(s_services_task *task, void **ticket, dword *cached)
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

void c_client::function_3a0eda(s_logon_task *task)
{
	dword i;
	for (i = 0; i < task->ticket_count; i++)
		function_3c210d(task->tickets[i]);
	task->ticket_count = 0;
	for (i = 0; i < 16; i++)
		task->services[i].result = 1;
}

HRESULT c_client::function_3a0f2c(s_logon_task *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	return task->result;
}

HRESULT c_client::function_3a0f41(s_logon_task *task, long *results)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (results != 0)
		memcpy(results, task->user_results, sizeof(task->user_results));
	return task->result;
}

s_user *c_client::function_3a0f6c()
{
	if (this == 0)
		return 0;
	return online_users;
}

long c_client::function_3a0f7a(qword id)
{
	for (dword i = 0; i < 4; i++)
		if (online_users[i].id == id && !(online_users[i].flags & GUEST_NUMBER))
			return i;
	return -1;
}

long c_client::function_3a0fa8()
{
	if (this == 0)
		return 0;
	return online_users != 0;
}

long c_client::function_3a0fb8()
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

HRESULT c_client::function_3a105a(s_logon_record *record)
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

void c_client::function_3a10f7()
{
	if (account_file_task != 0)
	{
		function_3b0670(account_file_task);
		account_file_task = 0;
	}
	if (account_file != 0)
	{
		function_3bf685(account_file);
		account_file = 0;
	}
	account_file_state = FILE_NONE;
}

void c_client::function_3a1134()
{
	if (ticket_file_task != 0)
	{
		function_3b0670(ticket_file_task);
		ticket_file_task = 0;
	}
	if (ticket_file != 0)
	{
		function_3bf685(ticket_file);
		ticket_file = 0;
	}
	ticket_file_state = FILE_NONE;
}

void c_client::function_3a1171()
{
	if (services_file_task != 0)
	{
		function_3b0670(services_file_task);
		services_file_task = 0;
	}
	if (services_file != 0)
	{
		function_3bf685(services_file);
		services_file = 0;
	}
	services_file_state = FILE_NONE;
}

long __stdcall function_3a11ae()
{
	return data_48480c->function_3a0fb8();
}

// the start value of the cipher, which it changes
struct s_feedback { dword words[2]; };

// ciphers 16 bytes with DES; the three keys are made of a secret of 16 bytes
__forceinline void cipher_block(byte *block, const byte *secret, const byte *start, long encrypt)
{
	byte key[24];
	byte table[0x180];
	s_feedback feedback = *(const s_feedback *)start;
	function_2d6f96(data_56ae6c, 16, secret, 16, 0, 0, key);
	function_2d6f96(data_56ae58, 16, secret, 16, 0, 0, key + 4);
	function_36d200(key, sizeof(key));
	function_36d1fa(1, table, key);
	function_36d1f4(1, 16, block, block, table, encrypt, &feedback);
}

// ciphers the block with the keys of all users, then with the key of the hard disk; the digest is of the plain block
void c_client::function_3a11b9(byte *block, byte *digest)
{
	function_2d6f96(data_56ae8c, 16, block, 16, 0, 0, digest);
	for (dword i = 0; i < user_count; i++)
		cipher_block(block, user_list[i]->key, data_56ae28, 1);
	cipher_block(block, XboxHDKey, data_56ae80, 1);
}

// the way back; tells whether the digest fits
long c_client::function_3a1308(byte *block, byte *digest)
{
	byte key[24];
	byte table[0x180];
	byte own_digest[20];

	{
		const byte *secret = XboxHDKey;
		s_feedback feedback = *(const s_feedback *)data_56ae80;
		function_2d6f96(data_56ae6c, 16, secret, 16, 0, 0, key);
		function_2d6f96(data_56ae58, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	for (long i = user_count - 1; i >= 0; i--)
	{
		const byte *secret = user_list[i]->key;
		s_feedback feedback = *(const s_feedback *)data_56ae28;
		function_2d6f96(data_56ae6c, 16, secret, 16, 0, 0, key);
		function_2d6f96(data_56ae58, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	function_2d6f96(data_56ae8c, 16, block, 16, 0, 0, own_digest);
	return memcmp(own_digest, digest, sizeof(own_digest)) == 0;
}

HRESULT c_client::function_3a1459(s_lookup *lookup)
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

void c_client::function_3a1512(s_lookup *lookup)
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

HRESULT c_client::function_3a1544(long index, void *event, s_lookup *lookup)
{
	HRESULT result = 0;
	memset(lookup, 0, sizeof(*lookup));
	s_server *server = &servers[index];
	function_3b064a(lookup);
	lookup->result = 0;
	lookup->run = &c_client::function_3a1459;
	lookup->cleanup = &c_client::function_3a1512;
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

HRESULT c_client::function_3a1630(s_ticket_task *task)
{
	byte data[0x5c0];
	dword size = sizeof(data);

	HRESULT result = function_3c3d33(task->for_console, task->user, data, &size, task->ticket);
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
			task->deadline = function_3314b0() + data_4653d4[task->attempt];
			function_3cf990(task->timer, task->event, data_4653d4[task->attempt]);
		}
	}
	return result;
}

HRESULT c_client::function_3a174c(s_ticket_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case TICKET_LOOKUP:
		result = function_3a1459(&task->lookup);
		if (result == ONLINE_DONE)
		{
			function_3a0da5(&task->lookup, &task->addresses);
			current->ticket_lookup = STEP_DONE;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			function_3c2507(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			result = function_3a1630(task);
			if (FAILED(result))
			{
				task->result = result;
				break;
			}
			result = function_3c248a(&task->receive, 0);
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
		result = function_3b065b(&task->receive);
		if (result == ONLINE_DONE)
		{
			dword size = 0;
			function_3c2282(&task->receive, &size, 0, 0);
			result = function_3c406d(task->reply, size, task->ticket);
			dword code = result & 0xffff;
			if (code == KRB_AP_ERR_SKEW || code == KDC_ERR_PREAUTH_REQUIRED)
			{
				if (task->refused < 2)
				{
					task->refused++;
					result = function_3a1630(task);
					if (FAILED(result))
					{
						task->result = result;
						break;
					}
					result = function_3c248a(&task->receive, 0);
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
				result = function_3c248a(&task->receive, 0);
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
					function_3c210d(task->ticket->account);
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
			if (task->attempt >= data_4653cc)
			{
				current->ticket_state = REQUEST_TIMED_OUT;
				task->result = LOGON_TICKET_TIMEOUT;
			}
			else
			{
				result = function_3a1630(task);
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
