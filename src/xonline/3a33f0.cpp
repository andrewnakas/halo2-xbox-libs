// Online library: requests for tickets of the services, the end of a logon task, look-ups in the service table,
// and the logon itself: account, tickets, session keys, then the watch over the logon until it ends.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int __stdcall CloseHandle(void *);
}

// Results of the public functions and of the tasks: 0 = goes on
#define STATUS_UNSUCCESSFUL        0xc0000001
#define ONLINE_DONE                0x1500f0    // the task has ended well
#define ONLINE_LOGGED_ON           0x1510f0
#define ONLINE_USERS_CHANGING      0x1513f0    // the new tickets are in use, the gateway is told about the users
#define ONLINE_USERS_CHANGED       0x1513f1
#define ONLINE_NOT_LOGGED_ON       0x80150002
#define ONLINE_NOT_STARTED         0x80150005  // there is no client
#define ONLINE_FAILED              0x80150007
#define ONLINE_NO_MEMORY           0x80150008
#define ONLINE_CANNOT_LOG_ON       0x80151001  // what the caller sees of the details 0x801519xx
#define ONLINE_PRESENCE_REFUSED    0x80151003  // the presence server answered 0x80152001
#define ONLINE_CONNECTION_LOST     0x80151004
#define ONLINE_CLOSED_BY_SERVER    0x80151005  // the connection was lost with reason 2
#define ONLINE_SERVICE_NOT_WANTED  0x80151100  // the logon did not ask for this service
#define ONLINE_CHANGE_FAILED       0x80151300  // change of the users
#define LOGON_DETAILS              0x80151900  // the group of the following ones
#define LOGON_NO_ADDRESS           0x80151901  // no complete network address
#define LOGON_ACCOUNT_FAILED       0x80151906  // the account of the console
#define LOGON_TICKET_FAILED        0x80151908  // the ticket for users and console
#define LOGON_SERVICES_FAILED      0x8015190a  // the tickets of the services
#define LOGON_ACCOUNT_OUTDATED     0x8015190c  // the servers want the console to get a new account
#define LOGON_GATEWAY_FAILED       0x8015190e
#define LOGON_PRESENCE_FAILED      0x8015190f
#define LOGON_TIMEOUT              0x80151911
#define LOGON_CONSOLE_FAILED       0x80151914  // the last request, the one for the console itself
#define LOGON_TICKET_REFUSED       0x80151915  // the ticket is revoked, expired or damaged
#define LOGON_NOT_SAVED            0x80151916  // only the saved ticket was wanted, and there is none
#define LOGON_NO_ROUTER            0x80151917  // no router answered
#define LOGON_ROUTER_FAILED        0x80151919
#define PRESENCE_ERROR_2001        0x80152001  // answers of the presence server
#define PRESENCE_ERROR_2005        0x80152005
// How far a step of the logon is (the two-bit fields of s_logon_task)
#define STEP_RUNNING               1
#define STEP_DONE                  2
#define STEP_FAILED                3
// States of the tasks that get tickets
#define TICKET_SEARCH_FILE         2           // looks for a saved ticket
// States of the cache files
#define FILE_OPENING               1
#define FILE_OPEN                  2
#define FILE_STORING               3           // a record is being stored
#define FILE_STORED                4
#define FILE_SAVING                5           // all blocks are being written
#define FILE_SAVED                 6
#define FILE_NONE                  8           // not to be used
// States of the logon
#define LOGON_ADDRESS              1           // waits until the console has an address
#define LOGON_START_ACCOUNT        9
#define LOGON_ACCOUNT              10          // waits for the account of the console
#define LOGON_START_TICKET         11
#define LOGON_TICKET               12          // waits for the ticket for users and console
#define LOGON_START_SERVICES       13
#define LOGON_SERVICES             14          // waits for the tickets of the services
#define LOGON_TAKE_SERVICES        15          // puts the new tickets into use
#define LOGON_GATEWAY              16          // waits for the secure connection
#define LOGON_PRESENCE             17          // waits for the presence server
#define LOGON_ASK_KEY              19          // asks for the signing key
#define LOGON_KEY                  20
#define LOGON_PROBE                21          // waits until the kind of router is known
#define LOGON_OVER                 99          // logged on, or failed; the connection is watched
// State of the secure connection, as function_3cfd65 gives it
#define GATEWAY_LOST               1
#define GATEWAY_ON                 6
// Services by number
#define SERVICE_PRESENCE           1
#define SERVICE_SIGNATURES         12
#define SERVICE_PROBE              20          // the second server that finds out the kind of router
// User flags
#define GUEST_NUMBER               3           // 0 = the user himself

#pragma pack(push, 4)
struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // low two bits: guest number
	byte unknown_0c[0x6c - 0xc];
	HRESULT result;               // 0x6c
};

struct s_session                  // 0xdc bytes: what two consoles need to talk
{
	byte private_number[0x60];    // of the exchange of keys (Diffie-Hellman)
	byte public_number[0x60];     // 0x60
	byte key[16];                 // 0xc0
	dword index;                  // 0xd0: of its ticket
	byte *ticket_size;            // 0xd4: a number: of the ticket and what goes with it when it is sent
	dword users;                  // 0xd8: a byte for each user: guest number and other flags, 0x20 = here, upper two bits = place in the ticket
};

struct s_services_ticket          // 0x6e0 bytes
{
	qword machine_id;
	qword user_ids[4];            // 0x8
	dword title_id;               // 0x28
	dword title_version;          // 0x2c
	dword count;                  // 0x30: up to 12 in ids, more in short_ids and long_ids
	union
	{
		dword ids[12];            // 0x34
		struct { byte short_ids[0x20]; dword long_ids[4]; };
	};
	byte unknown_64[0xdc - 0x64];
	s_session session;            // 0xdc
	dword address;                // 0x1b8
	dword send_limits;            // 0x1bc: bytes a second, and in the lowest byte how many seconds ahead
	word short_ports[12];         // 0x1c0
	word long_ports[4];           // 0x1d8
	HRESULT user_results[4];      // 0x1e0
	dword user_flags[4];          // 0x1f0
	union
	{
		struct { long results[12]; word ports[12]; };   // 0x200
		struct { long short_results[12]; long long_results[4]; };
	};
	byte unknown_248[0x2b8 - 0x248];
	byte key[16];                 // 0x2b8
	byte digest[20];              // 0x2c8
	byte *ticket_size;            // 0x2dc: a number
	byte unknown_2e0[0x6e0 - 0x2e0];
};

struct s_service                  // 0x14 bytes
{
	dword id;
	dword address;
	word port;
	word unknown_a;
	long result;
	s_services_ticket *ticket;
};

struct s_service_info { dword id, address, port; };

struct s_lookup                   // 0x18 bytes
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	void *server;                 // 0x10
	void *answer;                 // 0x14
};

struct __single_inheritance c_client;
struct s_services_task;
typedef HRESULT (c_client::*services_callback)(s_services_task *);

struct s_services_task            // 0x698 bytes: gets the tickets for the services
{
	services_callback run;
	void (c_client::*cleanup)(s_services_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	byte unknown_14[0x20 - 0x14];
	byte timer[0x14];             // 0x20
	void *console_ticket;         // 0x34
	s_lookup lookup;              // 0x38
	HRESULT lookup_result;        // 0x50
	byte unknown_54[0x688 - 0x54];
	dword file_only;              // 0x688: do not ask the servers
	s_services_ticket *new_ticket;   // 0x68c: empty, takes the place of a saved one that is to be renewed
	s_services_ticket *old_ticket;   // 0x690: stands in when the servers fail
	s_services_ticket *ticket;    // 0x694
};

struct s_machine_task;
struct s_console_task;
struct s_request;
struct s_message_list;

struct s_logon_task               // 0x414 bytes
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc: what the caller sees
	HRESULT status;               // 0x10: the same in detail
	dword state;                  // 0x14
	byte timer[0x14];             // 0x18
	dword deadline;               // 0x2c
	dword no_network : 1;         // 0x30: from here to error the details of what went wrong
	dword unknown_console : 1;
	dword refused_console : 1;
	dword no_memory : 1;
	dword flag_4 : 16;            // refused user, state of the router, of the account, of ticket and services, their look-ups
	dword services_lookup : 2;    // 20
	dword flag_22 : 6;            // whether saved tickets were used
	dword gateway_state : 2;      // 28
	dword presence_state : 2;     // 30
	dword error;                  // 0x34
	dword saved_machine;          // 0x38: may be used; the same for the next two
	dword saved_ticket;           // 0x3c
	dword saved_services;         // 0x40
	dword new_tickets;            // 0x44: a saved ticket must not stand in when the servers fail
	dword reconnected;            // 0x48: the second try after the gateway failed
	long socket;                  // 0x4c
	void *router_memory;          // 0x50
	void *router_task;            // 0x54: asks the home router to forward our port
	s_machine_task *machine_task; // 0x58
	s_console_task *console_task; // 0x5c
	void *console_ticket;         // 0x60
	dword wanted[16];             // 0x64
	dword wanted_count;           // 0xa4
	s_services_task *services_task;   // 0xa8
	s_services_ticket *services_ticket;   // 0xac
	dword accounts_saved;         // 0xb0
	void *presence_task;          // 0xb4: tells the presence server and fetches the lists of friends
	dword change_waits;           // 0xb8: a change of the users has begun; its event is set once the gateway is on
	HRESULT user_results[4];      // 0xbc
	s_user users[4];              // 0xcc
	s_service services[16];       // 0x28c
	dword ticket_count;           // 0x3cc
	s_services_ticket *tickets[16];   // 0x3d0
	s_request *key_request;       // 0x410
};

struct s_machine { byte unknown_00[0x6c]; };

struct s_network_address { byte unknown_00[0x24]; };
struct s_network_status { byte unknown_00[0xc]; dword router; byte unknown_10[0x24]; dword has_router; dword port; };
struct s_account_record { qword id; int64 time; dword unknown_10, unknown_14; };

struct s_player                   // 0x48 bytes: the lists of a user (seen from its flags on)
{
	dword flags;                  // 0x40: the list of messages must be fetched anew
	byte unknown_04[0x28];
	s_message_list *messages;     // 0x2c
	byte unknown_30[0x18];
};
struct s_message_list { byte unknown_00[8]; long handle; };   // handle: of the event that tells of new messages

struct c_events { void events_change_players(s_user *before, s_user *after); };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	byte unknown_0c[0x24 - 0xc];
	union
	{
		s_machine machine;        // 0x24
		qword machine_id;
	};
	byte country;                 // 0x90
	byte unknown_91[0xc0 - 0x91];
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
	dword ticket_count;           // 0x5a8
	s_services_ticket *tickets[16];   // 0x5ac
	byte unknown_5ec[0x6b8 - 0x5ec];
	byte user_marks[4];           // 0x6b8: bit 1: the servers have refused the user
	byte signing_key[0x64];       // 0x6bc
	dword signing_key_known;      // 0x720
	void *account_file;           // 0x724
	void *account_file_task;      // 0x728
	dword account_file_state;     // 0x72c
	void *ticket_file;            // 0x730
	void *ticket_file_task;       // 0x734
	dword ticket_file_state;      // 0x738
	dword ticket_file_dirty;      // 0x73c
	byte unknown_740[0xca8 - 0x740];
	void *services_file;          // 0xca8
	void *services_file_task;     // 0xcac
	dword services_file_state;    // 0xcb0
	dword services_file_dirty;    // 0xcb4
	byte unknown_cb8[0x13b4 - 0xcb8];
	s_player players[4];          // 0x13b4
	byte unknown_14d4[0x1580 - 0x14d4];
	c_events events;              // 0x1580
	byte unknown_1581[0x1b9c - 0x1581];
	dword server_address;         // 0x1b9c: that the name service gave for files

	void services_ticket_free(s_services_task *task);
	HRESULT services_ticket_start(void *console_ticket, const dword *services, dword count, dword file_only, void *event, s_services_task **out);
	void services_file_delete();
	void logon_free(s_logon_task *task);
	long logon_has_user(qword id);
	HRESULT service_get_info(dword id, s_service_info *info);
	s_session *service_get_session(dword id);
	HRESULT service_make_request(dword id, long time, long data, long data_size, long out, long out_size);
	HRESULT service_check_reply(dword id, long times, long count, long out, long out_size, long data, long data_size);
	s_session *network_get_session(dword id);
	long network_make_request(dword id, long time, long data, long data_size, long out, long out_size);
	long network_check_reply(dword id, long times, long count, long out, long out_size, long data, long data_size);
	dword network_get_service_address(dword id);
	HRESULT logon_continue(s_logon_task *task);

	HRESULT console_ticket_get_result(s_console_task *task, void **ticket, dword *cached);
	HRESULT services_ticket_get_result(s_services_task *task, s_services_ticket **ticket, dword *cached);
	void logon_drop_tickets(s_logon_task *task);
	long logon_find_user(qword id);
	void account_file_close();
	void ticket_file_close();
	void services_file_close();
	HRESULT server_lookup_start(long index, void *event, s_lookup *lookup);
	HRESULT console_account_continue(s_machine_task *task);
	HRESULT console_account_start(dword use_saved, void *event, s_machine_task **out);
	HRESULT console_ticket_continue(s_console_task *task);
	HRESULT console_ticket_start(const s_machine *machine, dword file_only, void *event, s_console_task **out);
	HRESULT services_ticket_continue(s_services_task *task);
	void messages_step(s_logon_task *task);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	HRESULT task_close(void *task);
	long machine_account_save();
	void friends_shut_down();
	void feedback_forget_sent(long player);
	HRESULT web_request_get_results(s_request *, byte **data, dword *size, qword *, qword *, dword *status, long);
	HRESULT web_request_send(dword service, long, const char *path, long, dword *, long, long, dword *, long, dword timeout, void *event, long, s_request **);
	HRESULT cache_delete(long kind);
	HRESULT cache_save(void *file, void *task);
	HRESULT cache_store(void *file, void *task, const void *key, const void *data, long save);
	void memory_free(void *, dword tag);
	void *heap_allocate_cleared(dword size, dword tag);
	void heap_free(void *);
	HRESULT service_decode_reply(s_services_ticket *, long times, long count, long out, long out_size, long data, long data_size);
	HRESULT service_encode_request(s_services_ticket *, long time, long data, long data_size, long out, long out_size);
	HRESULT gateway_get_port(void *task, dword *port);
	void gateway_close(void *);
	long gateway_run(void *);
	HRESULT gateway_start(dword router, dword port, void *event, void *memory);
	long function_3cf91e(qword *ids);
	long function_3cf94a(long player, void *event);
	void function_3cf96f(dword rate, dword seconds);
	void function_3cf985();
	void function_3cf990(void *timer, void *event, dword milliseconds);
	void function_3cf99b(long lock);
	void function_3cfbc6(dword address, qword *ids, void *event);
	dword function_3cfbd1(dword address, dword close);
	dword function_3cfd65(long own_address, dword *reason);
};

void __stdcall function_2d61cb(void *event);
void __stdcall function_3303f3(int64 *time);
dword __stdcall function_3314b0();
long __stdcall function_36d206(void *result, const void *base, const void *exponent, const void *modulus, dword count);   // XcModExp
void __stdcall function_3cd0b5(s_network_status *);
void __stdcall function_3cd0c0(void *, dword size);
dword __stdcall function_3cd17d(s_network_address *);
long __stdcall function_3cd193(long socket);
long __stdcall function_3cd206(long socket);
long __stdcall function_3cd316(dword address, dword service, dword *out);
void __stdcall function_3cfce0(dword);
extern const byte data_3e0130[0x60], data_3e0190[0x60];

__forceinline long find_service(const s_service *services, dword id)
{
	for (long i = 0; i < 16; i++)
		if (services[i].id == id)
			return i;
	return -1;
}

// @retail 0x3a33f0
void c_client::services_ticket_free(s_services_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != -1)
		function_3cd206(current->socket);
	if (task->new_ticket != 0)
		heap_free(task->new_ticket);
	if (task->old_ticket != 0)
		heap_free(task->old_ticket);
	if (task->ticket != 0)
		heap_free(task->ticket);
	function_3cf990(task->timer, 0, -1);
	heap_free(task);
}

// Gets the ticket for a list of services, on wish only from the file.
// @retail 0x3a346d
HRESULT c_client::services_ticket_start(void *console_ticket, const dword *services, dword count, dword file_only, void *event, s_services_task **out)
{
	HRESULT result;
	dword i;
	s_services_task *task = (s_services_task *)heap_allocate_cleared(sizeof(s_services_task), 0x2019);
	if (task == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->event = event;
	task->file_only = file_only;
	task->run = &c_client::services_ticket_continue;
	task->cleanup = &c_client::services_ticket_free;
	task->console_ticket = console_ticket;
	task->ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), 0x2018);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task->new_ticket = (s_services_ticket *)heap_allocate_cleared(sizeof(s_services_ticket), 0x2018);
	if (task->new_ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	for (i = 0; i < user_count; i++)
	{
		task->ticket->user_ids[i] = user_list[i]->id;
		task->new_ticket->user_ids[i] = user_list[i]->id;
	}
	task->ticket->machine_id = machine_id;
	task->new_ticket->machine_id = machine_id;
	task->ticket->title_id = title_id;
	task->ticket->title_version = title_version;
	task->new_ticket->title_id = title_id;
	task->new_ticket->title_version = title_version;
	if (count <= 12)
	{
		for (i = 0; i < count; i++)
		{
			task->ticket->ids[i] = services[i];
			task->new_ticket->ids[i] = services[i];
		}
	}
	else
	{
		dword short_count = 0;
		dword long_count = 0;
		for (i = 0; i < count; i++)
		{
			if (services[i] < 0x100 && short_count < 12)
			{
				task->ticket->short_ids[short_count] = (byte)services[i];
				task->new_ticket->short_ids[short_count] = (byte)services[i];
				short_count++;
			}
			else
			{
				task->ticket->long_ids[long_count] = services[i];
				task->new_ticket->long_ids[long_count] = services[i];
				long_count++;
			}
		}
	}
	result = 0;
	task->ticket->count = count;
	task->new_ticket->count = count;
	if (console_ticket != 0)
	{
		task->lookup_result = server_lookup_start(2, event, &task->lookup);
		current->services_lookup = STEP_RUNNING;
	}
	task->state = TICKET_SEARCH_FILE;
	services_ticket_continue(task);
	*out = task;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
		{
			if (task->lookup.server != 0)
				task_close(&task->lookup);
			heap_free(task);
		}
	}
	return result;
}

// Closes and deletes the file with the tickets of the services.
// @retail 0x3a36ed
void c_client::services_file_delete()
{
	services_file_close();
	cache_delete(2);
}

// Cleanup of a logon or of a change of users. The end of the logon also closes the gateway and forgets users, services and
// tickets.
// @retail 0x3a3700
void c_client::logon_free(s_logon_task *task)
{
	function_3cfd65(0, 0);
	function_3cf990(task->timer, 0, -1);
	server_address = 0;
	if (task->socket != -1)
	{
		function_3cd193(task->socket);
		task->socket = -1;
	}
	if (task->router_task != 0)
		task_close(task->router_task);
	if (task->router_memory != 0)
		memory_free(task->router_memory, 0x8043);
	if (task->machine_task != 0)
		task_close(task->machine_task);
	if (task->console_task != 0)
		task_close(task->console_task);
	if (task->services_task != 0)
		task_close(task->services_task);
	if (task->presence_task != 0)
		task_close(task->presence_task);
	if (task->console_ticket != 0)
		heap_free(task->console_ticket);
	if (task->services_ticket != 0)
		heap_free(task->services_ticket);
	if (task->key_request != 0)
		task_close(task->key_request);
	logon_drop_tickets(task);
	if (logon == task)
	{
		ticket_file_close();
		services_file_close();
		friends_shut_down();
		function_3cf985();
		online_users = 0;
		*(dword *)user_marks = 0;
		for (dword i = 0; i < ticket_count; i++)
		{
			heap_free(tickets[i]);
			tickets[i] = 0;
		}
		ticket_count = 0;
		memset(services, 0, sizeof(services));
		if (logon_event != 0)
		{
			CloseHandle(logon_event);
			logon_event = 0;
		}
		memory_free(logon, 0x801a);
		logon = 0;
	}
	else if (change == task)
	{
		memory_free(change, 0x801a);
		change = 0;
	}
	current = 0;
}

// @retail 0x3a389d
long c_client::logon_has_user(qword id)
{
	return logon_find_user(id) != -1;
}

// The result of a service in the logon; its address, too, if asked.
// @retail 0x3a38b7
HRESULT c_client::service_get_info(dword id, s_service_info *info)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (logon == 0)
		return ONLINE_NOT_LOGGED_ON;
	long i = find_service(services, id);
	if (i == -1)
		return ONLINE_SERVICE_NOT_WANTED;
	if (info != 0)
		*info = *(s_service_info *)&services[i];
	return services[i].result;
}

// The key and the numbers that go with the ticket of a service.
// @retail 0x3a3920
s_session *c_client::service_get_session(dword id)
{
	long i = find_service(services, id);
	s_services_ticket *ticket = i == -1 ? 0 : services[i].ticket;
	return ticket != 0 ? &ticket->session : 0;
}

// Builds the message that shows the ticket to a service, with the time and a checksum that the caller gives.
// @retail 0x3a3960
HRESULT c_client::service_make_request(dword id, long time, long data, long data_size, long out, long out_size)
{
	long i = find_service(services, id);
	if (i != -1 && services[i].ticket != 0)
		return service_encode_request(services[i].ticket, time, data, data_size, out, out_size);
	return STATUS_UNSUCCESSFUL;
}

// Checks the answer of a service: it must name one of the times of our requests. It brings data for the console.
// @retail 0x3a39b3
HRESULT c_client::service_check_reply(dword id, long times, long count, long out, long out_size, long data, long data_size)
{
	long i = find_service(services, id);
	if (i != -1 && services[i].ticket != 0)
		return service_decode_reply(services[i].ticket, times, count, out, out_size, data, data_size);
	return STATUS_UNSUCCESSFUL;
}

// The same as service_get_session, for the network when it connects to a service.
// @retail 0x3a3a09
s_session *c_client::network_get_session(dword id)
{
	return service_get_session(id);
}

// The same as service_make_request for the network; true = done.
// @retail 0x3a3a0e
long c_client::network_make_request(dword id, long time, long data, long data_size, long out, long out_size)
{
	return SUCCEEDED(service_make_request(id, time, data, data_size, out, out_size));
}

// The same as service_check_reply for the network; true = the answer is right.
// @retail 0x3a3a35
long c_client::network_check_reply(dword id, long times, long count, long out, long out_size, long data, long data_size)
{
	return SUCCEEDED(service_check_reply(id, times, count, out, out_size, data, data_size));
}

// The address of a service, 0 if the logon does not have it.
// @retail 0x3a3a5f
dword c_client::network_get_service_address(dword id)
{
	s_service_info info;
	if (SUCCEEDED(service_get_info(id, &info)))
		return info.address;
	return 0;
}

// The logon step by step: address, account of the console, tickets, gateway, presence, signing key, kind of router. Afterwards
// it watches the connection.
// @retail 0x3a3a80
HRESULT c_client::logon_continue(s_logon_task *task)
{
	HRESULT result;
	dword i, j;
	dword value;
	dword reason;
	s_service_info info;
	s_account_record record;

	if (logon == task)
	{
		result = 0;
		if (services_file_state == FILE_OPENING || services_file_state == FILE_STORING || services_file_state == FILE_SAVING)
		{
			result = task_continue(services_file_task);
			if (result == ONLINE_DONE)
			{
				if (services_file_state == FILE_OPENING)
					services_file_state = FILE_OPEN;
				else if (services_file_state == FILE_STORING)
					services_file_state = FILE_STORED;
				else if (services_file_state == FILE_SAVING)
					services_file_state = FILE_SAVED;
			}
		}
		if (services_file_dirty && task->state >= LOGON_TAKE_SERVICES && (services_file_state == FILE_OPEN || services_file_state == FILE_STORED))
		{
			result = cache_save(services_file, services_file_task);
			if (SUCCEEDED(result))
				services_file_state = FILE_SAVING;
			services_file_dirty = 0;
		}
		if (FAILED(result))
			services_file_close();

		result = 0;
		if (ticket_file_state == FILE_OPENING || ticket_file_state == FILE_STORING || ticket_file_state == FILE_SAVING)
		{
			result = task_continue(ticket_file_task);
			if (result == ONLINE_DONE)
			{
				if (ticket_file_state == FILE_OPENING)
					ticket_file_state = FILE_OPEN;
				else if (ticket_file_state == FILE_STORING)
					ticket_file_state = FILE_STORED;
				else if (ticket_file_state == FILE_SAVING)
					ticket_file_state = FILE_SAVED;
			}
		}
		if (ticket_file_dirty && task->state >= LOGON_TAKE_SERVICES && (ticket_file_state == FILE_OPEN || ticket_file_state == FILE_STORED))
		{
			result = cache_save(ticket_file, ticket_file_task);
			if (SUCCEEDED(result))
				ticket_file_state = FILE_SAVING;
			ticket_file_dirty = 0;
		}
		if (FAILED(result))
			ticket_file_close();

		if (task->router_task != 0 && gateway_run(task->router_task))
		{
			result = gateway_get_port(task->router_task, &value);
			gateway_close(task->router_task);
			task->router_task = 0;
			memory_free(task->router_memory, 0x8043);
			task->router_memory = 0;
			if (result == ONLINE_DONE || result == LOGON_NO_ROUTER)
				function_3cfce0(value);
		}
	}

	if (account_file_state != FILE_NONE)
	{
		result = 0;
		if (account_file_state == FILE_OPENING || account_file_state == FILE_SAVING)
		{
			result = task_continue(account_file_task);
			if (result == ONLINE_DONE)
			{
				if (account_file_state == FILE_OPENING)
					account_file_state = FILE_OPEN;
				else if (account_file_state == FILE_SAVING)
					account_file_state = FILE_SAVED;
			}
		}
		if (!task->accounts_saved && (account_file_state == FILE_OPEN || account_file_state == FILE_SAVED))
		{
			memset(&record, 0, sizeof(record));
			function_3303f3(&record.time);
			for (i = 0; i < 4; i++)
			{
				if (task->users[i].id != 0 && !(task->users[i].flags & GUEST_NUMBER))
				{
					record.id = task->users[i].id;
					result = cache_store(account_file, account_file_task, &record, 0, 0);
					if (SUCCEEDED(result))
					{
						do
							result = task_continue(account_file_task);
						while (result == 0);
					}
				}
			}
			result = cache_save(account_file, account_file_task);
			if (SUCCEEDED(result))
				account_file_state = FILE_SAVING;
			task->accounts_saved = 1;
		}
		if (FAILED(result))
			account_file_close();
	}

	if (task->state > LOGON_ADDRESS && task->state < LOGON_OVER && function_3314b0() >= task->deadline)
		task->status = LOGON_TIMEOUT;
	else
	{
		long again;
		do
		{
			again = 0;
			switch (task->state)
			{
			case LOGON_ADDRESS:
			{
				s_network_address address;
				dword flags = function_3cd17d(&address);
				if (flags == 0)
				{
					function_3cf990(task->timer, task->event, 200);
					break;
				}
				// 0x20 = a gateway, 0x40 = a name server, 0x8000 = something is wrong with the network
				if ((flags & 0x60) != 0x60 || (flags & 0x8000))
				{
					task->no_network = 1;
					task->error = flags;
					task->status = LOGON_NO_ADDRESS;
					goto done;
				}
				if (logon == task)
				{
					s_network_status status;
					function_3cd0b5(&status);
					if (status.has_router != 0)
					{
						if (FAILED(gateway_start(status.router, status.port, task->event, task->router_memory)))
						{
							task->status = LOGON_ROUTER_FAILED;
							memory_free(task->router_memory, 0x8043);
							task->router_memory = 0;
							goto done;
						}
						task->router_task = task->router_memory;
					}
				}
				task->deadline = function_3314b0() + 90000;
				function_3cf990(task->timer, task->event, 90000);
				task->state = LOGON_START_ACCOUNT;
				again = 1;
				break;
			}
			case LOGON_START_ACCOUNT:
				if (FAILED(console_account_start(task->saved_machine, task->event, &task->machine_task)))
				{
					task->status = LOGON_ACCOUNT_FAILED;
					goto done;
				}
				task->state = LOGON_ACCOUNT;
			case LOGON_ACCOUNT:
				result = console_account_continue(task->machine_task);
				if (result == ONLINE_DONE)
				{
					task_close(task->machine_task);
					task->machine_task = 0;
					if (task->saved_machine)
						task->state = LOGON_START_SERVICES;
					else
					{
						task->saved_ticket = 0;
						task->saved_services = 0;
						task->state = LOGON_START_TICKET;
					}
					again = 1;
				}
				else if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				break;
			case LOGON_START_TICKET:
				result = console_ticket_start(&machine, task->saved_ticket, task->event, &task->console_task);
				if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				task->state = LOGON_TICKET;
			case LOGON_TICKET:
				result = console_ticket_continue(task->console_task);
				if (result == ONLINE_DONE)
				{
					if (task->console_ticket != 0)
						heap_free(task->console_ticket);
					console_ticket_get_result(task->console_task, &task->console_ticket, &value);
					task_close(task->console_task);
					task->console_task = 0;
					task->saved_services = 0;
					task->state = LOGON_START_SERVICES;
					again = 1;
				}
				else if (FAILED(result))
				{
					if (result == LOGON_CONSOLE_FAILED)
					{
						task_close(task->console_task);
						task->console_task = 0;
						if (task->saved_machine)
						{
							task->saved_machine = 0;
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = LOGON_START_ACCOUNT;
							again = 1;
						}
						else
						{
							task->status = LOGON_TICKET_FAILED;
							goto done;
						}
					}
					else if (result == LOGON_NOT_SAVED)
					{
						task_close(task->console_task);
						task->console_task = 0;
						task->saved_ticket = 0;
						task->saved_services = 0;
						task->state = LOGON_START_ACCOUNT;
						again = 1;
					}
					else
					{
						task->status = result;
						goto done;
					}
				}
				break;
			case LOGON_START_SERVICES:
				// without saved tickets of the services the ticket of the console is needed
				if (!task->saved_services && task->console_ticket == 0)
				{
					task->state = LOGON_START_TICKET;
					again = 1;
					break;
				}
				task->wanted_count = 0;
				for (i = 0; i < 16; i++)
					if (task->services[i].id != 0)
						task->wanted[task->wanted_count++] = task->services[i].id;
				result = services_ticket_start(task->console_ticket, task->wanted, task->wanted_count, task->saved_services, task->event, &task->services_task);
				if (FAILED(result))
				{
					task->status = result;
					goto done;
				}
				task->state = LOGON_SERVICES;
			case LOGON_SERVICES:
				result = services_ticket_continue(task->services_task);
				if (result == ONLINE_DONE)
				{
					long k;
					services_ticket_get_result(task->services_task, &task->services_ticket, &value);
					task_close(task->services_task);
					task->services_task = 0;
					task->wanted_count = 0;
					if (task->services_ticket->count <= 12)
					{
						for (i = 0; i < task->services_ticket->count; i++)
						{
							k = find_service(task->services, task->services_ticket->ids[i]);
							task->services[k].result = task->services_ticket->results[i];
							if (task->services[k].result == 1)
								task->wanted[task->wanted_count++] = task->services[k].id;
							else if (task->services[k].result == 0)
							{
								task->services[k].port = task->services_ticket->ports[i];
								task->services[k].address = task->services_ticket->address;
								task->services[k].ticket = task->services_ticket;
							}
						}
					}
					else
					{
						s_services_ticket *ticket = task->services_ticket;
						for (i = 0; i < 12; i++)
						{
							if (ticket->short_ids[i] != 0)
							{
								k = find_service(task->services, ticket->short_ids[i]);
								task->services[k].result = ticket->short_results[i];
								if (task->services[k].result == 1)
									task->wanted[task->wanted_count++] = task->services[k].id;
								else if (task->services[k].result == 0)
								{
									task->services[k].port = ticket->short_ports[i];
									task->services[k].address = ticket->address;
									task->services[k].ticket = ticket;
								}
							}
						}
						for (i = 0; i < 4; i++)
						{
							if (ticket->long_ids[i] != 0)
							{
								k = find_service(task->services, ticket->long_ids[i]);
								task->services[k].result = ticket->long_results[i];
								if (task->services[k].result == 1)
									task->wanted[task->wanted_count++] = task->services[k].id;
								else if (task->services[k].result == 0)
								{
									task->services[k].port = ticket->long_ports[i];
									task->services[k].address = ticket->address;
									task->services[k].ticket = ticket;
								}
							}
						}
					}

					s_session *session = &task->services_ticket->session;
					memcpy(session->key, task->services_ticket->key, sizeof(session->key));
					session->index = task->ticket_count;
					session->ticket_size = task->services_ticket->ticket_size + 0x118;
					if (task == change)
					{
						for (i = 0; i < 16; i++)
						{
							if (services[i].ticket != 0 && services[i].ticket->session.index == session->index)
							{
								memcpy(session->private_number, services[i].ticket->session.private_number, sizeof(session->private_number));
								memcpy(session->public_number, services[i].ticket->session.public_number, sizeof(session->public_number));
								break;
							}
						}
					}
					if (task == logon || i == 16)
					{
						function_3cd0c0(session->private_number, sizeof(session->private_number));
						if (!function_36d206(session->public_number, data_3e0190, session->private_number, data_3e0130, 0x18))
						{
							task->status = ONLINE_FAILED;
							goto done;
						}
					}
					union { byte bytes[4]; dword value; } marks;
					marks.value = 0;
					for (i = 0; i < 4; i++)
					{
						if (task->users[i].id != 0)
						{
							for (j = 0; j < 4; j++)
							{
								if (task->users[i].id == task->services_ticket->user_ids[j])
								{
									marks.bytes[i] = (byte)((task->users[i].flags & 0x1f) | (j << 6) | 0x20);
									break;
								}
							}
						}
					}
					session->users = marks.value;
					task->tickets[task->ticket_count] = task->services_ticket;
					task->services_ticket = 0;
					task->ticket_count++;
					if (task->wanted_count > 0)
					{
						result = services_ticket_start(task->console_ticket, task->wanted, task->wanted_count, task->saved_services, task->event, &task->services_task);
						if (FAILED(result))
						{
							task->status = result;
							goto done;
						}
					}
					else
						task->state = LOGON_TAKE_SERVICES;
					again = 1;
					break;
				}
				else if (FAILED(result))
				{
					if (result == LOGON_ACCOUNT_OUTDATED)
					{
						task_close(task->services_task);
						task->services_task = 0;
						if (task->saved_ticket || task->saved_machine)
						{
							logon_drop_tickets(task);
							task->saved_machine = 0;
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = LOGON_START_ACCOUNT;
							again = 1;
							break;
						}
						else
						{
							task->refused_console = 1;
							task->status = LOGON_ACCOUNT_OUTDATED;
							goto done;
						}
					}
					else if (result == LOGON_NOT_SAVED)
					{
						task_close(task->services_task);
						task->services_task = 0;
						logon_drop_tickets(task);
						task->saved_services = 0;
						task->state = LOGON_START_TICKET;
						again = 1;
						break;
					}
					else if (result == LOGON_TICKET_REFUSED)
					{
						task_close(task->services_task);
						task->services_task = 0;
						if (task->saved_ticket)
						{
							logon_drop_tickets(task);
							task->saved_ticket = 0;
							task->saved_services = 0;
							task->state = LOGON_START_TICKET;
							again = 1;
							break;
						}
						else
						{
							task->status = LOGON_SERVICES_FAILED;
							goto done;
						}
					}
					else
					{
						task->status = result;
						goto done;
					}
				}
				goto done;
			case LOGON_TAKE_SERVICES:
			{
				if (task->router_task != 0)
					break;
				for (i = 0; i < 4; i++)
				{
					for (j = 0; j < 4; j++)
					{
						if (task->users[i].id == task->tickets[0]->user_ids[j])
						{
							task->users[i].flags |= task->tickets[0]->user_flags[j];
							task->users[i].result = task->tickets[0]->user_results[j];
							if (task == change)
								task->user_results[i] = task->users[i].result;
							if (FAILED(task->users[i].result))
								user_marks[i] |= 2;
							break;
						}
					}
				}
				long same = 0;
				byte other = 0;
				for (i = 0; i < 4; i++)
				{
					if (task->users[i].id != 0)
					{
						byte its_country = ((byte *)&task->users[i].flags)[1];
						if (country == its_country)
							same = 1;
						else
							other = its_country;
					}
				}
				// the country of the console follows its users
				if (!same && other != 0)
				{
					country = other;
					machine_account_save();
				}
				dword limits = task->tickets[0]->send_limits;
				function_3cf96f(limits & 0xffffff00, limits & 0xff);
				if (task == change)
				{
					for (i = 0; i < 16; i++)
					{
						if (SUCCEEDED(services[i].result) && FAILED(task->services[i].result))
						{
							task->status = ONLINE_CHANGE_FAILED;
							goto done;
						}
					}
					function_3cf99b(1);
					for (i = 0; i < 16; i++)
						if (services[i].result == 0)
							services[i].ticket = task->services[i].ticket;
					function_3cf99b(0);
					for (i = 0; i < ticket_count; i++)
						heap_free(tickets[i]);
					ticket_count = task->ticket_count;
					memcpy(tickets, task->tickets, ticket_count * sizeof(tickets[0]));
					task->ticket_count = 0;
					qword ids[4];
					for (i = 0; i < 4; i++)
						ids[i] = (task->users[i].flags & GUEST_NUMBER) ? 0 : task->users[i].id;
					for (i = 0; i < 4; i++)
						feedback_forget_sent(i);
					if (!function_3cf91e(ids))
					{
						task->status = ONLINE_CHANGE_FAILED;
						goto done;
					}
					task->result = ONLINE_USERS_CHANGING;
					if (logon->event != 0)
						for (i = 0; i < 4; i++)
							if (players[i].messages != 0)
								players[i].messages->handle = function_3cf94a(i, logon->event);
					events.events_change_players(kept_users, task->users);
					task->gateway_state = STEP_RUNNING;
					task->state = LOGON_GATEWAY;
					logon->change_waits = 1;
				}
				else
				{
					memcpy(services, task->services, sizeof(services));
					for (i = 0; i < ticket_count; i++)
						heap_free(tickets[i]);
					ticket_count = task->ticket_count;
					memcpy(tickets, task->tickets, ticket_count * sizeof(tickets[0]));
					task->ticket_count = 0;
					result = 0;
					for (i = 0; i < 16; i++)
					{
						dword id, remote;
						if ((id = services[i].id) != 0 && (remote = services[i].address) != 0 && services[i].result == 0)
						{
							dword address;
							if (function_3cd316(remote, id, &address) != 0)
							{
								result = LOGON_GATEWAY_FAILED;
								break;
							}
							services[i].address = address;
						}
					}
					if (FAILED(result))
					{
						task->status = result;
						goto done;
					}
					qword ids[4];
					for (i = 0; i < 4; i++)
						ids[i] = (task->users[i].flags & GUEST_NUMBER) ? 0 : task->users[i].id;
					dword address = SUCCEEDED(service_get_info(SERVICE_PRESENCE, &info)) ? info.address : 0;
					if (address == 0)
						address = SUCCEEDED(service_get_info(SERVICE_SIGNATURES, &info)) ? info.address : 0;
					function_3cfbc6(address, ids, task->event);
					if (address == 0)
					{
						task->state = LOGON_ASK_KEY;
						again = 1;
					}
					else
					{
						if (task->event != 0)
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->handle = function_3cf94a(i, task->event);
						task->gateway_state = STEP_RUNNING;
						task->state = LOGON_GATEWAY;
					}
				}
				// for this answer about the presence service (what it means is not visible here) the lists of messages are fetched anew
				if (service_get_info(SERVICE_PRESENCE, &info) == 0x80151101)
					for (i = 0; i < 4; i++)
						if (players[i].messages != 0)
							players[i].flags |= 0x40;
				break;
			}
			case LOGON_GATEWAY:
			{
				dword gateway = function_3cfd65(0, 0);
				if (gateway == GATEWAY_LOST)
				{
					task->gateway_state = STEP_FAILED;
					if (!task->reconnected)
					{
						task->reconnected = 1;
						function_3cf985();
						for (i = 0; i < 4; i++)
							if (players[i].messages != 0)
								players[i].messages->handle = 0;
						task->saved_services = 0;
						task->state = LOGON_START_SERVICES;
						again = 1;
						break;
					}
					else
					{
						task->status = task == logon ? LOGON_GATEWAY_FAILED : ONLINE_CHANGE_FAILED;
						goto done;
					}
				}
				else if (gateway == GATEWAY_ON)
				{
					task->gateway_state = STEP_DONE;
					if (SUCCEEDED(service_get_info(SERVICE_PRESENCE, &info)))
					{
						task->presence_state = STEP_RUNNING;
						task->state = LOGON_PRESENCE;
					}
					else
						task->state = LOGON_ASK_KEY;
					again = 1;
					break;
				}
				goto done;
			}
			case LOGON_PRESENCE:
			{
				reason = 0;
				switch (function_3cfd65(0, &reason))
				{
				default:
					if (task->presence_task == 0)
						break;
					result = task_continue(task->presence_task);
					if (result == 0)
						break;
					task_close(task->presence_task);
					task->presence_task = 0;
					if (SUCCEEDED(result))
					{
						task->presence_state = STEP_DONE;
						task->state = LOGON_ASK_KEY;
						again = 1;
					}
					else if (result == PRESENCE_ERROR_2005)
					{
						function_3cf985();
						services_file_delete();
						if (task == logon)
						{
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->handle = 0;
							task->presence_state = STEP_FAILED;
							task->error = PRESENCE_ERROR_2005;
							task->status = ONLINE_CONNECTION_LOST;
							goto done;
						}
						else
						{
							for (i = 0; i < 4; i++)
							{
								task->user_results[i] = task->users[i].result;
								if (players[i].messages != 0)
									players[i].messages->handle = 0;
							}
							task->presence_state = STEP_FAILED;
							task->error = PRESENCE_ERROR_2005;
							task->status = ONLINE_CHANGE_FAILED;
							goto done;
						}
					}
					else
					{
						task->presence_state = STEP_FAILED;
						task->error = result;
						if (task == change)
						{
							for (i = 0; i < 4; i++)
								task->user_results[i] = task->users[i].result;
							task->status = ONLINE_CHANGE_FAILED;
							function_3cf985();
							for (i = 0; i < 4; i++)
								if (players[i].messages != 0)
									players[i].messages->handle = 0;
							goto done;
						}
						else
						{
							task->status = result == PRESENCE_ERROR_2001 ? ONLINE_PRESENCE_REFUSED : LOGON_PRESENCE_FAILED;
							goto done;
						}
					}
					break;
				case GATEWAY_LOST:
					if (reason == 2 && task == logon)
					{
						services_file_delete();
						task->status = ONLINE_CLOSED_BY_SERVER;
					}
					else
						task->status = ONLINE_CONNECTION_LOST;
					goto done;
				}
				break;
			}
			case LOGON_ASK_KEY:
			{
				task->key_request = 0;
				long k = find_service(task->services, SERVICE_SIGNATURES);
				if (task != change && k != -1)
				{
					i = 0x400;                    // i holds the size of the answer here
					if (FAILED(web_request_send(SERVICE_SIGNATURES, 0, "/xsig/GetSigningKey.ashx", 0, &i, 0, 0, &i, 0, 10000, task->event, 1, &task->key_request)))
					{
						services[k].result = ONLINE_CANNOT_LOG_ON;
						task->key_request = 0;
						again = 1;
					}
				}
				else
					again = 1;
				task->state = LOGON_KEY;
				break;
			}
			case LOGON_KEY:
				if (task->key_request != 0)
				{
					result = task_continue(task->key_request);
					if (result == 0)
						break;
					if (result == ONLINE_DONE)
					{
						byte *data;
						web_request_get_results(task->key_request, &data, &i, 0, 0, 0, 0);
						memcpy(signing_key, data, sizeof(signing_key));
						result = 0;
						signing_key_known = 1;
					}
					else
						result = ONLINE_CANNOT_LOG_ON;
					services[find_service(task->services, SERVICE_SIGNATURES)].result = result;
					task_close(task->key_request);
					task->key_request = 0;
					again = 1;
				}
				else
				{
					task->state = LOGON_PROBE;
					again = 1;
				}
				break;
			case LOGON_PROBE:
			{
				union { byte bytes[4]; dword value; } address = { 0 };
				dword close = 0;
				value = 0;
				for (long k = 0; k < 16; k++)
				{
					if (services[k].id == SERVICE_PROBE)
					{
						if (FAILED(services[k].result))
							break;
						address.value = services[k].address;
						close = services[k].ticket->count == 1;
					}
					else if (SUCCEEDED(services[k].result))
						value = 1;
				}
				// value: another service is there, too
				if (address.value != 0 && value && function_3cfbd1(address.value, close) == 4)
				{
					function_2d61cb(task->event);
					break;
				}
				if (task == logon)
					task->status = ONLINE_LOGGED_ON;
				else
				{
					function_2d61cb(logon->event);
					task->status = ONLINE_USERS_CHANGED;
				}
				memcpy(users, task->users, sizeof(users));
				online_users = users;
				task->state = LOGON_OVER;
				break;
			}
			case LOGON_OVER:
				if (task == logon && SUCCEEDED(task->status))
				{
					reason = 0;
					switch (function_3cfd65(0, &reason))
					{
					case GATEWAY_LOST:
						if (reason == 2 && task == logon)
						{
							services_file_delete();
							task->status = ONLINE_CLOSED_BY_SERVER;
							goto done;
						}
						else
							task->status = ONLINE_CONNECTION_LOST;
						goto done;
					case GATEWAY_ON:
						if (task->change_waits == 1)
						{
							task->change_waits = 0;
							if (change != 0 && change->event != task->event)
								function_2d61cb(change->event);
						}
						if (change == 0 || change->state == LOGON_OVER)
							messages_step(task);
						break;
					}
				}
				break;
			}
		}
		while (again);
	}
done:
	if (task->status != 0)
	{
		task->result = task->status;
		if ((task->status & 0xffffff00) == LOGON_DETAILS)
			task->result = ONLINE_CANNOT_LOG_ON;
		task->state = LOGON_OVER;
		if (task->presence_task != 0)
		{
			task_close(task->presence_task);
			task->presence_task = 0;
		}
		if (task->socket != -1)
		{
			function_3cd193(task->socket);
			task->socket = -1;
		}
		if (FAILED(task->status) && task == change && online_users == kept_users)
			online_users = users;
	}
	return task->result;
}
