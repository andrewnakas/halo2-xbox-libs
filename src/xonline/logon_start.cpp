// Online library: start of a logon and of a change of its users.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	dword __stdcall XNetGetEthernetLinkStatus();
}

// Sockets
#define PORT_LOGON            0xe904      // 1257 in network order: the own port of the requests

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

long __stdcall function_3cd1d2(long socket, const void *address, long size);

__forceinline void s_logon_task::set_socket_error()
{
	machine_state = REQUEST_NOT_SENT;
	ticket_state = REQUEST_NOT_SENT;
	services_state = REQUEST_NOT_SENT;
	error = function_3cd718();
}

__forceinline long bind_socket(long socket, const s_socket_address *address)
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
	task->gateway = (s_gateway *)memory_allocate_cleared(0x38f8, 0x8043);
	if (task->gateway == 0)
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
			case SERVICE_STORAGE: has_files = 1; break;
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
			task->services[count++].id = SERVICE_STORAGE;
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

	if (ticket_file_state == 0 || ticket_file_state == CACHE_NONE)
	{
		result = cache_open(1, 0, event, 0, &ticket_file, &ticket_file_task);
		if (FAILED(result))
			ticket_file_close();
		else
			ticket_file_state = CACHE_OPENING;
	}
	if (services_file_state == 0 || services_file_state == CACHE_NONE)
	{
		result = cache_open(2, 0, event, 0, &services_file, &services_file_task);
		if (FAILED(result))
			services_file_close();
		else
			services_file_state = CACHE_OPENING;
	}

	task->socket = function_3cd188(AF_INET, SOCK_DGRAM, 0);
	if (task->socket == -1)
	{
		task->set_socket_error();
		task->result = ONLINE_UNEXPECTED;
		goto done;
	}
	s_socket_address address;
	address.family = AF_INET;
	address.address = 0;
	address.port = PORT_LOGON;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		task->result = ONLINE_UNEXPECTED;
		goto done;
	}
	function_3cd1b4(task->socket, SOL_SOCKET, 0x4001, this, 4);
	if (FAILED(friends_init()))
	{
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	if (FAILED(friends_lists_start(task->users, task->event, (s_friends_task **)&task->presence_task)))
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
			if (task->gateway != 0)
				memory_free(task->gateway, 0x8043);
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
	*(dword *)user_marks = 0;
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
		result = ONLINE_UNEXPECTED;
		goto done;
	}
	s_socket_address address;
	address.family = AF_INET;
	address.address = 0;
	address.port = PORT_LOGON;
	if (bind_socket(task->socket, &address) != 0)
	{
		task->set_socket_error();
		result = ONLINE_UNEXPECTED;
		goto done;
	}
	function_3cd1b4(task->socket, SOL_SOCKET, 0x4001, this, 4);
	if (FAILED(friends_change_players((long)users, task->users, task->event, (s_leave_task **)&task->presence_task)))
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
