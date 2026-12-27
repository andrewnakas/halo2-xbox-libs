// Online library: the account of the console: asked for once with serial number and key, then kept on the disk.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	__declspec(dllimport) extern struct { dword flags; dword revision; } XboxHardwareInfo;
}

extern const byte g_online_console_key_secret[16], g_online_test_console_key[16], g_online_empty_disk_key[16];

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
			network_get_own_address(&address);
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
		current->error = WSAGetLastError();
		result = LOGON_ACCOUNT_FAILED;
		goto done;
	}
	current->machine_state = REQUEST_SENT;
	task->deadline = function_3314b0() + g_online_account_timeouts[task->attempt];
	network_set_timer(&task->timer, task->event, g_online_account_timeouts[task->attempt]);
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
			else if (result == NOT_ACCEPTED)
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
				network_set_timer(&task->timer, task->event, 2000);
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
		cancel_socket_requests(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->previous != 0)
			heap_free(task->ticket->previous);
		if (task->ticket->account != 0)
			heap_free(task->ticket->account);
		heap_free(task->ticket);
	}
	network_set_timer(&task->timer, 0, -1);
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
