// Online library: the account of the console, which it needs like a user. It is asked for once with serial number and key, then kept on the
// disk. The logon calls console_account_start and then console_account_continue until that is done; the account then stands in
// c_client.machine. The request is like the one for a ticket (ticket_request.cpp), and the account comes with the answer.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define SERVER_FOR_ACCOUNTS 0              // place in c_client.servers
#define FACTORY_ONLINE_KEY  0x102          // XC_FACTORY_ONLINE_KEY: the console's own key, enciphered
#define DEVELOPMENT_KERNEL  2              // XBOX_HW_FLAG_DEVKIT_KERNEL
#define DIGEST_SIZE         20
#define ACCOUNT_PAUSE       2000           // ms after a new account, before the next request

extern "C"
{
	__declspec(dllimport) extern struct { dword flags; dword revision; } XboxHardwareInfo;
}

extern const byte g_online_console_key_secret[16], g_online_test_console_key[16], g_online_empty_disk_key[16];

// Asks for the account with the console's serial number and its own key; each try goes to the next address of the server. Fails with
// LOGON_CONSOLE_REFUSED if the console has no identity and the title does not allow a made-up one, with ONLINE_NO_MEMORY if the message
// cannot be built, with LOGON_ACCOUNT_FAILED if it cannot be sent.
// @retail 0x3a1bcb
HRESULT c_client::console_account_send(s_machine_task *task)
{
	HRESULT result;
	byte data[TICKET_MESSAGE_SIZE];
	dword size = sizeof(data);
	struct { dword unknown_0; char serial[20]; byte key[24]; } identity;
	byte digest[DIGEST_SIZE];
	s_user user;
	long no_identity = 0;         // no serial number, or no key of its own

	if (FAILED(console_get_serial((byte *)identity.serial)))
		no_identity = 1;
	if (XboxHardwareInfo.flags & DEVELOPMENT_KERNEL)
		no_identity = 1;
	dword type, type_size;
	if (!no_identity)
	{
		if (memcmp(XboxHDKey, g_online_empty_disk_key, KEY_SIZE) == 0 || ExQueryNonVolatileSetting_2d6f9c(FACTORY_ONLINE_KEY, &type, identity.key, KEY_SIZE, &type_size) != 0)
			no_identity = 1;
		else
		{
			// the key is enciphered with RC4, under a key that is made of the one of the hard disk
			byte cipher[0x104];
			XcHMAC_2d6f96(g_online_console_key_secret, KEY_SIZE, XboxHDKey, KEY_SIZE, 0, 0, digest);
			function_36d1ee(cipher, DIGEST_SIZE, digest);
			function_36d1e8(cipher, KEY_SIZE, identity.key);
		}
	}
	if (no_identity)
	{
		// only an executable whose certificate names a domain (not the public one) may go on: with a number made of the address of the
		// network card, in which the ninth and tenth digits are 9, and a fixed key
		if (RUNNING_CERTIFICATE->domain != 0)
		{
			s_network_address address;
			network_get_own_address(&address);
			XcHMAC_2d6f96(this->serial, SERIAL_SIZE, address.ethernet, sizeof(address.ethernet), 0, 0, digest);
			for (dword i = 0; i < SERIAL_SIZE; i++)
				identity.serial[i] = digest[i] % 10 + '0';
			identity.serial[9] = '9';
			identity.serial[8] = '9';
			memcpy(identity.key, g_online_test_console_key, KEY_SIZE);
		}
		else
		{
			current->unknown_console = 1;
			result = LOGON_CONSOLE_REFUSED;
			goto done;
		}
	}

	memset(&user, 0, sizeof(user));
	memcpy(user.name, identity.serial, SERIAL_SIZE);
	memcpy(user.key, identity.key, KEY_SIZE);
	memcpy(user.realm, "MACS.XBOX.COM", 14);
	if (task->ticket == 0)
	{
		task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), TICKET_TAG);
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
	if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == SOCKET_ERROR)
	{
		current->machine_state = REQUEST_NOT_SENT;
		current->error = WSAGetLastError();
		result = LOGON_ACCOUNT_FAILED;
		goto done;
	}
	current->machine_state = REQUEST_SENT;
	task->deadline = GetTickCount() + g_online_account_timeouts[task->attempt];
	network_set_timer(&task->timer, task->event, g_online_account_timeouts[task->attempt]);
done:
	return result;
}

// Waits for the address of the server, then for the account, keeps it on the hard disk, and pauses for two seconds. The request is
// repeated after four seconds without an answer, six tries in all, and up to twice if our clock was wrong or the server wants proof of
// the key. Returns 0 while it runs, then ONLINE_DONE or the error: LOGON_CONSOLE_REFUSED if the servers do not take this console,
// ONLINE_NOT_WRITTEN if the disk fails, LOGON_ACCOUNT_TIMEOUT without any answer, else LOGON_ACCOUNT_FAILED, ONLINE_NO_MEMORY or an
// error of the look-up.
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
			current->machine_lookup = LOGON_STEP_DONE;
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
			current->machine_lookup = LOGON_STEP_FAILED;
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
				// the answer has set the clock, or has brought data for the next request
				if (task->refused < TICKET_REPETITIONS)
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
			else if (result == NOT_ACCEPTED)
			{
				// not for us, or damaged: wait for another one
				result = socket_transfer_start(&task->receive, 0);
				if (FAILED(result))
				{
					current->machine_state = REQUEST_NOT_SENT;
					current->error = result;
					task->result = LOGON_ACCOUNT_FAILED;
					goto done;
				}
			}
			else if (result == NOT_BUILT)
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
				// a ticket, but no account with it
				current->machine_state = REQUEST_REFUSED;
				result = LOGON_ACCOUNT_FAILED;
				current->error = result;
				task->result = result;
				goto done;
			}
			else
			{
				machine.id = task->ticket->account->id;
				memcpy(machine.name, task->ticket->account->name, sizeof(machine.name));
				memcpy(machine.domain, task->ticket->account->domain, sizeof(machine.domain));
				memcpy(machine.realm, task->ticket->account->realm, sizeof(machine.realm));
				memcpy(machine.key, task->ticket->account->key, sizeof(machine.key));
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
				task->deadline = GetTickCount() + ACCOUNT_PAUSE;
				network_set_timer(&task->timer, task->event, ACCOUNT_PAUSE);
			}
		}
		else if (FAILED(result))
		{
			current->machine_state = REQUEST_NOT_RECEIVED;
			current->error = result;
			task->result = LOGON_ACCOUNT_FAILED;
			goto done;
		}
		else if (GetTickCount() >= task->deadline)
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
		if (GetTickCount() >= task->deadline)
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

// Clean-up: gives up look-up and request, and frees the ticket that came with the account; nobody uses it.
// @retail 0x3a224d
void c_client::console_account_free(s_machine_task *task)
{
	if (task->lookup.server != 0)
		task_close(&task->lookup);
	if (current->socket != INVALID_SOCKET)
		cancel_socket_requests(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->previous != 0)
			heap_free(task->ticket->previous);
		if (task->ticket->account != 0)
			heap_free(task->ticket->account);
		heap_free(task->ticket);
	}
	network_set_timer(&task->timer, 0, NEVER);
	heap_free(task);
}

// Starts to get the account of the console; is done at once if a saved one may be used and is there. Fails with ONLINE_NO_MEMORY, or if
// the look-up of the server cannot begin.
// @retail 0x3a22d5
HRESULT c_client::console_account_start(dword use_saved, void *event, s_machine_task **out)
{
	HRESULT result = 0;
	*out = 0;
	s_machine_task *task = (s_machine_task *)heap_allocate_cleared(sizeof(s_machine_task), MACHINE_TASK_TAG);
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
		result = server_lookup_start(SERVER_FOR_ACCOUNTS, event, &task->lookup);
		current->machine_lookup = LOGON_STEP_RUNNING;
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
