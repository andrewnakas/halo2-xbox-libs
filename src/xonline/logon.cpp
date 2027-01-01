// Online library: the logon step by step, the watch over it, and its end. logon_start.cpp makes the task; logon_continue below does the
// work and is the place to begin; logon_free ends it. These two also change the users of a logon: then the task is `change` and not
// `logon`. The small functions in front answer questions about the services of the logon: result, address, key, and the messages that
// show the ticket to a service. The network library asks the same by the functions network_...
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "key_exchange.h"

#define STATUS_UNSUCCESSFUL        0xc0000001  // of the kernel: it has failed, no reason is given
#define k_presence_error_2001        0x80152001  // answers of the presence server; what they mean is not visible here,
#define k_presence_error_2005        0x80152005  // but after the second one the saved tickets of the services are thrown away

// milliseconds
#define k_address_pause              200         // from one look at our address to the next
#define k_logon_time                 90000       // for the whole logon, from the address on
#define k_key_timeout                10000       // for the answer with the signing key

#define k_key_method                 0           // of k_service_signatures: gives the signing key

// flags of XNetGetTitleXnAddr; 0 = not known yet
#define k_address_has_router         0x20
#define k_address_has_name_server    0x40
#define k_address_failed             0x8000

#define k_key_answer_room            0x400       // bytes for the answer with the signing key
#define k_exchange_count             (k_exchange_size / 4)   // dwords of a number of the key exchange
#define k_ticket_extra_size          0x118       // room for what goes with a ticket when it is sent
#define k_session_user_flags         0x1f        // s_service_session.user_bits, for each user: these bits of the flags,
#define k_session_user_here          0x20        // the user is there,
#define k_session_place_shift        6           // and the place in the ticket

// Returns the place of a service in the list, or -1 if it is not there.
__forceinline long find_service(const s_service *services, dword id)
{
	for (long i = 0; i < k_service_places; i++)
		if (services[i].id == id)
			return i;
	return -1;
}

// Goes on with the task of a file with tickets as long as it opens, stores or saves the file, and notes in `file_state` when it is done. Once all
// tickets are there, saves the file if there is something new in it (`dirty`). After an error closes it with `close`.
#define CONTINUE_FILE(file, file_task, file_state, dirty, close) \
	result = 0; \
	if (file_state == k_cache_opening || file_state == k_cache_storing || file_state == k_cache_saving) \
	{ \
		result = task_continue(file_task); \
		if (result == k_online_done) \
		{ \
			if (file_state == k_cache_opening) \
				file_state = k_cache_open; \
			else if (file_state == k_cache_storing) \
				file_state = k_cache_stored; \
			else if (file_state == k_cache_saving) \
				file_state = k_cache_saved; \
		} \
	} \
	if (dirty && task->state >= k_logon_take_services && (file_state == k_cache_open || file_state == k_cache_stored)) \
	{ \
		result = cache_save(file, file_task); \
		if (SUCCEEDED(result)) \
			file_state = k_cache_saving; \
		dirty = 0; \
	} \
	if (FAILED(result)) \
		close()

// Hands what a ticket says about the service with the number `service_id` to that service of the logon task. One without a result yet is asked
// for with the next ticket.
#define TAKE_RESULT(from, service_id, service_result, service_port) \
	k = find_service(task->services, service_id); \
	task->services[k].result = service_result; \
	if (task->services[k].result == k_service_pending) \
		task->wanted[task->wanted_count++] = task->services[k].id; \
	else if (task->services[k].result == 0) \
	{ \
		task->services[k].port = service_port; \
		task->services[k].address = (from)->address; \
		task->services[k].ticket = from; \
	}

// Frees the tickets of the client and takes over those of a logon task.
#define TAKE_TICKETS(client, task) \
	for (i = 0; i < (client)->ticket_count; i++) \
		(client)->heap_free((client)->tickets[i]); \
	(client)->ticket_count = task->ticket_count; \
	memcpy((client)->tickets, task->tickets, (client)->ticket_count * sizeof((client)->tickets[0])); \
	task->ticket_count = 0

// Closes and deletes the file with the tickets of the services.
// @retail 0x3a36ed
void c_client::services_file_delete()
{
	services_file_close();
	cache_delete(k_cache_kind_services);
}

// Ends a logon or a change of users at any time, with all tasks that belong to it, and frees it (cleanup function of the task). The end of the
// logon also closes the secure connection and the files with tickets, and forgets users, services and tickets.
// @retail 0x3a3700
void c_client::logon_free(s_logon_task *task)
{
	// the event, the timer and the socket
	network_poll_logon(0, 0);
	network_set_timer(&task->timer, 0, k_never);
	server_address = 0;
	if (task->socket != INVALID_SOCKET)
	{
		closesocket(task->socket);
		task->socket = INVALID_SOCKET;
	}
	// all tasks that may be under way, and the tickets that were not taken over
	if (task->router_task != 0)
		task_close(task->router_task);
	if (task->router_task_memory != 0)
		memory_free(task->router_task_memory, k_router_task_tag);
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
	// the end of the logon itself: files, friends, connection, users, services
	if (logon == task)
	{
		ticket_file_close();
		services_file_close();
		friends_shut_down();
		network_log_off();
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
		memory_free(logon, k_logon_task_tag);
		logon = 0;
	}
	// or only of a change of the users
	else if (change == task)
	{
		memory_free(change, k_logon_task_tag);
		change = 0;
	}
	current = 0;
}

// Returns true if the user with this account is logged on, and not only a guest with the same account. The users must be known
// (logon_is_complete): that is not checked.
// @retail 0x3a389d
long c_client::logon_has_user(qword id)
{
	return logon_find_user(id) != -1;
}

// Returns the result that a service has in the logon, 0 = it can be used. `info`, if it is not 0, gets number, address and port of the
// service, also if its result is an error. Returns k_online_not_logged_on without a logon, k_online_service_not_wanted if the logon does not
// have the service, k_online_not_started without a client.
// @retail 0x3a38b7
HRESULT c_client::service_get_info(dword id, s_service_info *info)
{
	if (this == 0)
		return k_online_not_started;
	if (logon == 0)
		return k_online_not_logged_on;
	long i = find_service(services, id);
	if (i == -1)
		return k_online_service_not_wanted;
	if (info != 0)
		*info = *(s_service_info *)&services[i];       // the first part of the record
	return services[i].result;
}

// Returns the key and the numbers that go with the ticket of a service; 0 if there is no ticket for it.
// @retail 0x3a3920
s_service_session *c_client::service_get_session(dword id)
{
	long i = find_service(services, id);
	s_services_ticket *ticket = i == -1 ? 0 : services[i].ticket;
	return ticket != 0 ? &ticket->session : 0;
}

// Builds the message that shows the ticket to a service. The caller's `data` goes along, encrypted; `time` gets the time in the
// message, by which service_check_reply knows the answer. `out_size`: in the room in `out`, out the size of the message, both in bytes.
// Fails without a ticket for the service.
// @retail 0x3a3960
HRESULT c_client::service_make_request(dword id, int64 *time, byte *data, dword data_size, byte *out, dword *out_size)
{
	long i = find_service(services, id);
	if (i != -1 && services[i].ticket != 0)
		return service_encode_request(services[i].ticket, time, data, data_size, out, out_size);
	return STATUS_UNSUCCESSFUL;
}

// Checks a service's reply to a ticket request and copies exactly `out_size` bytes to `out`. The reply must name one of the `count`
// request times. Returns 0 on success or an error if the reply is wrong or the ticket is missing. The caller must supply writable
// storage for `data`. Decryption can change it even if the check fails.
// @retail 0x3a39b3
HRESULT c_client::service_check_reply(dword id, const int64 *times, dword count, byte *out, dword out_size, const byte *data, dword data_size)
{
	long i = find_service(services, id);
	if (i != -1 && services[i].ticket != 0)
		return service_decode_reply(services[i].ticket, times, count, out, out_size, data, data_size);
	return STATUS_UNSUCCESSFUL;
}

// Returns the key and the numbers that go with the ticket of a service, for the network library, which connects to it; 0 if there is no
// ticket for it.
// @retail 0x3a3a09
s_service_session *c_client::network_get_session(dword service_id)
{
	return service_get_session(service_id);
}

// Makes the ticket request for a service, for the network library. Returns true if service_make_request has made one.
// @retail 0x3a3a0e
long c_client::network_make_request(dword service_id, void *time, void *digest, dword digest_size, void *ticket, dword *ticket_size)
{
	return SUCCEEDED(service_make_request(service_id, (int64 *)time, (byte *)digest, digest_size, (byte *)ticket, ticket_size));
}

// Checks the service's reply for the network. Returns true if service_check_reply accepts it and copies the digest to `digest`.
// The caller must supply writable storage for `answer`. Decryption can change it even if the check fails.
// @retail 0x3a3a35
long c_client::network_check_reply(dword service_id, const void *times, dword count, void *digest, dword digest_size, const void *answer, dword answer_size)
{
	return SUCCEEDED(service_check_reply(service_id, (const int64 *)times, count, (byte *)digest, digest_size, (const byte *)answer, answer_size));
}

// Returns the address of a service, 0 if the logon does not have it.
// @retail 0x3a3a5f
dword c_client::network_get_service_address(dword service_id)
{
	s_service_info info;
	if (SUCCEEDED(service_get_info(service_id, &info)))
		return info.address;
	return 0;
}

// ---- the steps of logon_continue
//
// The first ones are macros, because they stand there more than once, and some of them jump. The others are functions, in the order in which
// they are taken. A step that lets the next state follow in the same call sets `again` to 1. Some steps get a variable of logon_continue by
// reference, mostly the index `i`, although each could have its own: only for the compiler, see docs/STEERED.md.

// Ends the logon, or the change of the users, with an error.
#define END_WITH(error) \
	{ \
		task->status = error; \
		goto done; \
	}

// Closes one of the tasks that belong to the logon, and forgets it.
#define CLOSE_TASK(member) \
	task_close(task->member); \
	task->member = 0;

// Asks for a ticket for the services in task->wanted.
#define START_SERVICES_TICKET() \
	result = services_ticket_start(task->console_ticket, task->wanted, task->wanted_count, task->saved_services, task->event, \
		&task->services_task); \
	if (FAILED(result)) \
		END_WITH(result)

// Declares `ids`, the account of each user as the network wants it: 0 for a guest, as for an empty place.
#define LIST_NETWORK_IDS(ids) \
	qword ids[k_most_users]; \
	for (i = 0; i < k_most_users; i++) \
		ids[i] = (task->users[i].flags & k_guest_number_mask) ? 0 : task->users[i].id;

// Lets the network set `wanted_event`, if there is one, when a notice comes for a player who has a list of messages; and forgets that again.
#define ADD_MESSAGE_EVENTS(client, wanted_event) \
	if (wanted_event != 0) \
		for (i = 0; i < k_most_users; i++) \
			if ((client)->players[i].messages != 0) \
				(client)->players[i].messages->event_number = (client)->network_add_notice_event(i, wanted_event);
#define FORGET_MESSAGE_EVENTS(client) \
	for (i = 0; i < k_most_users; i++) \
		if ((client)->players[i].messages != 0) \
			(client)->players[i].messages->event_number = 0;

// Takes the answer of the home router as soon as it is there, and tells the network which port it passes on to us. `port` is only used in here.
__forceinline void take_router_port(c_client *client, s_logon_task *task, dword &port)
{
	if (task->router_task != 0 && client->router_run(task->router_task))
	{
		HRESULT result = client->router_get_port(task->router_task, (word *)&port);
		client->router_close(task->router_task);
		task->router_task = 0;
		client->memory_free(task->router_task_memory, k_router_task_tag);
		task->router_task_memory = 0;
		if (result == k_online_done || result == k_router_error_not_found)
			network_set_forwarded_port(port);
	}
}

// Goes on with the file that has the times of the last logons. Once it is open, all users of this logon that are not guests get the time of now
// in it, and it is saved. After an error the file is closed; the logon goes on without it. `record` and `result` are only used in here.
__forceinline void save_logon_times(c_client *client, s_logon_task *task, dword &i, s_account_record &record, HRESULT &result)
{
	if (client->account_file_state != k_cache_none)
	{
		result = 0;
		if (client->account_file_state == k_cache_opening || client->account_file_state == k_cache_saving)
		{
			result = client->task_continue(client->account_file_task);
			if (result == k_online_done)
			{
				if (client->account_file_state == k_cache_opening)
					client->account_file_state = k_cache_open;
				else if (client->account_file_state == k_cache_saving)
					client->account_file_state = k_cache_saved;
			}
		}
		if (!task->accounts_saved && (client->account_file_state == k_cache_open || client->account_file_state == k_cache_saved))
		{
			memset(&record, 0, sizeof(record));
			GetSystemTimeAsFileTime(&record.last_used);
			for (i = 0; i < k_most_users; i++)
			{
				if (task->users[i].id != 0 && !(task->users[i].flags & k_guest_number_mask))
				{
					record.id = task->users[i].id;
					result = client->cache_store(client->account_file, client->account_file_task, &record, 0, k_save_later);
					if (SUCCEEDED(result))
					{
						do                          // RUN_TO_END, which only a function of the client can use
							result = client->task_continue(client->account_file_task);
						while (result == 0);
					}
				}
			}
			result = client->cache_save(client->account_file, client->account_file_task);
			if (SUCCEEDED(result))
				client->account_file_state = k_cache_saving;
			task->accounts_saved = 1;
		}
		if (FAILED(result))
			client->account_file_close();
	}
}

// Hands what a new ticket says to the services of the logon task. Those without a result yet are put into task->wanted, for the next ticket. A ticket
// for more than k_short_list_count services has two lists, for the short and for the long numbers, in which 0 is a free place.
__forceinline void take_service_results(s_logon_task *task, dword &i)
{
	long k;

	if (task->services_ticket->count <= k_short_list_count)
	{
		for (i = 0; i < task->services_ticket->count; i++)
		{
			TAKE_RESULT(task->services_ticket, task->services_ticket->ids[i], task->services_ticket->results[i],
				task->services_ticket->ports[i]);
		}
	}
	else
	{
		s_services_ticket *ticket = task->services_ticket;
		for (i = 0; i < k_short_list_count; i++)
		{
			if (ticket->short_ids[i] != 0)
			{
				TAKE_RESULT(ticket, ticket->short_ids[i], ticket->results[i], ticket->short_ports[i]);
			}
		}
		for (i = 0; i < k_long_list_count; i++)
		{
			if (ticket->long_ids[i] != 0)
			{
				TAKE_RESULT(ticket, ticket->long_ids[i], ticket->long_results[i], ticket->long_ports[i]);
			}
		}
	}
}

// Puts key, place and size of a new ticket into the session that goes with it, and the numbers for the exchange of keys. A change of the users keeps
// the numbers of the client's ticket in the same place, if there is one; else they are new. Returns false if they cannot be calculated.
__forceinline bool set_session_numbers(c_client *client, s_logon_task *task, s_service_session *session, dword &i)
{
	memcpy(session->key, task->services_ticket->key, sizeof(session->key));
	session->ticket_index = task->ticket_count;
	session->ticket_size = task->services_ticket->ticket_size + k_ticket_extra_size;
	if (task == client->change)
	{
		for (i = 0; i < k_service_places; i++)
		{
			if (client->services[i].ticket != 0 && client->services[i].ticket->session.ticket_index == session->ticket_index)
			{
				memcpy(session->private_number, client->services[i].ticket->session.private_number, sizeof(session->private_number));
				memcpy(session->public_number, client->services[i].ticket->session.public_number, sizeof(session->public_number));
				break;
			}
		}
	}
	if (task == client->logon || i == k_service_places)
	{
		XNetRandom(session->private_number, sizeof(session->private_number));
		if (!XcModExp_36d206(session->public_number, g_exchange_base, session->private_number, g_exchange_prime, k_exchange_count))
			return false;
	}
	return true;
}

// Gives the session of a new ticket a byte for each user: some flags, that the user is there, and the place in the ticket. The byte of a user who is not
// in the ticket stays 0.
__forceinline void set_session_users(s_logon_task *task, s_service_session *session, dword &i, dword &j)
{
	union { byte bytes[4]; dword value; } marks;
	marks.value = 0;
	for (i = 0; i < k_most_users; i++)
	{
		if (task->users[i].id != 0)
		{
			for (j = 0; j < k_most_users; j++)
			{
				if (task->users[i].id == task->services_ticket->user_ids[j])
				{
					marks.bytes[i] = (byte)((task->users[i].flags & k_session_user_flags) | (j << k_session_place_shift) | k_session_user_here);
					break;
				}
			}
		}
	}
	session->user_bits = marks.value;
}

// Gives each user the result and the flags that came with the first ticket.
__forceinline void take_user_results(c_client *client, s_logon_task *task, dword &i, dword &j)
{
	for (i = 0; i < k_most_users; i++)
	{
		for (j = 0; j < k_most_users; j++)
		{
			if (task->users[i].id == task->tickets[0]->user_ids[j])
			{
				task->users[i].flags |= task->tickets[0]->user_flags[j];
				task->users[i].result = task->tickets[0]->user_results[j];
				if (task == client->change)
					task->user_results[i] = task->users[i].result;
				if (FAILED(task->users[i].result))
					client->user_marks[i] |= k_user_refused;
				break;
			}
		}
	}
}

// The console keeps its country if any user shares it. Otherwise it takes the last user's country, if that is not 0, and saves it.
__forceinline void take_country(c_client *client, const s_logon_task *task, dword &i)
{
	long fits = 0;
	byte other_country = 0;
	for (i = 0; i < k_most_users; i++)
	{
		if (task->users[i].id != 0)
		{
			byte user_country = (byte)task->users[i].country;
			if (client->country == user_country)
				fits = 1;
			else
				other_country = user_country;
		}
	}
	if (!fits && other_country != 0)
	{
		client->country = other_country;
		client->machine_account_save();
	}
}

// For a change of the users: false if a service that could be used before is refused to the new users.
__forceinline bool services_fit(c_client *client, const s_logon_task *task, dword &i)
{
	for (i = 0; i < k_service_places; i++)
		if (SUCCEEDED(client->services[i].result) && FAILED(task->services[i].result))
			return false;
	return true;
}

// For a change of the users: the services keep their addresses, and get the new tickets while the network holds still.
__forceinline void give_new_tickets(c_client *client, const s_logon_task *task, dword &i)
{
	client->network_hold(1);
	for (i = 0; i < k_service_places; i++)
		if (client->services[i].result == 0)
			client->services[i].ticket = task->services[i].ticket;
	client->network_hold(0);
}

// Asks the network for an address of its own for each service that can be used; it stands for the secure connection to that one from now on.
// Returns false if the network has none.
__forceinline bool get_service_addresses(c_client *client, dword &i)
{
	for (i = 0; i < k_service_places; i++)
	{
		dword id, remote;
		if ((id = client->services[i].id) != 0 && (remote = client->services[i].address) != 0 && client->services[i].result == 0)
		{
			dword address;
			if (network_address_for_server(remote, id, &address) != 0)
				return false;
			client->services[i].address = address;
		}
	}
	return true;
}

// Tells the network who is logged on, and to which server it shall stay connected: that of the presence, or if the logon does not have it that of
// the signatures. Without either the next state follows at once, else it waits for the connection. `info` is only used in here.
__forceinline void connect_logon(c_client *client, s_logon_task *task, s_service_info &info, dword &i, long &again)
{
	LIST_NETWORK_IDS(ids)
	dword address = SUCCEEDED(client->service_get_info(k_service_presence, &info)) ? info.address : 0;
	if (address == 0)
		address = SUCCEEDED(client->service_get_info(k_service_signatures, &info)) ? info.address : 0;
	client->network_log_on(address, ids, task->event);
	if (address == 0)
	{
		// no server to be connected to all the time
		task->state = k_logon_ask_key;
		again = 1;
	}
	else
	{
		ADD_MESSAGE_EVENTS(client, task->event)
		task->connection_state = k_logon_step_running;
		task->state = k_logon_connection;
	}
}

// Lets a logon whose connection has failed begin once more with new tickets of the services: perhaps a saved one was no good.
__forceinline void connect_again(c_client *client, s_logon_task *task, dword &i, long &again)
{
	task->reconnected = 1;
	client->network_log_off();
	FORGET_MESSAGE_EVENTS(client)
	task->saved_services = 0;
	task->state = k_logon_start_services;
	again = 1;
}

// The secure connection is there: next comes the presence server, or without that service the signing key.
__forceinline void connection_is_on(c_client *client, s_logon_task *task, s_service_info &info, long &again)
{
	task->connection_state = k_logon_step_done;
	if (SUCCEEDED(client->service_get_info(k_service_presence, &info)))
	{
		task->presence_state = k_logon_step_running;
		task->state = k_logon_presence;
	}
	else
		task->state = k_logon_ask_key;
	again = 1;
}

// The presence server has answered k_presence_error_2005: ends the connection and throws the saved tickets of the services away.
__forceinline void presence_wants_new_tickets(c_client *client, s_logon_task *task, dword &i)
{
	client->network_log_off();
	client->services_file_delete();
	if (task == client->logon)
	{
		FORGET_MESSAGE_EVENTS(client)
		task->presence_state = k_logon_step_failed;
		task->error = k_presence_error_2005;
		task->status = k_online_connection_lost;
	}
	else
	{
		for (i = 0; i < k_most_users; i++)
		{
			task->user_results[i] = task->users[i].result;
			if (client->players[i].messages != 0)
				client->players[i].messages->event_number = 0;
		}
		task->presence_state = k_logon_step_failed;
		task->error = k_presence_error_2005;
		task->status = k_online_change_failed;
	}
}

// The same for any other error of the presence server. Only a change of the users ends the connection here; after a logon logon_free does.
__forceinline void presence_has_failed(c_client *client, s_logon_task *task, HRESULT result, dword &i)
{
	task->presence_state = k_logon_step_failed;
	task->error = result;
	if (task == client->change)
	{
		for (i = 0; i < k_most_users; i++)
			task->user_results[i] = task->users[i].result;
		task->status = k_online_change_failed;
		client->network_log_off();
		FORGET_MESSAGE_EVENTS(client)
	}
	else
		task->status = result == k_presence_error_2001 ? k_online_presence_refused : k_logon_presence_failed;
}

// Notes the end of a connection, or that the server has closed it because of k_close_reason_2: then the saved tickets of the services go.
__forceinline void connection_is_lost(c_client *client, s_logon_task *task, dword reason)
{
	if (reason == k_close_reason_2 && task == client->logon)
	{
		client->services_file_delete();
		task->status = k_online_closed_by_server;
	}
	else
		task->status = k_online_connection_lost;
}

// Asks the service for signatures for the signing key, if the logon has that service; a change of the users does not ask. Without the key the logon goes
// on. `size` is the room for the answer, and later its size (take_signing_key).
__forceinline void ask_for_key(c_client *client, s_logon_task *task, dword &size, long &again)
{
	task->key_request = 0;
	long k = find_service(task->services, k_service_signatures);
	if (task != client->change && k != -1)
	{
		size = k_key_answer_room;
		if (FAILED(client->web_request_send(k_service_signatures, k_key_method, "/xsig/GetSigningKey.ashx", 0, &size, 0, 0, (const byte *)&size,
			0, k_key_timeout, task->event, k_from_own_heap, &task->key_request)))
		{
			client->services[k].result = k_online_cannot_log_on;
			task->key_request = 0;
			again = 1;
		}
	}
	else
		again = 1;
}

// Takes the signing key out of the answer. `size` gets the size of the answer; see the remark at the call of wait_for_key.
__forceinline void take_signing_key(c_client *client, s_logon_task *task, dword &size)
{
	byte *data;
	client->web_request_get_results(task->key_request, &data, &size, 0, 0, 0, 0);
	memcpy(&client->signing_key, data, sizeof(client->signing_key));
	client->signing_key_known = 1;
}

// Waits for the signing key, if it was asked for; how that ends becomes the result of the service for signatures. Then the next state follows.
__forceinline void wait_for_key(c_client *client, s_logon_task *task, HRESULT &result, dword &i, long &again)
{
	if (task->key_request != 0)
	{
		result = client->task_continue(task->key_request);
		if (result == 0)
			return;
		if (result == k_online_done)
		{
			take_signing_key(client, task, i);
			result = 0;
		}
		else
			result = k_online_cannot_log_on;
		client->services[find_service(task->services, k_service_signatures)].result = result;
		client->task_close(task->key_request);
		task->key_request = 0;
		again = 1;
	}
	else
	{
		task->state = k_logon_probe;
		again = 1;
	}
}

union u_address { byte bytes[4]; dword value; };        // of the internet, as bytes and as a number

// Finds the address of the probe, a server that helps to test the home router; it stays 0 if the logon does not have it or it is refused. `close` becomes 1
// if the probe's ticket is for no other service, and `another` becomes 1 if another place in the list has no error.
__forceinline void find_probe(c_client *client, u_address &address, dword &close, dword &another)
{
	another = 0;
	for (long k = 0; k < k_service_places; k++)
	{
		if (client->services[k].id == k_service_probe)
		{
			if (FAILED(client->services[k].result))
				break;
			address.value = client->services[k].address;
			close = client->services[k].ticket->count == 1;
		}
		else if (SUCCEEDED(client->services[k].result))
			another = 1;
	}
}

// Finds out the kind of the home router, if the logon has the probe and one more service, and completes the logon or the change of the users. The
// channel to the probe is closed after the test if its ticket is for no other service. `another` is only used in here.
__forceinline void complete_logon(c_client *client, s_logon_task *task, dword &another)
{
	u_address address = { { 0 } };
	dword close = 0;
	find_probe(client, address, close, another);
	if (address.value != 0 && another && client->network_test_router(address.value, close) == k_router_unknown)
	{
		// not known yet: look again at once
		SetEvent(task->event);
		return;
	}
	if (task == client->logon)
		task->status = k_online_logged_on;
	else
	{
		SetEvent(client->logon->event);
		task->status = k_online_users_changed;
	}
	// from now on the title sees these users
	memcpy(client->users, task->users, sizeof(client->users));
	client->online_users = client->users;
	task->state = k_logon_over;
}

// Hands an error, or the end of the logon, on to the caller, at each call from then on, and frees what is not needed anymore.
__forceinline void finish_logon_step(c_client *client, s_logon_task *task)
{
	if (task->status != 0)
	{
		// after an error, and at each call once the logon is complete
		task->result = task->status;
		if ((task->status & k_logon_details_mask) == k_logon_details)
			task->result = k_online_cannot_log_on;
		task->state = k_logon_over;
		if (task->presence_task != 0)
		{
			client->task_close(task->presence_task);
			task->presence_task = 0;
		}
		if (task->socket != INVALID_SOCKET)
		{
			closesocket(task->socket);
			task->socket = INVALID_SOCKET;
		}
		if (FAILED(task->status) && task == client->change && client->online_users == client->kept_users)
			client->online_users = client->users;
	}
}

// ----

// Takes what the ticket of the services says: the results of the services, and the session with its users. Then puts it to the others that are done.
// False if the numbers of the session cannot be calculated.
__forceinline bool take_services_ticket(c_client *client, s_logon_task *task, dword &i, dword &j)
{
	take_service_results(task, i);

	// the session that goes with the ticket
	s_service_session *session = &task->services_ticket->session;
	if (!set_session_numbers(client, task, session, i))
		return false;
	set_session_users(task, session, i, j);
	// the ticket is done; the next one is for the services that are left
	task->tickets[task->ticket_count] = task->services_ticket;
	task->services_ticket = 0;
	task->ticket_count++;
	return true;
}

// Goes back to the first step after the address: account and tickets are asked for, and nothing that was saved is used.
__forceinline void begin_with_new_account(s_logon_task *task, long &again)
{
	task->saved_machine = 0;
	task->saved_ticket = 0;
	task->saved_services = 0;
	task->state = k_logon_start_account;
	again = 1;
}

// Goes back to `state`, an earlier step: from there on no ticket that was saved is used.
__forceinline void ask_for_new_tickets(s_logon_task *task, dword state, long &again)
{
	task->saved_ticket = 0;
	task->saved_services = 0;
	task->state = state;
	again = 1;
}

// Has messages_step read each player's list of messages again, if the presence server has answered so.
__forceinline void mark_message_lists(c_client *client, s_service_info &info, dword &i)
{
	if (client->service_get_info(k_service_presence, &info) == k_service_error_1101)
		for (i = 0; i < k_most_users; i++)
			if (client->players[i].messages != 0)
				client->players[i].flags |= k_player_read_messages;
}

// Wakes a change of the users that waits until the logon has its connection.
__forceinline void wake_change(c_client *client, s_logon_task *task)
{
	if (task->change_waits == 1)
	{
		task->change_waits = 0;
		if (client->change != 0 && client->change->event != task->event)
			SetEvent(client->change->event);
	}
}

// Starts the search for the home router and its port, if the settings want one. It goes on beside the logon; k_logon_take_services waits for it.
// False if it cannot begin.
__forceinline bool start_router_task(c_client *client, s_logon_task *task)
{
	s_network_state status;
	network_get_state(&status);
	if (status.port_is_wanted != 0)
	{
		if (FAILED(client->router_start(status.routers[0], status.port, task->event, task->router_task_memory)))
			return false;
		task->router_task = task->router_task_memory;
	}
	return true;
}

// For a change of the users: the client keeps its services and gets the new tickets for them, and the network the new users. False if the network
// does not take them.
__forceinline bool change_users(c_client *client, s_logon_task *task, dword &i)
{
	give_new_tickets(client, task, i);
	TAKE_TICKETS(client, task);
	LIST_NETWORK_IDS(ids)
	for (i = 0; i < k_most_users; i++)
		client->feedback_forget_sent(i);
	if (!client->network_change_users(ids))
		return false;
	task->result = k_online_users_changing;
	ADD_MESSAGE_EVENTS(client, client->logon->event)
	client->events.events_change_players(client->kept_users, task->users);
	task->connection_state = k_logon_step_running;
	task->state = k_logon_connection;
	client->logon->change_waits = 1;
	return true;
}

// Lets a logon, or a change of its users, do its next step; afterward the logon watches the connection.
//
// In front is the work that goes on beside the states: for the logon itself the files with tickets and the search for the home router,
// for both the file with the times of the last logons. The states k_logon_.. come in this order: address, account of the console, ticket for
// users and console, tickets of the services, secure connection, presence, signing key, kind of router. Several can pass in one call
// (`again`). What an earlier logon has saved is tried first: with a saved account the tickets of the services come next, since the ticket for
// users and console is only needed to ask for new ones. If something saved is missing or refused, the state goes back to an earlier step
// with saved_machine, saved_ticket or saved_services cleared, and the servers are asked. Once the address is known 90 seconds are left for all.
//
// Returns 0 while the logon runs, then k_online_logged_on at each call until the connection is lost: then, or if the logon fails, the error.
// A change of the users gives k_online_users_changing once the network has taken the new ones, and at last k_online_users_changed or an
// error. Of the errors in the group k_logon_details the caller sees only k_online_cannot_log_on; task->status keeps them.
// @retail 0x3a3a80
HRESULT c_client::logon_continue(s_logon_task *task)
{
	HRESULT result;
	dword i, j;
	dword value;              // take_router_port and complete_logon have names for it; between them it says whether a ticket is a saved one,
	                          // which is not needed: docs/STEERED.md
	dword reason;             // why the connection has ended
	s_service_info info;
	s_account_record record;

	if (logon == task)
	{
		// the files with the tickets of the services, and with those for users and console
		CONTINUE_FILE(services_file, services_file_task, services_file_state, services_file_dirty, services_file_close);
		CONTINUE_FILE(ticket_file, ticket_file_task, ticket_file_state, ticket_file_dirty, ticket_file_close);

		take_router_port(this, task, value);
	}

	save_logon_times(this, task, i, record, result);

	// then the states, unless the time has run out
	if (task->state > k_logon_address && task->state < k_logon_over && GetTickCount() >= task->deadline)
		task->status = k_logon_timeout;
	else
	{
		long again;
		do
		{
			again = 0;
			switch (task->state)
			{
			case k_logon_address:
			{
				// waits until the console has an address. One without a router or a name server ends the logon; else the 90 seconds begin
				s_console_address address;
				dword flags = XNetGetTitleXnAddr(&address);
				if (flags == 0)
				{
					network_set_timer(&task->timer, task->event, k_address_pause);
					break;
				}
				if ((flags & (k_address_has_router | k_address_has_name_server)) != (k_address_has_router | k_address_has_name_server)
					|| (flags & k_address_failed))
				{
					task->no_network = 1;
					task->error = flags;
					task->status = k_logon_no_address;
					goto done;
				}
				if (logon == task)
				{
					if (!start_router_task(this, task))
					{
						task->status = k_router_error_no_network;
						memory_free(task->router_task_memory, k_router_task_tag);
						task->router_task_memory = 0;
						goto done;
					}
				}
				task->deadline = GetTickCount() + k_logon_time;
				network_set_timer(&task->timer, task->event, k_logon_time);
				task->state = k_logon_start_account;
				again = 1;
				break;
			}
			case k_logon_start_account:
				// the account of the console, a saved one if that may be used
				if (FAILED(console_account_start(task->saved_machine, task->event, &task->machine_task)))
					END_WITH(k_logon_account_failed)
				task->state = k_logon_account;
				// falls through to the next case
			case k_logon_account:
				// waits for it
				result = console_account_continue(task->machine_task);
				if (result == k_online_done)
				{
					CLOSE_TASK(machine_task)
					if (task->saved_machine)
						task->state = k_logon_start_services;
					else
					{
						// the account is new: no saved ticket fits it
						task->saved_ticket = 0;
						task->saved_services = 0;
						task->state = k_logon_start_ticket;
					}
					again = 1;
				}
				else if (FAILED(result))
					END_WITH(result)
				break;
			case k_logon_start_ticket:
				// the ticket for users and console, with that account
				result = console_ticket_start(&machine, task->saved_ticket, task->event, &task->console_task);
				if (FAILED(result))
					END_WITH(result)
				task->state = k_logon_ticket;
				// falls through to the next case
			case k_logon_ticket:
				// waits for it. If it fails because of something saved, the logon goes back and asks the servers
				result = console_ticket_continue(task->console_task);
				if (result == k_online_done)
				{
					if (task->console_ticket != 0)
						heap_free(task->console_ticket);
					console_ticket_get_result(task->console_task, &task->console_ticket, &value);    // whether it is a saved one is not needed
					CLOSE_TASK(console_task)
					task->saved_services = 0;
					task->state = k_logon_start_services;
					again = 1;
				}
				else if (FAILED(result))
				{
					if (result == k_logon_console_failed)
					{
						CLOSE_TASK(console_task)
						if (task->saved_machine)
						{
							// perhaps the saved account is of no use anymore: once more with a new one
							begin_with_new_account(task, again);
						}
						else
							END_WITH(k_logon_ticket_failed)
					}
					else if (result == k_logon_not_saved)
					{
						// now from the server
						CLOSE_TASK(console_task)
						ask_for_new_tickets(task, k_logon_start_account, again);
					}
					else
						END_WITH(result)
				}
				break;
			case k_logon_start_services:
				// a ticket for all services that the logon wants. To ask for a new one, the ticket for users and console is needed
				if (!task->saved_services && task->console_ticket == 0)
				{
					task->state = k_logon_start_ticket;
					again = 1;
					break;
				}
				task->wanted_count = 0;
				for (i = 0; i < k_service_places; i++)
					if (task->services[i].id != 0)
						task->wanted[task->wanted_count++] = task->services[i].id;
				START_SERVICES_TICKET()
				task->state = k_logon_services;
				// falls through to the next case
			case k_logon_services:
				// waits for it, and asks for another one as long as services are left without a result
				result = services_ticket_continue(task->services_task);
				if (result == k_online_done)
				{
					services_ticket_get_result(task->services_task, &task->services_ticket, &value);
					CLOSE_TASK(services_task)
					task->wanted_count = 0;
					if (!take_services_ticket(this, task, i, j))
						END_WITH(k_online_unexpected)
					if (task->wanted_count > 0)
					{
						START_SERVICES_TICKET()
					}
					else
						task->state = k_logon_take_services;
					again = 1;
					break;
				}
				else if (FAILED(result))
				{
					// four kinds of errors: the console needs a new account, no good ticket was saved, the ticket for users and console is
					// not taken, and all others, which end the logon
					if (result == k_logon_account_outdated)
					{
						CLOSE_TASK(services_task)
						if (task->saved_ticket || task->saved_machine)
						{
							// once more with a new account
							logon_drop_tickets(task);
							begin_with_new_account(task, again);
							break;
						}
						else
						{
							task->refused_console = 1;
							task->status = k_logon_account_outdated;
							goto done;
						}
					}
					else if (result == k_logon_not_saved)
					{
						CLOSE_TASK(services_task)
						logon_drop_tickets(task);
						task->saved_services = 0;
						task->state = k_logon_start_ticket;
						again = 1;
						break;
					}
					else if (result == k_logon_ticket_refused)
					{
						CLOSE_TASK(services_task)
						if (task->saved_ticket)
						{
							// once more with a new ticket for users and console
							logon_drop_tickets(task);
							ask_for_new_tickets(task, k_logon_start_ticket, again);
							break;
						}
						else
							END_WITH(k_logon_services_failed)
					}
					else
						END_WITH(result)
				}
				goto done;
			case k_logon_take_services:
			{
				// All tickets are there. What they say about the users is noted; then a logon and a change of the users go different ways.
				// Both tell the network who the users are now
				if (task->router_task != 0)
					break;                 // the home router first
				take_user_results(this, task, i, j);
				take_country(this, task, i);
				dword limits = task->tickets[0]->send_limits;
				network_set_send_rate(limits & k_send_rate_bits, limits & k_send_wait_bits);
				if (task == change)
				{
					// the client keeps its services, and gets the new tickets for them
					if (!services_fit(this, task, i))
						END_WITH(k_online_change_failed)
					if (!change_users(this, task, i))
						END_WITH(k_online_change_failed)
				}
				else
				{
					// the client takes over services and tickets
					memcpy(services, task->services, sizeof(services));
					TAKE_TICKETS(this, task);
					if (!get_service_addresses(this, i))
						END_WITH(k_logon_connection_failed)
					connect_logon(this, task, info, i, again);
				}
				// This presence result marks each player's message list for messages_step to read again.
				mark_message_lists(this, info, i);
				break;
			}
			case k_logon_connection:
			{
				// waits until the network has the secure connection. If it is lost before that a logon has one more try, a change of users none
				dword connection = network_poll_logon(0, 0);
				if (connection == k_connection_lost)
				{
					task->connection_state = k_logon_step_failed;
					if (!task->reconnected)
					{
						connect_again(this, task, i, again);
						break;
					}
					else
					{
						task->status = task == logon ? k_logon_connection_failed : k_online_change_failed;
						goto done;
					}
				}
				else if (connection == k_connection_on)
				{
					connection_is_on(this, task, info, again);
					break;
				}
				goto done;
			}
			case k_logon_presence:
			{
				// waits until the presence server knows the users and the lists of friends have come, as long as there is a connection
				reason = 0;
				switch (network_poll_logon(0, &reason))
				{
				default:
					// there is a connection
					if (task->presence_task == 0)
						break;
					result = task_continue(task->presence_task);
					if (result == 0)
						break;
					CLOSE_TASK(presence_task)
					if (SUCCEEDED(result))
					{
						task->presence_state = k_logon_step_done;
						task->state = k_logon_ask_key;
						again = 1;
					}
					else if (result == k_presence_error_2005)
					{
						presence_wants_new_tickets(this, task, i);
						goto done;
					}
					else
					{
						presence_has_failed(this, task, result, i);
						goto done;
					}
					break;
				case k_connection_lost:
					connection_is_lost(this, task, reason);
					goto done;
				}
				break;
			}
			case k_logon_ask_key:
				ask_for_key(this, task, i, again);
				task->state = k_logon_key;          // also without a request: that state goes on to the next one
				break;
			case k_logon_key:
				// As in the original nothing looks at the size of the answer, which is in i: from one that is too short comes a signing key whose
				// rest is what the memory has held before, and signing_key_known is set all the same.
				wait_for_key(this, task, result, i, again);
				break;
			case k_logon_probe:
				// The probe needs one more service. As in the original a free place in the list counts as such a service, because its result,
				// k_service_pending, is no error: a logon with the probe alone is tested, too, and its router counts as k_router_many_ports, for
				// lack of another server to compare with.
				complete_logon(this, task, value);
				break;
			case k_logon_over:
				// watches the connection of a complete logon, and lets the messages do their next step unless a change is at work
				if (task == logon && SUCCEEDED(task->status))
				{
					reason = 0;
					switch (network_poll_logon(0, &reason))
					{
					case k_connection_lost:
						connection_is_lost(this, task, reason);
						goto done;
					case k_connection_on:
						wake_change(this, task);
						if (change == 0 || change->state == k_logon_over)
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
	finish_logon_step(this, task);
	return task->result;
}
