// Online library: start of a logon (logon_start) and of a change of its users (logon_change_start). Both fill in an s_logon_task and do
// its first step; the rest is done by logon_continue in logon.cpp, which the title calls through XOnlineTaskContinue. There is at most one
// logon (c_client.logon) and one change (c_client.change) at a time.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	dword __stdcall XNetGetEthernetLinkStatus();
}

#define k_port_logon            0xe904              // 1257 in network order: the own port of the requests
#define k_cable_connected       1                   // bit of XNetGetEthernetLinkStatus
#define k_gateway_block_size    0x38f8              // bytes; an s_gateway has 4 less
#define k_flags_of_guests       0x30000             // s_user.flags: no_teams, and bit 17, whose use is not visible here
#define k_first_good_time       0x1c19a15f088ea60   // 10 January 2002: a clock before that is not set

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

long __stdcall bind(long socket, const void *address, long size);

// notes that no request can be sent, and the error of the sockets
__forceinline void s_logon_task::set_socket_error()
{
	machine_state = k_request_not_sent;
	ticket_state = k_request_not_sent;
	services_state = k_request_not_sent;
	error = WSAGetLastError();
}

// Gives a socket its own address; 0, or -1 with the error in WSAGetLastError.
__forceinline long bind_socket(long socket, const s_socket_address *address)
{
	return bind(socket, address, sizeof(*address));
}

// Starts a logon of `in_users` (four places; no pointer = the console alone) to `in_count` services. Services are added that others cannot
// do without: with users the presence and the messages, with matches the probe, with teams the texts, with messages the texts and the
// storage, with storage the names of files. Presence and names of files are added without a look whether the title has named them: then
// they stand there twice. At most 16 may come together; that is not checked.
// Fails with k_online_no_cable, k_online_busy if there is a logon already, k_online_bad_guest if a guest is there without his user, or
// k_online_no_memory; the task is freed then. As in the original its socket and logon_event stay open, if it had come so far. If there is
// no socket, the original notes k_online_unexpected only in the task: the function returns the result that it had from opening the files,
// and the task stays unless that is an error.
// @retail 0x3a4fd5
HRESULT c_client::logon_start(s_user *in_users, dword *in_services, long in_count, void *event, s_logon_task **out)
{
	HRESULT result;
	long i, j;

	if (this == 0)
		return k_online_not_started;

	long has_texts = 0;
	long has_matches = 0;
	long has_files = 0;
	long has_messages = 0;
	long has_teams = 0;
	long has_probe = 0;
	s_logon_task *task = 0;

	if (!(XNetGetEthernetLinkStatus() & k_cable_connected))
	{
		result = k_online_no_cable;
		goto done;
	}
	network_configure_if_idle();
	task = (s_logon_task *)memory_allocate_cleared(sizeof(s_logon_task), k_logon_task_tag);
	if (task == 0)
	{
		result = k_online_no_memory;
		goto done;
	}
	if (set_if_empty((void **)&logon, task) != 0)
	{
		result = k_online_busy;
		goto done;
	}
	current = logon;
	task->gateway = (s_gateway *)memory_allocate_cleared(k_gateway_block_size, k_gateway_tag);
	if (task->gateway == 0)
	{
		result = k_online_no_memory;
		goto done;
	}

	// the services of the caller, each one once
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
			case k_service_probe: has_probe = 1; break;
			case k_service_teams: has_teams = 1; break;
			case k_service_messages: has_messages = 1; break;
			case k_service_storage: has_files = 1; break;
			case k_service_matches: has_matches = 1; break;
			case k_service_texts: has_texts = 1; break;
			}
		}
	}
	if (in_users != 0)
	{
		for (i = 0; i < 4; i++)
		{
			if (in_users[i].id != 0)
			{
				task->services[count++].id = k_service_presence;
				if (!has_messages)
				{
					task->services[count++].id = k_service_messages;
					has_messages = 1;
				}
				break;
			}
		}
	}
	// services that others cannot do without
	if (has_matches && !has_probe)
		task->services[count++].id = k_service_probe;
	if (has_teams && !has_texts)
	{
		task->services[count++].id = k_service_texts;
		has_texts = 1;
	}
	if (has_messages)
	{
		if (!has_texts)
			task->services[count++].id = k_service_texts;
		if (!has_files)
		{
			task->services[count++].id = k_service_storage;
			has_files = 1;
		}
	}
	if (has_files)
		task->services[count++].id = k_service_file_names;

	// by number: the same list always finds the same saved ticket
	for (j = 0; j < count - 1; j++)
		for (i = j + 1; i < count; i++)
			if (task->services[j].id > task->services[i].id)
			{
				dword id = task->services[j].id;
				task->services[j].id = task->services[i].id;
				task->services[i].id = id;
			}
	for (i = 0; i < k_service_places; i++)
		task->services[i].result = k_service_pending;

	if (in_users != 0)
		memcpy(task->users, in_users, sizeof(task->users));
	else
		memset(task->users, 0, sizeof(task->users));

	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0 && (task->users[i].flags & k_guest_number))
		{
			task->users[i].flags |= k_flags_of_guests;
			// a guest has the account of a user who is there himself
			for (j = 0; j < 4; j++)
				if (task->users[j].id == task->users[i].id && !(task->users[j].flags & k_guest_number))
					break;
			if (j == 4)
			{
				result = k_online_bad_guest;
				goto done;
			}
		}
	}

	// the accounts, each one once and by number, for the tickets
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
	task->socket = INVALID_SOCKET;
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
	get_system_time_3303f3(&time);
	// without a clock the life of a saved ticket cannot be checked
	if (time < k_first_good_time)
		task->saved_services = 0;

	void *used_event = event;
	if (used_event == 0)
	{
		used_event = logon_event = CreateEventA(0, 0, 0, 0);
		if (used_event == 0)
		{
			task->no_memory = 1;
			result = k_online_no_memory;
			goto done;
		}
	}
	task->event = used_event;
	task->state = k_logon_address;
	*out = task;

	// without a file there are no saved tickets: that is no error
	if (ticket_file_state == 0 || ticket_file_state == k_cache_none)
	{
		result = cache_open(k_cache_kind_tickets, 0, event, 0, &ticket_file, &ticket_file_task);
		if (FAILED(result))
			ticket_file_close();
		else
			ticket_file_state = k_cache_opening;
	}
	if (services_file_state == 0 || services_file_state == k_cache_none)
	{
		result = cache_open(k_cache_kind_services, 0, event, 0, &services_file, &services_file_task);
		if (FAILED(result))
			services_file_close();
		else
			services_file_state = k_cache_opening;
	}

	task->socket = ::socket(AF_INET, SOCK_DGRAM, 0);
	if (task->socket == INVALID_SOCKET)
	{
		task->set_socket_error();
		task->result = k_online_unexpected;
		goto done;
	}
	s_socket_address address;
	address.family = AF_INET;
	address.address = 0;
	address.port = k_port_logon;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		task->result = k_online_unexpected;
		goto done;
	}
	setsockopt(task->socket, SOL_SOCKET, k_option_plain, this, 4);
	if (FAILED(friends_init()))
	{
		result = k_online_no_memory;
		goto done;
	}
	if (FAILED(friends_lists_start(task->users, task->event, (s_friends_task **)&task->presence_task)))
	{
		result = k_online_no_memory;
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
			if (task->gateway != 0)
				memory_free(task->gateway, k_gateway_tag);
			if (logon == task)
			{
				logon = 0;
				current = 0;
			}
			memory_free(task, k_logon_task_tag);
		}
	}
	return result;
}

// Starts a change of the users to the four `in_users`; the services stay. Until it is done only those who stay at their place count as
// logged on. There has to be a logon: that is not checked. Fails with k_online_busy if there is a change already, k_online_bad_guest,
// k_online_unexpected without a socket, or k_online_no_memory. The task is freed then, but as in the original its socket stays open and
// user_list still points into it. An event of 0 stands for that of the logon.
// @retail 0x3a55d3
HRESULT c_client::logon_change_start(s_user *in_users, void *event, s_logon_task **out)
{
	HRESULT result;
	long i, j;

	if (this == 0)
		return k_online_not_started;

	s_logon_task *task = (s_logon_task *)memory_allocate_cleared(sizeof(s_logon_task), k_logon_task_tag);
	if (task == 0)
	{
		result = k_online_no_memory;
		goto done;
	}
	if (set_if_empty((void **)&change, task) != 0)
	{
		result = k_online_busy;
		goto done;
	}
	current = change;
	*(dword *)user_marks = 0;
	memcpy(task->services, services, sizeof(services));
	for (i = 0; i < k_service_places; i++)
	{
		task->services[i].result = k_service_pending;
		task->services[i].ticket = 0;
	}
	memcpy(task->users, in_users, sizeof(task->users));

	for (i = 0; i < 4; i++)
	{
		if (task->users[i].id != 0 && (task->users[i].flags & k_guest_number))
		{
			task->users[i].flags |= k_flags_of_guests;
			// a guest has the account of a user who is there himself
			for (j = 0; j < 4; j++)
				if (task->users[j].id == task->users[i].id && !(task->users[j].flags & k_guest_number))
					break;
			if (j == 4)
			{
				result = k_online_bad_guest;
				goto done;
			}
		}
	}

	// the accounts, each one once and by number, for the tickets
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
	task->socket = INVALID_SOCKET;
	task->reconnected = 1;             // a change has no second try
	logon->change_waits = 1;
	task->saved_machine = 1;
	task->saved_ticket = 1;
	task->saved_services = 1;
	if (event == 0)
		task->event = logon->event;
	else
		task->event = event;
	task->state = k_logon_address;
	*out = task;

	task->socket = ::socket(AF_INET, SOCK_DGRAM, 0);
	if (task->socket == INVALID_SOCKET)
	{
		task->set_socket_error();
		result = k_online_unexpected;
		goto done;
	}
	s_socket_address address;
	address.family = AF_INET;
	address.address = 0;
	address.port = k_port_logon;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		result = k_online_unexpected;
		goto done;
	}
	setsockopt(task->socket, SOL_SOCKET, k_option_plain, this, 4);
	if (FAILED(friends_change_players((long)users, task->users, task->event, (s_leave_task **)&task->presence_task)))
	{
		result = k_online_no_memory;
		goto done;
	}
	memset(kept_users, 0, sizeof(kept_users));
	for (i = 0; i < 4; i++)
	{
		if (users[i].id == task->users[i].id && !(users[i].flags & k_guest_number) && !(task->users[i].flags & k_guest_number))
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
			memory_free(task, k_logon_task_tag);
		}
	}
	return result;
}
