// Online library: the steps of a logon. The console asks for its own account, then for a ticket for each user and
// for the console, then for tickets of the services. Tickets of the last logon are kept ciphered on the hard disk.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	__declspec(dllimport) extern struct { dword flags; dword revision; } XboxHardwareInfo;
}

// Results of the public functions and of the tasks: 0 = goes on
#define STATUS_LOGON_FAILURE           0xc000006d  // the answer is not to be trusted: wait for another one
#define STATUS_INSUFFICIENT_RESOURCES  0xc000009a
#define ONLINE_DONE                    0x1500f0    // the task has ended well
#define ONLINE_NO_MEMORY               0x80150008
#define ONLINE_NOT_WRITTEN             0x8015000b  // the account of the console could not be written to the disk
#define LOGON_CONSOLE_REFUSED          0x80151905  // unknown to the servers, or without an identity
#define LOGON_ACCOUNT_FAILED           0x80151906  // the account of the console
#define LOGON_ACCOUNT_TIMEOUT          0x80151907
#define LOGON_TICKET_FAILED            0x80151908  // the ticket for users and console
#define LOGON_SERVICES_FAILED          0x8015190a  // the tickets of the services
#define LOGON_SERVICES_TIMEOUT         0x8015190b
#define LOGON_CONSOLE_FAILED           0x80151914  // the last request, the one for the console itself
#define LOGON_TICKET_REFUSED           0x80151915  // the ticket is revoked, expired or damaged
#define LOGON_NOT_SAVED                0x80151916  // only the saved ticket was wanted, and there is none
// Error codes in the answers of the ticket servers (Kerberos, RFC 1510)
#define KDC_ERR_C_PRINCIPAL_UNKNOWN    6
#define KDC_ERR_CLIENT_REVOKED         0x12
#define KDC_ERR_TGT_REVOKED            0x14
#define KDC_ERR_PREAUTH_FAILED         0x18
#define KDC_ERR_PREAUTH_REQUIRED       0x19
#define KRB_AP_ERR_BAD_INTEGRITY       0x1f
#define KRB_AP_ERR_TKT_EXPIRED         0x20
#define KRB_AP_ERR_SKEW                0x25        // our clock is wrong; the answer has set it
// Sockets
#define AF_INET                        2
#define PORT_KERBEROS                  0x5800      // 88 in network order
// How far a step of the logon is (the two-bit fields of s_logon_task)
#define STEP_RUNNING                   1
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
// Whether a saved ticket was used
#define SAVED_NOT_WANTED               0
#define SAVED_SEARCHED                 1
#define SAVED_USED                     2
#define SAVED_MISSING                  3
// States of the tasks that get tickets
#define TICKET_SEARCH_FILE             2           // looks for a saved ticket
#define TICKET_READ_FILE               3           // it is being read
#define TICKET_NOT_SAVED               4
#define TICKET_ASK                     5
#define TICKET_LOOKUP                  6           // waits for the address of the server
#define TICKET_REQUESTS                7           // one request after the other: each user, then the console
#define TICKET_ANSWER                  8           // waits for the answer, repeats the request
#define TICKET_PAUSE                   0x12        // two seconds after a new account
#define TICKET_DONE                    99
// States of the cache files
#define FILE_OPENING                   1
#define FILE_OPEN                      2
#define FILE_STORING                   3           // a record is being stored
#define FILE_STORED                    4
#define FILE_SAVED                     6

#pragma pack(push, 4)

typedef HRESULT (c_client::*ticket_callback)(s_ticket_task *);
typedef HRESULT (c_client::*machine_callback)(s_machine_task *);
typedef HRESULT (c_client::*console_callback)(s_console_task *);
typedef HRESULT (c_client::*services_callback)(s_services_task *);

extern dword g_online_ticket_tries, g_online_account_tries;
extern dword g_online_ticket_timeouts[], g_online_account_timeouts[];
extern const byte g_online_console_key_secret[16], g_online_test_console_key[16], g_online_empty_disk_key[16];

__forceinline long send_to(long socket, s_buffer *buffers, long count, dword *sent, long flags, const s_socket_address *address, long address_size, s_overlapped *overlapped, long done)
{
	return function_3cd263(socket, buffers, count, sent, flags, address, address_size, overlapped, done);
}

// @retail 0x3a1a49
void c_client::ticket_request_free(s_ticket_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != -1)
		function_3cd206(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->account != 0)
			heap_free(task->ticket->account);
		if (task->ticket->previous != 0)
			heap_free(task->ticket->previous);
		heap_free(task->ticket);
	}
	function_3cf990(&task->timer, 0, -1);
	heap_free(task);
}

// Asks for the ticket of a user or of the console, on top of the ticket that the users before him have.
// @retail 0x3a1ad1
HRESULT c_client::ticket_request_start(long for_console, s_ticket *previous, const void *user, void *event, s_ticket_task **out)
{
	HRESULT result;
	s_ticket_task *task = (s_ticket_task *)heap_allocate_cleared(sizeof(s_ticket_task), 0x2015);
	if (task == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->run = &c_client::ticket_request_continue;
	task->cleanup = &c_client::ticket_request_free;
	task->event = event;
	task->user = user;
	task->for_console = for_console;
	task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), 0x2014);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task->ticket->machine_id = machine.id;
	task->ticket->previous = previous;
	result = server_lookup_start(1, event, &task->lookup);
	current->ticket_lookup = STEP_RUNNING;
	task->state = TICKET_LOOKUP;
	ticket_request_continue(task);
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

// Asks for the account with the console's serial number and its own key.
// @retail 0x3a1bcb
HRESULT c_client::console_account_send(s_machine_task *task)
{
	HRESULT result;
	byte data[0x5c0];
	dword size = sizeof(data);
	struct { dword unknown_0; char serial[20]; byte key[24]; } identity;
	byte digest[20];
	s_user user;
	long no_identity = 0;         // no serial number, or no key of its own

	if (FAILED(console_get_serial((byte *)identity.serial)))
		no_identity = 1;
	if (XboxHardwareInfo.flags & 2)
		no_identity = 1;
	dword type, type_size;
	if (!no_identity)
	{
		if (memcmp(XboxHDKey, g_online_empty_disk_key, 16) == 0 || function_2d6f9c(0x102, &type, identity.key, 16, &type_size) != 0)
			no_identity = 1;
		else
		{
			byte cipher[0x104];
			function_2d6f96(g_online_console_key_secret, 16, XboxHDKey, 16, 0, 0, digest);
			function_36d1ee(cipher, 20, digest);
			function_36d1e8(cipher, 16, identity.key);
		}
	}
	if (no_identity)
	{
		// only an executable whose certificate names a domain (not the public one) may go on: with a number made of the address of the network card and a fixed key
		if ((*(s_certificate **)0x10118)->domain != 0)
		{
			s_network_address address;
			function_3cd17d(&address);
			function_2d6f96(this->serial, 12, address.ethernet, 6, 0, 0, digest);
			for (dword i = 0; i < 12; i++)
				identity.serial[i] = digest[i] % 10 + '0';
			identity.serial[9] = '9';
			identity.serial[8] = '9';
			memcpy(identity.key, g_online_test_console_key, 16);
		}
		else
		{
			current->unknown_console = 1;
			result = LOGON_CONSOLE_REFUSED;
			goto done;
		}
	}

	memset(&user, 0, sizeof(user));
	memcpy(user.name, identity.serial, 12);
	memcpy(user.key, identity.key, 16);
	memcpy(user.realm, "MACS.XBOX.COM", 14);
	if (task->ticket == 0)
	{
		task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), 0x2014);
		if (task->ticket == 0)
		{
			current->no_memory = 1;
			result = ONLINE_NO_MEMORY;
			goto done;
		}
	}
	result = ticket_encode_request(0, (const s_account *)&user, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	s_socket_address address;
	address.family = AF_INET;
	address.address = task->addresses->list[task->attempt % task->addresses->count];
	address.port = PORT_KERBEROS;
	s_buffer buffer;
	buffer.size = size;
	buffer.data = data;
	task->send.event = task->event;
	if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == -1)
	{
		current->machine_state = REQUEST_NOT_SENT;
		current->error = function_3cd718();
		result = LOGON_ACCOUNT_FAILED;
		goto done;
	}
	current->machine_state = REQUEST_SENT;
	task->deadline = function_3314b0() + g_online_account_timeouts[task->attempt];
	function_3cf990(&task->timer, task->event, g_online_account_timeouts[task->attempt]);
done:
	return result;
}

// Waits for the account, keeps it on the hard disk, then pauses for two seconds.
// @retail 0x3a1e60
HRESULT c_client::console_account_continue(s_machine_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case TICKET_LOOKUP:
		result = server_lookup_continue(&task->lookup);
		if (result == ONLINE_DONE)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->machine_lookup = STEP_DONE;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			socket_transfer_init(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			result = console_account_send(task);
			if (FAILED(result))
			{
				task->result = result;
				goto done;
			}
			result = socket_transfer_start(&task->receive, 0);
			if (FAILED(result))
			{
				current->machine_state = REQUEST_NOT_SENT;
				current->error = result;
				task->result = LOGON_ACCOUNT_FAILED;
				goto done;
			}
			task->state = TICKET_ANSWER;
		}
		else if (FAILED(result))
		{
			current->machine_lookup = STEP_FAILED;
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
			if ((result & 0xffff) == KRB_AP_ERR_SKEW || (result & 0xffff) == KDC_ERR_PREAUTH_REQUIRED)
			{
				if (task->refused < 2)
				{
					task->refused++;
					result = console_account_send(task);
					if (FAILED(result))
					{
						task->result = result;
						goto done;
					}
					result = socket_transfer_start(&task->receive, 0);
					if (FAILED(result))
					{
						current->machine_state = REQUEST_NOT_SENT;
						current->error = result;
						task->result = LOGON_ACCOUNT_FAILED;
						goto done;
					}
				}
				else
				{
					current->machine_state = REQUEST_REFUSED;
					current->error = result;
					task->result = LOGON_ACCOUNT_FAILED;
					goto done;
				}
			}
			else if (result == STATUS_LOGON_FAILURE)
			{
				result = socket_transfer_start(&task->receive, 0);
				if (FAILED(result))
				{
					current->machine_state = REQUEST_NOT_SENT;
					current->error = result;
					task->result = LOGON_ACCOUNT_FAILED;
					goto done;
				}
			}
			else if (result == STATUS_INSUFFICIENT_RESOURCES)
			{
				current->machine_state = REQUEST_NO_MEMORY;
				task->result = ONLINE_NO_MEMORY;
				goto done;
			}
			else if (FAILED(result))
			{
				current->machine_state = REQUEST_REFUSED;
				current->error = result;
				if ((result & 0xffff) == KDC_ERR_PREAUTH_FAILED || (result & 0xffff) == KDC_ERR_C_PRINCIPAL_UNKNOWN || (result & 0xffff) == KDC_ERR_CLIENT_REVOKED)
				{
					current->refused_console = 1;
					task->result = LOGON_CONSOLE_REFUSED;
				}
				else
					task->result = LOGON_ACCOUNT_FAILED;
			}
			else if (task->ticket->account == 0)
			{
				current->machine_state = REQUEST_REFUSED;
				result = LOGON_ACCOUNT_FAILED;
				current->error = result;
				task->result = result;
				goto done;
			}
			else
			{
				machine.id = task->ticket->account->id;
				memcpy(machine.name, task->ticket->account->name, 16);
				memcpy(machine.domain, task->ticket->account->domain, 20);
				memcpy(machine.realm, task->ticket->account->realm, 24);
				memcpy(machine.key, task->ticket->account->key, 16);
				if (machine_account_save() == 0)
				{
					current->machine_state = REQUEST_REFUSED;
					result = ONLINE_NOT_WRITTEN;
					current->error = result;
					task->result = result;
					goto done;
				}
				current->machine_state = REQUEST_DONE;
				task->state = TICKET_PAUSE;
				task->deadline = function_3314b0() + 2000;
				function_3cf990(&task->timer, task->event, 2000);
			}
		}
		else if (FAILED(result))
		{
			current->machine_state = REQUEST_NOT_RECEIVED;
			current->error = result;
			task->result = LOGON_ACCOUNT_FAILED;
			goto done;
		}
		else if (function_3314b0() >= task->deadline)
		{
			task->attempt++;
			if (task->attempt >= g_online_account_tries)
			{
				current->machine_state = REQUEST_TIMED_OUT;
				task->result = LOGON_ACCOUNT_TIMEOUT;
			}
			else
			{
				result = console_account_send(task);
				if (FAILED(result))
					task->result = result;
			}
		}
		break;
	case TICKET_PAUSE:
		if (function_3314b0() >= task->deadline)
		{
			task->state = TICKET_DONE;
			task->result = ONLINE_DONE;
		}
		break;
	}
done:
	if (task->result != 0)
		task->state = TICKET_DONE;
	return task->result;
}

// @retail 0x3a224d
void c_client::console_account_free(s_machine_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != -1)
		function_3cd206(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->previous != 0)
			heap_free(task->ticket->previous);
		if (task->ticket->account != 0)
			heap_free(task->ticket->account);
		heap_free(task->ticket);
	}
	function_3cf990(&task->timer, 0, -1);
	heap_free(task);
}

// Gets the account of the console, or is done at once if a saved one may be used.
// @retail 0x3a22d5
HRESULT c_client::console_account_start(dword use_saved, void *event, s_machine_task **out)
{
	HRESULT result = 0;
	*out = 0;
	s_machine_task *task = (s_machine_task *)heap_allocate_cleared(sizeof(s_machine_task), 0x2016);
	if (task == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task_init(task);
	task->run = &c_client::console_account_continue;
	task->cleanup = &c_client::console_account_free;
	task->event = event;
	task->result = 0;
	if (use_saved)
	{
		current->machine_cache = SAVED_SEARCHED;
		if (machine.id != 0)
		{
			current->machine_cache = SAVED_USED;
			task->state = TICKET_DONE;
			task->result = ONLINE_DONE;
		}
		else
			current->machine_cache = SAVED_MISSING;
	}
	if (task->result == 0)
	{
		result = server_lookup_start(0, event, &task->lookup);
		current->machine_lookup = STEP_RUNNING;
		task->state = TICKET_LOOKUP;
		console_account_continue(task);
	}
	*out = task;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
			heap_free(task);
	}
	return result;
}

// If a saved ticket is enough, takes it from the file unless more than half of its life is over. Else asks for one user after
// the other and at last for the console, and saves the new ticket.
// @retail 0x3a23e4
HRESULT c_client::console_ticket_continue(s_console_task *task)
{
	HRESULT result;
	int64 now;
	long again;
	do
	{
		again = 0;
		switch (task->state)
		{
		case TICKET_SEARCH_FILE:
			if (ticket_file_state == FILE_OPENING)
				break;
			if (ticket_file_state != FILE_OPEN && ticket_file_state != FILE_STORED)
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
				break;
			}
			current->ticket_cache = SAVED_SEARCHED;
			task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), 0x2014);
			if (task->ticket == 0)
			{
				current->no_memory = 1;
				task->result = ONLINE_NO_MEMORY;
				goto done;
			}
			task->ticket->machine_id = task->machine.id;
			{
				for (dword i = 0; i < (dword)user_count; i++)
					task->ticket->user_ids[i] = user_list[i]->id;
			}
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = 0x4b8;
			task->query.data = task->ticket->client_name;
			task->query.key = task->ticket;
			if (SUCCEEDED(cache_find(ticket_file, &task->query)) && task->query.found)
			{
				function_3303f3(&now);
				if (task->ticket->end < now)
				{
					cache_remove(ticket_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(cache_read(ticket_file, ticket_file_task, &task->query)) ? 4 : 3;
					again = 1;
				}
				else if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					s_ticket *ticket = task->ticket;
					// a ticket whose life is more than half over is renewed
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->file_only)
						{
							task->state = TICKET_NOT_SAVED;
							again = 1;
						}
						else
						{
							task->ticket = 0;
							task->old_ticket = ticket;
							current->ticket_cache = SAVED_NOT_WANTED;
							task->state = TICKET_ASK;
							again = 1;
						}
					}
					else if (task->file_only)
					{
						current->ticket_cache = SAVED_USED;
						task->from_file = 1;
						task->result = ONLINE_DONE;
					}
					else
					{
						current->ticket_cache = SAVED_NOT_WANTED;
						task->state = TICKET_ASK;
						again = 1;
					}
				}
				else
				{
					cache_remove(ticket_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
			}
			else
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
			}
			break;
		case TICKET_READ_FILE:
			result = task_continue(ticket_file_task);
			if (result == ONLINE_DONE)
			{
				if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					function_3303f3(&now);
					s_ticket *ticket = task->ticket;
					// a ticket whose life is more than half over is renewed
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->file_only)
						{
							task->state = TICKET_NOT_SAVED;
							again = 1;
						}
						else
						{
							task->ticket = 0;
							task->old_ticket = ticket;
							current->ticket_cache = SAVED_NOT_WANTED;
							task->state = TICKET_ASK;
							again = 1;
						}
					}
					else if (task->file_only)
					{
						current->ticket_cache = SAVED_USED;
						task->from_file = 1;
						task->result = ONLINE_DONE;
						ticket_file_dirty = 1;
					}
					else
					{
						current->ticket_cache = SAVED_NOT_WANTED;
						task->state = TICKET_ASK;
						again = 1;
					}
				}
				else
				{
					cache_remove(ticket_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
			}
			else if (FAILED(result))
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
			}
			break;
		case TICKET_NOT_SAVED:
			if (task->file_only)
				current->ticket_cache = SAVED_MISSING;
			else
				current->ticket_cache = SAVED_NOT_WANTED;
		case TICKET_ASK:
			if (task->file_only)
			{
				task->result = LOGON_NOT_SAVED;
				goto done;
			}
			if (task->ticket != 0)
			{
				heap_free(task->ticket);
				task->ticket = 0;
			}
			if ((dword)user_count > 0)
			{
				result = ticket_request_start(0, 0, user_list[task->user], task->event, &task->request);
				if (FAILED(result))
				{
					task->result = result;
					break;
				}
			}
			else
				again = 1;
			task->state = TICKET_REQUESTS;
			break;
		case TICKET_REQUESTS:
			if (task->request != 0)
			{
				result = ticket_request_continue(task->request);
				if (result == ONLINE_DONE)
				{
					ticket_request_get_result(task->request, &task->ticket);
					task_close(task->request);
					task->request = 0;
					task->user++;
					if (task->user < user_count)
					{
						result = ticket_request_start(0, task->ticket, user_list[task->user], task->event, &task->request);
						if (FAILED(result))
						{
							task->result = result;
							goto done;
						}
						task->ticket = 0;
					}
				}
				else if (FAILED(result))
				{
					if (task->user > user_count && result == LOGON_TICKET_FAILED)
						result = LOGON_CONSOLE_FAILED;
					task->result = result;
					goto done;
				}
			}
			if (task->request == 0)
			{
				if (task->user == user_count)
				{
					result = ticket_request_start(1, task->ticket, &task->machine, task->event, &task->request);
					if (FAILED(result))
					{
						task->result = result;
						goto done;
					}
					task->ticket = 0;
					task->user++;
				}
				else
				{
					task->state = TICKET_DONE;
					task->result = ONLINE_DONE;
					again = 1;
				}
			}
			break;
		case TICKET_DONE:
			if (task->result == ONLINE_DONE && !task->from_file && !task->stored &&
				(ticket_file_state == FILE_OPEN || ticket_file_state == FILE_STORED || ticket_file_state == FILE_SAVED))
			{
				memcpy(&saved_ticket, task->ticket, sizeof(saved_ticket));
				ticket_key_cipher(saved_ticket.key, saved_ticket.digest);
				if (SUCCEEDED(cache_store(ticket_file, ticket_file_task, &saved_ticket, saved_ticket.client_name, 1)))
				{
					ticket_file_state = FILE_STORING;
					ticket_file_dirty = 1;
				}
				task->stored = 1;
			}
			break;
		}
	}
	while (again);
done:
	if (task->result != 0)
	{
		task->state = TICKET_DONE;
		if (FAILED(task->result) && !current->new_tickets && task->old_ticket != 0)
		{
			current->ticket_cache = SAVED_USED;
			if (task->ticket != 0)
			{
				heap_free(task->ticket);
				task->ticket = 0;
			}
			task->ticket = task->old_ticket;
			task->old_ticket = 0;
			task->from_file = 1;
			task->result = ONLINE_DONE;
		}
	}
	return task->result;
}

// Gets the ticket for users and console, on wish only from the file.
// @retail 0x3a2a72
HRESULT c_client::console_ticket_start(const s_machine *machine, dword file_only, void *event, s_console_task **out)
{
	HRESULT result;
	*out = 0;
	s_console_task *task = (s_console_task *)heap_allocate_cleared(sizeof(s_console_task), 0x2017);
	if (task == 0)
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->event = event;
	task->state = TICKET_REQUESTS;
	task->run = &c_client::console_ticket_continue;
	task->cleanup = &c_client::console_ticket_free;
	task->file_only = file_only;
	task->machine = *machine;
	task->state = TICKET_SEARCH_FILE;
	console_ticket_continue(task);
	*out = task;
	result = 0;
done:
	if (FAILED(result))
	{
		*out = 0;
	}
	return result;
}

// Sends the request for the services as a datagram. Each try goes to the next address of the server.
// @retail 0x3a2b04
HRESULT c_client::services_ticket_send(s_services_task *task)
{
	byte data[0x5c0];
	dword size = sizeof(data);

	HRESULT result = services_ticket_encode_request(task->console_ticket, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = ONLINE_NO_MEMORY;
	}
	else
	{
		s_socket_address address;
		address.family = AF_INET;
		address.address = task->addresses->list[task->attempt % task->addresses->count];
		address.port = PORT_KERBEROS;
		s_buffer buffer;
		buffer.size = size;
		buffer.data = data;
		task->send.event = task->event;
		if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == -1)
		{
			current->services_state = REQUEST_NOT_SENT;
			current->error = function_3cd718();
			result = LOGON_SERVICES_FAILED;
		}
		else
		{
			current->services_state = REQUEST_SENT;
			task->deadline = function_3314b0() + g_online_ticket_timeouts[task->attempt];
			function_3cf990(&task->timer, task->event, g_online_ticket_timeouts[task->attempt]);
		}
	}
	return result;
}

// The same for the ticket of the services. A new one is saved only if all of its services were granted.
// @retail 0x3a2c1d
HRESULT c_client::services_ticket_continue(s_services_task *task)
{
	HRESULT result;
	int64 now;

	if (task->lookup.server != 0)
	{
		task->lookup_result = server_lookup_continue(&task->lookup);
		if (task->lookup_result == ONLINE_DONE)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->services_lookup = STEP_DONE;
		}
	}
	long again;
	do
	{
		again = 0;
		switch (task->state)
		{
		case TICKET_SEARCH_FILE:
			if (services_file_state == FILE_OPENING)
				break;
			if (services_file_state != FILE_OPEN && services_file_state != FILE_STORED)
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
				break;
			}
			current->services_cache = SAVED_SEARCHED;
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = 0x528;
			task->query.data = &task->ticket->address;
			task->query.key = task->ticket;
			if (SUCCEEDED(cache_find(services_file, &task->query)) && task->query.found)
			{
				function_3303f3(&now);
				if (task->ticket->end < now)
				{
					cache_remove(services_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(cache_read(services_file, services_file_task, &task->query)) ? 4 : 3;
					again = 1;
				}
				else if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					// a ticket whose life is more than half over is renewed
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->file_only)
						{
							task->state = TICKET_NOT_SAVED;
							again = 1;
						}
						else
						{
							s_services_ticket *new_ticket = task->new_ticket;
							task->new_ticket = 0;
							task->old_ticket = ticket;
							task->ticket = new_ticket;
							current->services_cache = SAVED_NOT_WANTED;
							task->state = TICKET_ASK;
							again = 1;
						}
					}
					else if (task->file_only)
					{
						current->services_cache = SAVED_USED;
						task->from_file = 1;
						task->result = ONLINE_DONE;
					}
					else
					{
						current->services_cache = SAVED_NOT_WANTED;
						task->state = TICKET_ASK;
						again = 1;
					}
				}
				else
				{
					cache_remove(services_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
			}
			else
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
			}
			break;
		case TICKET_READ_FILE:
			// now is set only if state 2 ran in the same call; after a wait the age below is measured with what is on the stack
			result = task_continue(services_file_task);
			if (result == ONLINE_DONE)
			{
				if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					// a ticket whose life is more than half over is renewed
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->file_only)
						{
							task->state = TICKET_NOT_SAVED;
							again = 1;
						}
						else
						{
							s_services_ticket *new_ticket = task->new_ticket;
							task->new_ticket = 0;
							task->old_ticket = ticket;
							task->ticket = new_ticket;
							current->services_cache = SAVED_NOT_WANTED;
							task->state = TICKET_ASK;
							again = 1;
						}
					}
					else if (task->file_only)
					{
						current->services_cache = SAVED_USED;
						task->from_file = 1;
						task->result = ONLINE_DONE;
						services_file_dirty = 1;
					}
					else
					{
						current->services_cache = SAVED_NOT_WANTED;
						task->state = TICKET_ASK;
						again = 1;
					}
				}
				else
				{
					cache_remove(services_file, &task->query);
					task->state = TICKET_NOT_SAVED;
					again = 1;
				}
			}
			else if (FAILED(result))
			{
				task->state = TICKET_NOT_SAVED;
				again = 1;
			}
			break;
		case TICKET_NOT_SAVED:
			if (task->file_only)
				current->services_cache = SAVED_MISSING;
			else
				current->services_cache = SAVED_NOT_WANTED;
		case TICKET_ASK:
			if (task->file_only || task->console_ticket == 0)
			{
				task->result = LOGON_NOT_SAVED;
				goto done;
			}
			if (FAILED(task->lookup_result))
			{
				current->services_lookup = STEP_FAILED;
				task->result = task->lookup_result;
				goto done;
			}
			else if (task->lookup_result == ONLINE_DONE)
			{
				if (task->buffer.size == 0)
				{
					task->buffer.data = task->reply;
					task->buffer.size = sizeof(task->reply);
					socket_transfer_init(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
				}
				result = services_ticket_send(task);
				if (FAILED(result))
				{
					task->result = result;
					goto done;
				}
				result = socket_transfer_start(&task->receive, 0);
				if (FAILED(result))
				{
					current->services_state = REQUEST_NOT_SENT;
					current->error = result;
					task->result = LOGON_SERVICES_FAILED;
					goto done;
				}
				task->state = TICKET_ANSWER;
			}
			break;
		case TICKET_ANSWER:
			result = task_continue(&task->receive);
			if (result == ONLINE_DONE)
			{
				dword size = 0;
				socket_transfer_get_result(&task->receive, &size, 0, 0);
				result = services_ticket_decode_reply(task->console_ticket, task->reply, size, task->ticket);
				if ((result & 0xffff) == KRB_AP_ERR_SKEW)
				{
					if (task->refused < 2)
					{
						task->refused++;
						task->state = TICKET_ASK;
						again = 1;
						break;
					}
					current->services_state = REQUEST_REFUSED;
					current->error = result;
					task->result = LOGON_SERVICES_FAILED;
					goto done;
				}
				else if (result == STATUS_LOGON_FAILURE)
				{
					result = socket_transfer_start(&task->receive, 0);
					if (FAILED(result))
					{
						current->services_state = REQUEST_NOT_SENT;
						current->error = result;
						task->result = LOGON_SERVICES_FAILED;
						goto done;
					}
				}
				else if (result == STATUS_INSUFFICIENT_RESOURCES)
				{
					current->services_state = REQUEST_NO_MEMORY;
					task->result = ONLINE_NO_MEMORY;
				}
				else if (FAILED(result))
				{
					current->services_state = REQUEST_REFUSED;
					current->error = result;
					if ((result & 0xffff) == KDC_ERR_TGT_REVOKED || (result & 0xffff) == KRB_AP_ERR_TKT_EXPIRED || (result & 0xffff) == KRB_AP_ERR_BAD_INTEGRITY)
						task->result = LOGON_TICKET_REFUSED;
					else
						task->result = LOGON_SERVICES_FAILED;
				}
				else if (FAILED(task->ticket->status))
				{
					current->services_state = REQUEST_REFUSED;
					current->error = task->ticket->status;
					task->result = task->ticket->status;
				}
				else
				{
					current->services_state = REQUEST_DONE;
					task->result = ONLINE_DONE;
					task->state = TICKET_DONE;
					again = 1;
					break;
				}
				goto done;
			}
			else if (FAILED(result))
			{
				current->services_state = REQUEST_NOT_RECEIVED;
				current->error = result;
				task->result = LOGON_SERVICES_FAILED;
				goto done;
			}
			else if (function_3314b0() >= task->deadline)
			{
				task->attempt++;
				if (task->attempt >= g_online_ticket_tries)
				{
					current->services_state = REQUEST_TIMED_OUT;
					task->result = LOGON_SERVICES_TIMEOUT;
					goto done;
				}
				else
				{
					result = services_ticket_send(task);
					if (FAILED(result))
					{
						task->result = result;
						goto done;
					}
				}
			}
			break;
		case TICKET_DONE:
			if (task->result == ONLINE_DONE && !task->from_file && !task->stored &&
				(services_file_state == FILE_OPEN || services_file_state == FILE_STORED || services_file_state == FILE_SAVED))
			{
				long incomplete = 0;
				dword i;
				if (task->ticket->count <= 12)
				{
					for (i = 0; i < task->ticket->count; i++)
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				else
				{
					for (i = 0; i < 16; i++)
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				if (!incomplete)
				{
					memcpy(&saved_services_ticket, task->ticket, sizeof(saved_services_ticket));
					ticket_key_cipher(saved_services_ticket.key, saved_services_ticket.digest);
					if (SUCCEEDED(cache_store(services_file, services_file_task, &saved_services_ticket, &saved_services_ticket.address, 1)))
					{
						services_file_state = FILE_STORING;
						services_file_dirty = 1;
					}
				}
				task->stored = 1;
			}
			break;
		}
	}
	while (again);
done:
	if (task->result != 0)
	{
		task->state = TICKET_DONE;
		if (FAILED(task->result) && !current->new_tickets && task->old_ticket != 0)
		{
			current->services_cache = SAVED_USED;
			if (task->ticket != 0)
			{
				heap_free(task->ticket);
				task->ticket = 0;
			}
			task->ticket = task->old_ticket;
			task->old_ticket = 0;
			task->from_file = 1;
			task->result = ONLINE_DONE;
		}
	}
	return task->result;
}
