// Online library: starting the logon task and the task that changes the users of a logon, the name check request,
// and the bookkeeping of the peer list (pool of peers, groups by address key, sort order, request body).
// @flags /O1 /Oi
#include "xl.h"

// Results of the public functions and of the tasks: 0 = goes on
#define E_OUTOFMEMORY         0x8007000e
#define E_FAIL                0x80004005
#define ONLINE_DONE           0x1500f0    // the task has ended well
#define ONLINE_NOT_LOGGED_ON  0x80150002
#define ONLINE_NO_USER        0x80150003  // nobody at this place
#define ONLINE_BAD_GUEST      0x80150004  // a guest where none is allowed, or one whose host is missing
#define ONLINE_NOT_STARTED    0x80150005  // there is no client
#define ONLINE_FAILED         0x80150007
#define ONLINE_NO_MEMORY      0x80150008
#define ONLINE_BUSY           0x80150009  // there is one already, or it is not finished
#define ONLINE_BAD_REPLY      0x8015000a
#define ONLINE_NO_CABLE       0x80151000
// Sockets
#define AF_INET               2
#define SOCK_DGRAM            2
#define SOL_SOCKET            0xffff
#define PORT_LOGON            0xe904      // 1257 in network order: the own port of the requests
#define CP_UTF8               0xfde9
// What became of a request for a ticket (the three-bit fields of s_logon_task)
#define REQUEST_NOT_SENT      4
// States of the cache files
#define FILE_OPENING          1
#define FILE_NONE             8           // not to be used
// States of the logon
#define LOGON_ADDRESS         1           // waits until the console has an address
// State of the secure connection, as function_3cfd65 gives it
#define GATEWAY_ON            6
// Services by number
#define SERVICE_PRESENCE      1
#define SERVICE_TEXTS         2           // texts of messages, check of names
#define SERVICE_MATCHES       6
#define SERVICE_FILE_NAMES    14
#define SERVICE_FILES         15
#define SERVICE_MESSAGES      18
#define SERVICE_TEAMS         19
#define SERVICE_PROBE         20          // the second server that finds out the kind of router
// User flags
#define GUEST_NUMBER          3           // 0 = the user himself
// State of a peer
#define PEER_ONLINE           1
#define PEER_HIDDEN           4           // does not want to be seen
#define PEER_INVITED          0x4000000   // we have invited him to a game
#define PEER_INVITES          0x8000000   // he has invited us
#define PEER_ACCEPTED         0x10000000  // he has accepted our invitation
#define PEER_DECLINED         0x20000000
#define PEER_FRIEND_ASKED     0x40000000  // we have asked him to be a friend

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	void __cdecl qsort(void *, unsigned int, unsigned int, int (__cdecl *)(const void *, const void *));
	dword __stdcall XNetGetEthernetLinkStatus();
	void *__stdcall CreateEventA(void *, long, long, const char *);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
}

// stores value if *slot is empty; returns what was there
inline void *set_if_empty(void **slot, void *value)
{
	__asm
	{
		mov eax, 0
		mov ecx, slot
		mov edx, value
		cmpxchg [ecx], edx
	}
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // low two bits: guest number
	byte unknown_0c[0x70 - 0xc];
};

struct s_service                  // 0x14 bytes
{
	dword id;
	byte unknown_04[8];           // address and port
	long result;                  // 0xc
	long ticket;                  // 0x10
};

struct s_address { short family; word port; dword address; byte zero[8]; };

struct __single_inheritance c_client;
struct s_logon_task;
typedef HRESULT (c_client::*logon_callback)(s_logon_task *);
struct s_name_task;
typedef HRESULT (c_client::*name_callback)(s_name_task *);

struct s_logon_task               // 0x414 bytes
{
	logon_callback run;           // 0x0
	logon_callback cleanup;       // 0x4
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	HRESULT status;               // 0x10: the same in detail
	dword state;                  // 0x14
	byte unknown_18[0x30 - 0x18];
	dword flag_0 : 3;             // 0x30: from here to error the details of what went wrong
	dword no_memory : 1;
	dword flag_4 : 3;
	dword machine_state : 3;      // 7
	dword ticket_state : 3;       // 10
	dword services_state : 3;     // 13
	dword flag_16 : 16;
	dword error;                  // 0x34
	dword saved_machine;          // 0x38: may be used; the same for the next two
	dword saved_ticket;           // 0x3c
	dword saved_services;         // 0x40
	dword new_tickets;            // 0x44: a saved ticket must not stand in when the servers fail
	dword reconnected;            // 0x48: no second try when the gateway fails
	long socket;                  // 0x4c
	void *router_memory;          // 0x50
	byte unknown_54[0xb4 - 0x54];
	dword presence_task;          // 0xb4
	dword change_waits;           // 0xb8: a change of the users has begun; its event is set once the gateway is on
	byte unknown_bc[0xcc - 0xbc];
	s_user users[4];              // 0xcc
	s_service services[16];       // 0x28c
	byte unknown_3cc[0x414 - 0x3cc];

	void set_socket_error();
};

struct s_request                  // the web request inside a task
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[0x150 - 0x10];
};

struct s_name_task
{
	name_callback run;            // 0x0
	void (c_client::*cleanup)(s_name_task *);
	void *event;                  // 0x8
	dword state;                  // 0xc: 0 the request runs, 1 it is over
	s_request request;            // 0x10
	dword request_open;           // 0x160: has to be closed
	word count;                   // 0x164: of the names
	word unknown_166;
	byte data[1];                 // 0x168: the request, then room for the reply
};

struct s_name_request { dword title_id; word language; word count; byte names[1]; };   // each name: its length (2 bytes), then the text in UTF-8

struct s_peer_task
{
	byte unknown_00[0x164];
	dword state;                  // 0x164: 0 = to be sent
	dword result;                 // 0x168
	void *body;                   // 0x16c
	dword body_size;              // 0x170
	byte *reply;                  // 0x174
	dword reply_size;             // 0x178
	byte unknown_17c[0x1a0 - 0x17c];
	byte reply_data[0x124];       // 0x1a0
};

long __stdcall online_teams_request_method(long type);
dword __stdcall online_presence_method(dword message);
dword __stdcall online_notification_method(dword);
struct c_peer_list;

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	byte unknown_08[0x9c - 8];
	long want_new_tickets;        // 0x9c: the next logon does not use saved tickets
	byte unknown_a0[0xc0 - 0xa0];
	void *logon_event;            // 0xc0
	s_logon_task *current;        // 0xc4
	s_logon_task *logon;          // 0xc8
	s_logon_task *change;         // 0xcc
	s_user *online_users;         // 0xd0
	s_service services[16];       // 0xd4
	s_user users[4];              // 0x214
	s_user kept_users[4];         // 0x3d4
	long user_count;              // 0x594
	s_user *user_list[4];         // 0x598
	byte unknown_5a8[0x6b8 - 0x5a8];
	dword user_marks;             // 0x6b8: a byte for each user
	byte unknown_6bc[0x730 - 0x6bc];
	dword ticket_file, ticket_file_task, ticket_file_state;   // 0x730
	byte unknown_73c[0xca8 - 0x73c];
	dword services_file, services_file_task, services_file_state;   // 0xca8

	HRESULT logon_start(s_user *users, dword *services, long service_count, void *event, s_logon_task **out);
	HRESULT logon_change_start(s_user *users, void *event, s_logon_task **out);
	HRESULT text_check_get_results(s_name_task *task, long, HRESULT *results);
	void text_check_free(s_name_task *task);
	HRESULT text_check_continue(s_name_task *task);
	HRESULT text_check_allocate(word count, dword request_size, dword reply_size, name_callback run, void *event, s_name_task **out, void **request, void **reply);
	HRESULT text_check_start(word count, const wchar **names, word language, void *event, s_name_task **out);
	HRESULT message_get_method(long service, long message);
	HRESULT logon_check_user(long caller, long index);
	HRESULT notification_continue(s_peer_task *task);
	void presence_free_body(s_peer_task *task);

	s_user *logon_get_users();
	void ticket_file_close();
	void services_file_close();
	HRESULT logon_free(s_logon_task *);
	HRESULT logon_continue(s_logon_task *);
	void task_init(void *task);
	HRESULT task_continue(void *task);
	HRESULT friends_init();
	HRESULT friends_lists_start(s_user *, void *event, dword *);
	HRESULT friends_change_players(s_user *, s_user *, void *event, dword *);
	HRESULT web_request_get_results(s_request *, byte **data, dword *size, qword *, qword *, dword *status, long);
	HRESULT web_request_init(long, long, const char *, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	HRESULT cache_open(long, long, void *event, long, dword *, dword *);
	void web_request_shut_down(s_request *);
	void *memory_allocate(dword size, dword tag);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	HRESULT service_task_run(s_peer_task *);
	void function_3cfd2e();
	dword function_3cfd65(void *own_address, long reason);
	HRESULT presence_add_names(c_peer_list *list, dword order, dword count, s_user_id *users);
	HRESULT presence_clear_names(c_peer_list *list);
};

long __stdcall function_3cd188(long family, long type, long protocol);
long __stdcall function_3cd1b4(long socket, long level, long option, const void *, long size);
long __stdcall function_3cd1d2(long socket, const void *address, long size);
dword __stdcall function_3cd718();
void __stdcall function_3303f3(qword *);
extern const char *g_online_text_check_path;

__forceinline void s_logon_task::set_socket_error()
{
	machine_state = REQUEST_NOT_SENT;
	ticket_state = REQUEST_NOT_SENT;
	services_state = REQUEST_NOT_SENT;
	error = function_3cd718();
}

__forceinline long bind_socket(long socket, const s_address *address)
{
	return function_3cd1d2(socket, address, sizeof(*address));
}

// Starts a logon. Some services bring others with them, for example the one for teams needs the texts.
// @retail 0x3a4fd5
HRESULT c_client::logon_start(s_user *in_users, dword *in_services, long in_count, void *event, s_logon_task **out)
{
	HRESULT result;
	long i, j;

	if (this == 0)
		return ONLINE_NOT_STARTED;

	long has_texts = 0;
	long has_matches = 0;
	long has_files = 0;
	long has_messages = 0;
	long has_teams = 0;
	long has_probe = 0;
	s_logon_task *task = 0;

	if (!(XNetGetEthernetLinkStatus() & 1))
	{
		result = ONLINE_NO_CABLE;
		goto done;
	}
	function_3cfd2e();
	task = (s_logon_task *)memory_allocate_cleared(sizeof(s_logon_task), 0x801a);
	if (task == 0)
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	if (set_if_empty((void **)&logon, task) != 0)
	{
		result = ONLINE_BUSY;
		goto done;
	}
	current = logon;
	task->router_memory = memory_allocate_cleared(0x38f8, 0x8043);
	if (task->router_memory == 0)
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}

	long count = 0;
	for (i = 0; i < in_count; i++)
	{
		for (j = 0; j < count; j++)
			if (task->services[j].id == in_services[i])
				break;
		if (j == count)
		{
			task->services[count++].id = in_services[i];
			switch (in_services[i])
			{
			case SERVICE_PROBE: has_probe = 1; break;
			case SERVICE_TEAMS: has_teams = 1; break;
			case SERVICE_MESSAGES: has_messages = 1; break;
			case SERVICE_FILES: has_files = 1; break;
			case SERVICE_MATCHES: has_matches = 1; break;
			case SERVICE_TEXTS: has_texts = 1; break;
			}
		}
	}
	if (in_users != 0)
	{
		for (i = 0; i < 4; i++)
		{
			if (in_users[i].id != 0)
			{
				task->services[count++].id = SERVICE_PRESENCE;
				if (!has_messages)
				{
					task->services[count++].id = SERVICE_MESSAGES;
					has_messages = 1;
				}
				break;
			}
		}
	}
	// services that others cannot do without
	if (has_matches && !has_probe)
		task->services[count++].id = SERVICE_PROBE;
	if (has_teams && !has_texts)
	{
		task->services[count++].id = SERVICE_TEXTS;
		has_texts = 1;
	}
	if (has_messages)
	{
		if (!has_texts)
			task->services[count++].id = SERVICE_TEXTS;
		if (!has_files)
		{
			task->services[count++].id = SERVICE_FILES;
			has_files = 1;
		}
	}
	if (has_files)
		task->services[count++].id = SERVICE_FILE_NAMES;

	for (j = 0; j < count - 1; j++)
		for (i = j + 1; i < count; i++)
			if (task->services[j].id > task->services[i].id)
			{
				dword id = task->services[j].id;
				task->services[j].id = task->services[i].id;
				task->services[i].id = id;
			}
	for (i = 0; i < 16; i++)
		task->services[i].result = 1;

	if (in_users != 0)
		memcpy(task->users, in_users, sizeof(task->users));
	else
		memset(task->users, 0, sizeof(task->users));

	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0 && (task->users[i].flags & GUEST_NUMBER))
		{
			task->users[i].flags |= 0x30000;
			for (j = 0; j < 4; j++)
				if (task->users[j].id == task->users[i].id && !(task->users[j].flags & GUEST_NUMBER))
					break;
			if (j == 4)
			{
				result = ONLINE_BAD_GUEST;
				goto done;
			}
		}
	}

	user_count = 0;
	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0)
		{
			for (j = 0; j < user_count; j++)
				if (user_list[j]->id == task->users[i].id)
					break;
			if (j == user_count)
				user_list[user_count++] = &task->users[i];
		}
	}
	for (i = 0; i < user_count - 1; i++)
		for (j = i + 1; j < user_count; j++)
			if (user_list[i]->id > user_list[j]->id)
			{
				s_user *user = user_list[i];
				user_list[i] = user_list[j];
				user_list[j] = user;
			}

	task_init(task);
	task->run = &c_client::logon_continue;
	task->cleanup = &c_client::logon_free;
	task->result = 0;
	task->status = 0;
	task->socket = -1;
	task->saved_machine = 1;
	task->saved_ticket = 1;
	task->saved_services = 1;
	if (want_new_tickets)
	{
		task->saved_ticket = 0;
		task->saved_services = 0;
		task->new_tickets = 1;
		want_new_tickets = 0;
	}
	qword time;
	function_3303f3(&time);
	// the clock is before 10 January 2002: it is not set, the life of the saved tickets cannot be checked
	if (time < 0x1c19a15f088ea60)
		task->saved_services = 0;

	void *used_event = event;
	if (used_event == 0)
	{
		used_event = logon_event = CreateEventA(0, 0, 0, 0);
		if (used_event == 0)
		{
			task->no_memory = 1;
			result = ONLINE_NO_MEMORY;
			goto done;
		}
	}
	task->event = used_event;
	task->state = LOGON_ADDRESS;
	*out = task;

	if (ticket_file_state == 0 || ticket_file_state == FILE_NONE)
	{
		result = cache_open(1, 0, event, 0, &ticket_file, &ticket_file_task);
		if (FAILED(result))
			ticket_file_close();
		else
			ticket_file_state = FILE_OPENING;
	}
	if (services_file_state == 0 || services_file_state == FILE_NONE)
	{
		result = cache_open(2, 0, event, 0, &services_file, &services_file_task);
		if (FAILED(result))
			services_file_close();
		else
			services_file_state = FILE_OPENING;
	}

	task->socket = function_3cd188(AF_INET, SOCK_DGRAM, 0);
	if (task->socket == -1)
	{
		task->set_socket_error();
		task->result = ONLINE_FAILED;
		goto done;
	}
	s_address address;
	address.family = AF_INET;
	address.address = 0;
	address.port = PORT_LOGON;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		task->result = ONLINE_FAILED;
		goto done;
	}
	function_3cd1b4(task->socket, SOL_SOCKET, 0x4001, this, 4);
	if (FAILED(friends_init()))
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	if (FAILED(friends_lists_start(task->users, task->event, &task->presence_task)))
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	logon_continue(task);
	result = 0;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
		{
			if (task->router_memory != 0)
				memory_free(task->router_memory, 0x8043);
			if (logon == task)
			{
				logon = 0;
				current = 0;
			}
			memory_free(task, 0x801a);
		}
	}
	return result;
}

// Starts a change of the users; the services stay. Until it is done only those who stay at their place count as logged on.
// @retail 0x3a55d3
HRESULT c_client::logon_change_start(s_user *in_users, void *event, s_logon_task **out)
{
	HRESULT result;
	long i, j;

	if (this == 0)
		return ONLINE_NOT_STARTED;

	s_logon_task *task = (s_logon_task *)memory_allocate_cleared(sizeof(s_logon_task), 0x801a);
	if (task == 0)
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	if (set_if_empty((void **)&change, task) != 0)
	{
		result = ONLINE_BUSY;
		goto done;
	}
	current = change;
	user_marks = 0;
	memcpy(task->services, services, sizeof(services));
	for (i = 0; i < 16; i++)
	{
		task->services[i].result = 1;
		task->services[i].ticket = 0;
	}
	memcpy(task->users, in_users, sizeof(task->users));

	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0 && (task->users[i].flags & GUEST_NUMBER))
		{
			task->users[i].flags |= 0x30000;
			for (j = 0; j < 4; j++)
				if (task->users[j].id == task->users[i].id && !(task->users[j].flags & GUEST_NUMBER))
					break;
			if (j == 4)
			{
				result = ONLINE_BAD_GUEST;
				goto done;
			}
		}
	}

	user_count = 0;
	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0)
		{
			for (j = 0; j < user_count; j++)
				if (user_list[j]->id == task->users[i].id)
					break;
			if (j == user_count)
				user_list[user_count++] = &task->users[i];
		}
	}
	for (i = 0; i < user_count - 1; i++)
		for (j = i + 1; j < user_count; j++)
			if (user_list[i]->id > user_list[j]->id)
			{
				s_user *user = user_list[i];
				user_list[i] = user_list[j];
				user_list[j] = user;
			}

	task_init(task);
	task->run = &c_client::logon_continue;
	task->cleanup = &c_client::logon_free;
	task->result = 0;
	task->status = 0;
	task->socket = -1;
	task->reconnected = 1;
	logon->change_waits = 1;
	task->saved_machine = 1;
	task->saved_ticket = 1;
	task->saved_services = 1;
	if (event == 0)
		task->event = logon->event;
	else
		task->event = event;
	task->state = LOGON_ADDRESS;
	*out = task;

	task->socket = function_3cd188(AF_INET, SOCK_DGRAM, 0);
	if (task->socket == -1)
	{
		task->set_socket_error();
		result = ONLINE_FAILED;
		goto done;
	}
	s_address address;
	address.family = AF_INET;
	address.address = 0;
	address.port = PORT_LOGON;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		result = ONLINE_FAILED;
		goto done;
	}
	function_3cd1b4(task->socket, SOL_SOCKET, 0x4001, this, 4);
	if (FAILED(friends_change_players(users, task->users, task->event, &task->presence_task)))
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	memset(kept_users, 0, sizeof(kept_users));
	for (i = 0; i < 4; i++)
	{
		if (users[i].id == task->users[i].id && !(users[i].flags & GUEST_NUMBER) && !(task->users[i].flags & GUEST_NUMBER))
			kept_users[i] = users[i];
	}
	online_users = kept_users;
	logon_continue(task);
	result = 0;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
		{
			if (change == task)
			{
				change = 0;
				current = 0;
			}
			memory_free(task, 0x801a);
		}
	}
	return result;
}

// A result for each text.
// @retail 0x3a596e
HRESULT c_client::text_check_get_results(s_name_task *task, long, HRESULT *results)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (task->state != 1)
		return ONLINE_BUSY;

	byte *data;
	dword size;
	qword start, end;
	dword status;
	HRESULT result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
	if (SUCCEEDED(result))
	{
		memcpy(results, data + 2, *(word *)data * 4);
		if (result == ONLINE_DONE)
			result = 0;
	}
	return result;
}

// @retail 0x3a59e0
void c_client::text_check_free(s_name_task *task)
{
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	memory_free(task, 0xa7);
}

// Waits for the reply. The result is 1 if one of the texts was refused.
// @retail 0x3a5a13
HRESULT c_client::text_check_continue(s_name_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = task_continue(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			byte *data;
			dword size;
			qword start, end;
			dword status;
			result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == 200)
				{
					if (size < 2)
						result = ONLINE_BAD_REPLY;
					else
					{
						word count = *(word *)data;
						if (count != task->count || size < count * sizeof(long) + 2)
							result = ONLINE_BAD_REPLY;
						else
						{
							result = ONLINE_DONE;
							for (word i = 0; i < count; i++)
								if (((long *)(data + 2))[i] < 0)
								{
									result = 1;
									break;
								}
						}
					}
				}
				else
					result = ONLINE_FAILED;
			}
		}
		task->request.result = result;
		task->state = 1;
		break;
	case 1:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Memory for the task, its request and its reply, in one block.
// @retail 0x3a5aea
HRESULT c_client::text_check_allocate(word count, dword request_size, dword reply_size, name_callback run, void *event, s_name_task **out, void **request, void **reply)
{
	*out = (s_name_task *)memory_allocate(request_size + reply_size + 0x168, 0xa7);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::text_check_free;
	(*out)->event = event;
	(*out)->state = 1;
	memset(&(*out)->request, 0, sizeof(s_request));
	(*out)->request_open = 0;
	(*out)->count = count;
	*request = (*out)->data;
	*reply = (byte *)*request + request_size;
	return 0;
}

// Asks the server whether texts, such as the name of a team, are allowed.
// @retail 0x3a5b82
HRESULT c_client::text_check_start(word count, const wchar **names, word language, void *event, s_name_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;

	s_name_task *task;
	s_name_request *request;
	void *reply;
	dword size = 0;
	word i;
	for (i = 0; i < count; i++)
		size += WideCharToMultiByte(CP_UTF8, 0, names[i], -1, 0, 0, 0, 0);
	*out = 0;
	size += count * 2 + 8;
	dword reply_size = count * 4 + 0x102;
	HRESULT result = text_check_allocate(count, size, reply_size, &c_client::text_check_continue, event, &task, (void **)&request, &reply);
	if (SUCCEEDED(result))
	{
		request->title_id = title_id;
		request->language = language;
		request->count = count;
		byte *name = request->names;
		dword left = size - 8;
		for (i = 0; i < count; i++)
		{
			left -= 2;
			int length = WideCharToMultiByte(CP_UTF8, 0, names[i], -1, (char *)name + 2, left, 0, 0);
			left -= length;
			*(word *)name = (word)length;
			name += length + 2;
		}
		result = web_request_init(SERVICE_TEXTS, 0, g_online_text_check_path, reply, reply_size, 0, 0, request, size, 30000, event, &task->request, 0, 0);
		if (SUCCEEDED(result))
		{
			task->request_open = 1;
			task->state = 0;
			*out = task;
			task = 0;
		}
	}
	if (task != 0)
		text_check_free(task);
	return result;
}

// The number of the web method that a message belongs to: 0 = presence, 1 = notification, else teams.
// @retail 0x3a5ce4
HRESULT c_client::message_get_method(long service, long message)
{
	if (service == 0)
		return online_presence_method(message);
	if (service == 1)
		return online_notification_method(message);
	return online_teams_request_method(message);
}

// An error if there is no logon, no user at this place, or only a guest.
// @retail 0x3a5e69
HRESULT c_client::logon_check_user(long, long index)
{
	HRESULT result = 0;
	s_user *user = logon_get_users();
	if (user == 0)
		result = ONLINE_NOT_LOGGED_ON;
	else
	{
		user += index;
		if (((dword *)&user->id)[0] == 0 && ((dword *)&user->id)[1] == 0)   // tested by halves
			result = ONLINE_NO_USER;
		else if (user->flags & GUEST_NUMBER)
			result = ONLINE_BAD_GUEST;
	}
	return result;
}

// Continues a web request; then the error in the reply counts.
// @retail 0x3a5ea6
HRESULT c_client::notification_continue(s_peer_task *task)
{
	HRESULT result = service_task_run(task);
	if (result != 0 && SUCCEEDED(result))
	{
		result = *(HRESULT *)(task->reply + 0x2a);
		if (result == 0)
			result = ONLINE_DONE;
	}
	return result;
}

// Frees the body of a request.
// @retail 0x3a5ecd
void c_client::presence_free_body(s_peer_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, 0x8f);
		task->body = 0;
	}
}

// ---- the peer list

struct s_peer                     // 0x44 bytes: another player whose state is watched
{
	qword id;
	dword field_8;
	dword online : 1;             // 0xc: see PEER_ONLINE
	dword flag_1 : 1;
	dword hidden : 1;
	dword flag_3 : 1;
	dword flag_4 : 1;
	dword flag_5 : 22;
	dword invites : 1;            // 27: he has invited us to a game
	dword flag_28 : 4;
	byte session[8];              // 0x10: the game he is in, 0 = none
	byte unknown_18[0x40 - 0x18];
	s_peer *next;                 // 0x40
};

struct c_peer_pool
{
	s_peer peers[1000];           // 0x0
	s_peer *free;                 // 0x109a0
	s_peer *used;                 // 0x109a4

	void add_used(s_peer *peer);
	void remove_used(s_peer *peer);
	void add_free(s_peer *peer);
	s_peer *take_free();
};

struct s_peer_group               // 0x14 bytes: peers in the same game
{
	byte session[8];
	byte inviting;                // 0x8: how many of them have invited us
	long flag_4;                  // 0xc: of the peer that came last
	dword count;                  // 0x10
};

struct s_peer_slot { dword order; s_peer *peer; s_peer_group *group; };
struct s_peer_name { qword id; dword order; dword unknown_c; };   // order: given by the game, the larger ones come first

struct c_peer_list
{
	byte unknown_00[0x10];
	s_peer_task *task;            // 0x10
	byte unknown_14[8];
	long user;                    // 0x1c
	c_peer_pool pool;             // 0x20
	s_peer_slot slots[1000];      // 0x109c8: who is watched
	dword slot_count;             // 0x138a8
	dword unknown_138ac;
	s_peer_name names[1000];      // 0x138b0: whom the game wants to watch
	dword name_count;             // 0x17730
	byte unknown_17734[8];
	dword state;                  // 0x1773c: 1 = the server watches the peers for us
	s_peer_group groups[1000];    // 0x17740
	s_peer_group no_group;        // 0x1c560: of those who are in no game
	c_client *client;             // 0x1c574

	HRESULT fill_slot(long slot, long name);
	void free_slot(long slot);
	HRESULT join_group(long slot);
	void leave_group(long slot);
	void sort();
	HRESULT prepare_request();
};

// @retail 0x3a5d0d
void c_peer_pool::add_used(s_peer *peer)
{
	if (used == 0)
		used = peer;
	else
	{
		peer->next = used;
		used = peer;
	}
}

// @retail 0x3a5d2d
void c_peer_pool::remove_used(s_peer *peer)
{
	if (used == peer)
		used = used->next;
	else
	{
		s_peer *before = used;
		while (before->next != peer)
			before = before->next;
		before->next = before->next->next;
	}
}

// @retail 0x3a5d58
void c_peer_pool::add_free(s_peer *peer)
{
	if (free == 0)
		free = peer;
	else
	{
		peer->next = free;
		free = peer;
	}
}

// A free peer, 0 if there is none.
// @retail 0x3a5d78
s_peer *c_peer_pool::take_free()
{
	s_peer *result = 0;
	s_peer *peer = free;
	if (peer != 0)
	{
		result = peer;
		free = peer->next;
		peer->next = 0;
	}
	return result;
}

// Adds users to those the game wants to watch, up to 1000. Who is there already with the same order number is left out.
// @retail 0x3a5d94
HRESULT c_client::presence_add_names(c_peer_list *list, dword order, dword count, s_user_id *users)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	for (dword i = 0; i < count; i++)
	{
		dword known = list->name_count;
		for (dword j = 0; j < known; j++)
			if (users[i].id == list->names[j].id && order == list->names[j].order)
				goto next;
		if (list->name_count >= 1000)
			break;
		list->names[list->name_count].id = users[i].id;
		list->names[list->name_count].order = order;
		list->name_count++;
next:	;
	}
	return 0;
}

// @retail 0x3a5e3f
HRESULT c_client::presence_clear_names(c_peer_list *list)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	list->name_count = 0;
	memset(list->names, 0, sizeof(list->names));
	return 0;
}

// Takes a peer for one of the wanted users. He is in no game at first.
// @retail 0x3a5ef0
HRESULT c_peer_list::fill_slot(long slot, long name)
{
	HRESULT result = 0;
	s_peer *peer = pool.take_free();
	if (peer == 0)
		result = E_FAIL;
	else
	{
		slots[slot].order = names[name].order;
		slots[slot].peer = peer;
		slots[slot].group = &no_group;
		no_group.count++;
		slots[slot].peer->id = names[name].id;
		pool.add_used(peer);
	}
	return result;
}

// @retail 0x3a5f7c
void c_peer_list::free_slot(long slot)
{
	pool.remove_used(slots[slot].peer);
	pool.add_free(slots[slot].peer);
	slots[slot].peer = 0;
}

// the named result keeps the three-way value of the byte compare
inline int compare_sessions(const byte *a, const byte *b) { int order = memcmp(a, b, 8); return order; }

// Puts a peer into the group of his game. If the group exists it only counts him: the slot does not learn which group it is.
// @retail 0x3a5fa9
HRESULT c_peer_list::join_group(long slot)
{
	s_peer *peer = slots[slot].peer;
	byte none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	if (compare_sessions(peer->session, none) == 0)
	{
		no_group.count++;
		slots[slot].group = &no_group;
	}
	else
	{
		dword unused = 1000;
		for (dword i = 0; i < 1000; i++)
		{
			if (compare_sessions(peer->session, groups[i].session) == 0)
			{
				groups[i].count++;
				groups[i].flag_4 = peer->flag_4;
				if (peer->invites)
					groups[i].inviting++;
				return 0;
			}
			if (groups[i].count == 0 && unused == 1000)
				unused = i;
		}
		*(qword *)groups[unused].session = *(qword *)peer->session;
		groups[unused].count++;
		groups[unused].flag_4 = peer->flag_4;
		if (peer->invites)
			groups[unused].inviting++;
		slots[slot].group = &groups[unused];
	}
	return 0;
}

// @retail 0x3a60ea
void c_peer_list::leave_group(long slot)
{
	s_peer_group *group = slots[slot].group;
	s_peer *peer = slots[slot].peer;
	if (--group->count == 0)
		memset(group->session, 0, 8);
	else if (peer->invites)
	{
		if (group->inviting)
			group->inviting--;
	}
}

// Order of the games: first those with invitations for us, then flag_4, then the larger ones.
// @retail 0x3a6122
int __stdcall online_compare_peer_groups(const s_peer_group *a, const s_peer_group *b)
{
	if (a == b)
		return 0;
	if (a->inviting > b->inviting)
		return -1;
	if (a->inviting < b->inviting)
		return 1;
	if (a->flag_4 && !b->flag_4)
		return -1;
	if (!a->flag_4 && b->flag_4)
		return 1;
	if (a->count > b->count)
		return -1;
	if (a->count < b->count)
		return 1;
	return compare_sessions(a->session, b->session);
}

struct s_peer_flags { byte unknown_00[0xc]; dword flags; };

// Order within a game: who invites us, has accepted, was invited, asks to be a friend, was asked; then who is online.
// @retail 0x3a6180
int __stdcall online_compare_peers(const s_peer_flags *a, const s_peer_flags *b)
{
	int order;
	if (a->flags != b->flags)
	{
		order = (b->flags & PEER_INVITES) - (a->flags & PEER_INVITES);
		if (order != 0)
			return order;
		order = (b->flags & PEER_ACCEPTED) - (a->flags & PEER_ACCEPTED);
		if (order != 0)
			return order;
		order = ((b->flags & PEER_INVITED) && !(b->flags & PEER_DECLINED)) - ((a->flags & PEER_INVITED) && !(a->flags & PEER_DECLINED));
		if (order != 0)
			return order;
		// the topmost bit, moved out of the sign: he has asked us to be a friend
		order = ((b->flags >> 1) & PEER_FRIEND_ASKED) - ((a->flags >> 1) & PEER_FRIEND_ASKED);
		if (order != 0)
			return order;
		order = (b->flags & PEER_FRIEND_ASKED) - (a->flags & PEER_FRIEND_ASKED);
		if (order != 0)
			return order;
	}
	int first = a->flags & PEER_ONLINE;
	if (a->flags & PEER_HIDDEN)
		first = 0;
	int second = b->flags & PEER_ONLINE;
	if (b->flags & PEER_HIDDEN)
		second = 0;
	return second - first;
}

// For qsort: by order number, larger ones first, then by game, then by peer.
// @retail 0x3a622b
int __cdecl online_compare_peer_slots(const void *left, const void *right)
{
	const s_peer_slot *a = (const s_peer_slot *)left;
	const s_peer_slot *b = (const s_peer_slot *)right;
	if (a->order > b->order)
		return -1;
	if (a->order < b->order)
		return 1;
	int order = online_compare_peer_groups(a->group, b->group);
	if (order == 0)
		order = online_compare_peers((const s_peer_flags *)a->peer, (const s_peer_flags *)b->peer);
	return order;
}

// @retail 0x3a6264
void c_peer_list::sort()
{
	qsort(slots, slot_count, sizeof(s_peer_slot), online_compare_peer_slots);
}

#pragma pack(push, 1)
struct s_peer_body
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	long user;                    // 0x8
	byte address[0x14];           // 0xc
	qword id;                     // 0x20
	word count;                   // 0x28
	qword ids[1];                 // 0x2a
};
#pragma pack(pop)

// Fills in the request that tells the server whom to watch; an error without a gateway.
// @retail 0x3a6281
HRESULT c_peer_list::prepare_request()
{
	HRESULT result = 0;
	s_user *users = client->logon_get_users();
	task->body_size = slot_count * 8 + 0x2a;
	s_peer_body *body = (s_peer_body *)task->body;
	body->type = 0x412;                 // watch these peers
	body->size = slot_count * 8 + 0xa;
	body->user = user;
	body->id = users[user].id;
	body->count = (word)slot_count;
	if (client->function_3cfd65(body->address, 0) != GATEWAY_ON)
		result = E_FAIL;
	else
	{
		qword *ids = body->ids;
		for (dword i = 0; i < slot_count; i++)
			ids[i] = slots[i].peer->id;
		task->reply = task->reply_data;
		task->reply_size = 0x124;
		task->state = 0;
		state = 1;
	}
	return result;
}
#pragma pack(pop)
