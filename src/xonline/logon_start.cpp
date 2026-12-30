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
#define k_router_task_block_size (sizeof(s_router_task) + 4)     // bytes; as in the original 4 more than the task has
#define k_flags_of_guests       0x30000             // s_user.flags: no_teams, and bit 17, whose use is not visible here
#define k_first_good_time       0x1c19a15f088ea60   // 10 January 2002: a clock that shows an earlier time was not set

// Notes that no request can be sent, and the error of the sockets.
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

// Lists the accounts of a logon in user_list, each one once and by number, for the tickets.
__forceinline void list_accounts(c_client *client, s_logon_task *task)
{
	long i, j;
	client->user_count = 0;
	for (i = 0; i < k_most_users; i++)
	{
		if (task->users[i].id != 0)
		{
			for (j = 0; j < client->user_count; j++)
				if (client->user_list[j]->id == task->users[i].id)
					break;
			if (j == client->user_count)
				client->user_list[client->user_count++] = &task->users[i];
		}
	}
	for (i = 0; i < client->user_count - 1; i++)
		for (j = i + 1; j < client->user_count; j++)
			if (client->user_list[i]->id > client->user_list[j]->id)
			{
				s_user *user = client->user_list[i];
				client->user_list[i] = client->user_list[j];
				client->user_list[j] = user;
			}
}

// Fills in the head of a logon task, with no result yet and no socket.
__forceinline void init_logon_task(c_client *client, s_logon_task *task)
{
	client->task_init(task);
	task->run = &c_client::logon_continue;
	task->cleanup = &c_client::logon_free;
	task->result = 0;
	task->status = 0;
	task->socket = INVALID_SOCKET;
}

// Lets a logon use all that an earlier one has saved: the account of the console and the tickets.
__forceinline void allow_saved(s_logon_task *task)
{
	task->saved_machine = 1;
	task->saved_ticket = 1;
	task->saved_services = 1;
}

// Starts to open one of the files with saved tickets, unless it is open; for logon_start.
#define OPEN_TICKET_FILE(kind, state, file, file_task, close) \
	if (state == 0 || state == k_cache_none) \
	{ \
		result = cache_open(kind, 0, event, k_from_title, &file, &file_task); \
		if (FAILED(result)) \
			close(); \
		else \
			state = k_cache_opening; \
	}

// Makes the socket of the task and binds it to the port of the logon. An error goes to `error`, as k_online_unexpected, and ends the start.
#define OPEN_LOGON_SOCKET(error) \
	task->socket = ::socket(AF_INET, SOCK_DGRAM, 0); \
	if (task->socket == INVALID_SOCKET) \
	{ \
		task->set_socket_error(); \
		error = k_online_unexpected; \
		goto done; \
	} \
	s_socket_address address; \
	address.family = AF_INET; \
	address.address = 0; \
	address.port = k_port_logon; \
	if (bind_socket(task->socket, &address) != 0) \
	{ \
		task->set_socket_error(); \
		error = k_online_unexpected; \
		goto done; \
	} \
	setsockopt(task->socket, SOL_SOCKET, k_option_plain, this, k_option_plain_size);

// Marks the guests of a logon, and leaves with k_online_bad_guest if one is alone: a guest has the account of a user who has to be there,
// too.
#define MARK_GUESTS(task) \
	for (i = 0; i < k_most_users; i++) \
	{ \
		if (task->users[i].id != 0 && (task->users[i].flags & k_guest_number_mask)) \
		{ \
			task->users[i].flags |= k_flags_of_guests; \
			for (j = 0; j < k_most_users; j++) \
				if (task->users[j].id == task->users[i].id && !(task->users[j].flags & k_guest_number_mask)) \
					break; \
			if (j == k_most_users) \
			{ \
				result = k_online_bad_guest; \
				goto done; \
			} \
		} \
	}

// Starts to log on the users `in_users` (four places; null = only the console logs on) and to get them tickets for `in_count` services.
// Returns 0 with the task in `out`, once it has done its first step.
//
// Some services need others, which are added: with users the presence and the messages, with matches the probe, with teams the texts, with
// messages the texts and the storage, with storage the names of files. At most 16 may come together; that is not checked. Presence and names
// of files are added even if the title has named them: then they are there twice.
//
// Fails with k_online_no_cable, k_online_busy if there is a logon already, k_online_bad_guest if a guest is there without the user of the
// same account, or k_online_no_memory; the task is freed then, and *out is 0. Without a client the result is k_online_not_started, and
// `out` is left alone.
//
// Not every failure is cleaned up. As in the original the socket and logon_event stay open if the start fails after they were made. A
// socket that was bound then keeps the port k_port_logon, so that no later logon and no change of the users can have it as long as the
// network library runs.
//
// As in the original the result does not tell if the socket cannot be made or bound. k_online_unexpected only goes into the task, and the
// function returns what the opening of the last file has given, or a value that nothing has set if both files were open already. If that is
// an error, the task is freed, and nobody learns of the socket; else XOnlineTaskContinue finds k_online_unexpected in the task.
// @retail 0x3a4fd5
HRESULT c_client::logon_start(s_user *in_users, dword *in_services, long in_count, void *event, s_logon_task **out)
{
	HRESULT result;
	long i, j;

	if (this == 0)
		return k_online_not_started;

	long has_texts = 0;
	long has_matches = 0;
	long has_storage = 0;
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
	task->router_task_memory = (s_router_task *)memory_allocate_cleared(k_router_task_block_size, k_router_task_tag);
	if (task->router_task_memory == 0)
	{
		result = k_online_no_memory;
		goto done;
	}

	// the services of the caller, each one once
	long count;
	count = 0;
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
			case k_service_storage: has_storage = 1; break;
			case k_service_matches: has_matches = 1; break;
			case k_service_texts: has_texts = 1; break;
			}
		}
	}
	if (in_users != 0)
	{
		for (i = 0; i < k_most_users; i++)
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
		if (!has_storage)
		{
			task->services[count++].id = k_service_storage;
			has_storage = 1;
		}
	}
	if (has_storage)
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
	MARK_GUESTS(task);
	list_accounts(this, task);

	// the task; then what it may not use of the things that an earlier logon has saved
	init_logon_task(this, task);
	allow_saved(task);
	if (want_new_tickets)
	{
		task->saved_ticket = 0;
		task->saved_services = 0;
		task->new_tickets = 1;
		want_new_tickets = 0;
	}
	qword time;
	GetSystemTimeAsFileTime(&time);
	// without a clock the life of a saved ticket cannot be checked
	if (time < k_first_good_time)
		task->saved_services = 0;

	void *used_event;
	used_event = event;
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

	// Open the files of saved tickets. If a file fails to open, setup continues without its tickets.
	// If the socket then fails, the result of the last cache_open is still the result of logon_start.
	OPEN_TICKET_FILE(k_cache_kind_tickets, ticket_file_state, ticket_file, ticket_file_task, ticket_file_close)
	OPEN_TICKET_FILE(k_cache_kind_services, services_file_state, services_file, services_file_task, services_file_close)

	OPEN_LOGON_SOCKET(task->result)
	// makes the task that fetches the lists of friends, then does the first step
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
			if (task->router_task_memory != 0)
				memory_free(task->router_task_memory, k_router_task_tag);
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

// Starts a change of the users to the four `in_users`; the services stay. Until it is done only those who stay at their place, and are no
// guests, count as logged on. There has to be a logon: that is not checked. An event of 0 stands for that of the logon. Returns 0 with the task
// in `out`, once it has done its first step. Fails with k_online_busy if there is a change already, k_online_bad_guest, k_online_unexpected if
// the socket cannot be made or bound, or k_online_no_memory. The task is freed then, and *out is 0; but its socket stays open if it was made
// already, see logon_start, and user_list may still point into the task. Without a client the result is k_online_not_started, and `out` stays.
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
	// only one change at a time
	if (set_if_empty((void **)&change, task) != 0)
	{
		result = k_online_busy;
		goto done;
	}
	current = change;
	*(dword *)user_marks = 0;
	// the services stay, without results and tickets at first; the users are the new ones
	memcpy(task->services, services, sizeof(services));
	for (i = 0; i < k_service_places; i++)
	{
		task->services[i].result = k_service_pending;
		task->services[i].ticket = 0;
	}
	memcpy(task->users, in_users, sizeof(task->users));
	MARK_GUESTS(task);
	list_accounts(this, task);

	// the task, which goes through the states of a logon
	init_logon_task(this, task);
	task->reconnected = 1;             // a change has no second try
	logon->change_waits = 1;
	allow_saved(task);
	if (event == 0)
		task->event = logon->event;
	else
		task->event = event;
	task->state = k_logon_address;
	*out = task;

	OPEN_LOGON_SOCKET(result)
	if (FAILED(friends_change_players(users, task->users, task->event, (s_leave_task **)&task->presence_task)))
	{
		result = k_online_no_memory;
		goto done;
	}
	// meanwhile only those count as logged on who stay at their place
	memset(kept_users, 0, sizeof(kept_users));
	for (i = 0; i < k_most_users; i++)
	{
		if (users[i].id == task->users[i].id && !(users[i].flags & k_guest_number_mask) && !(task->users[i].flags & k_guest_number_mask))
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
