// Online library: getting the account of the console, which it needs like a user. The console asks for it with its serial number and key,
// then keeps it on the disk for later logons. Start with console_account_start, then call console_account_continue until the task ends; if that
// goes well the account is then in c_client.machine. The request is like the one for a ticket (ticket_request.cpp), and the account comes with
// the answer.
// The logon (logon.cpp) asks for a new account if none is saved, and once more if the request for the console's ticket fails with the saved
// one or a server says that the account is out of date.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_factory_online_key  0x102          // XC_FACTORY_ONLINE_KEY: the console's own key, enciphered
#define k_development_kernel  2              // XBOX_HW_FLAG_DEVKIT_KERNEL
#define k_account_pause       2000           // ms after a new account, before the next request

extern "C"
{
	__declspec(dllimport) extern struct { dword flags; dword revision; } XboxHardwareInfo;
}

extern const byte g_online_console_key_secret[k_key_size];        // left out on purpose: a key
extern const byte g_online_test_console_key[k_key_size];          // left out on purpose: a key
extern const byte g_online_empty_disk_key[k_key_size];            // left out on purpose: a value to compare a key with

// Asks for the account with the console's serial number and its own key, and sets the time until when to wait for the answer. Each try goes
// to the next address of the server, a repetition after an error in the answer to the same one. Fails with k_logon_console_refused if the
// console has no identity and the title does not allow a made-up one, with k_online_no_memory if the message cannot be built, with
// k_logon_account_failed if it cannot be sent.
// @retail 0x3a1bcb
HRESULT c_client::console_account_send(s_machine_task *task)
{
	HRESULT result;
	byte data[k_ticket_message_size];
	dword size = sizeof(data);
	struct { dword unknown_0; char serial[20]; byte key[24]; } identity;       // nothing here uses unknown_0
	byte digest[k_digest_size];
	s_user user;
	long no_identity = 0;         // no serial number or no key of its own, or a kernel for development

	// who asks: the serial number and the key of the console
	if (FAILED(console_get_serial((byte *)identity.serial)))
		no_identity = 1;
	if (XboxHardwareInfo.flags & k_development_kernel)
		no_identity = 1;
	dword type, type_size;
	if (!no_identity)
	{
		if (memcmp(XboxHDKey, g_online_empty_disk_key, k_key_size) == 0
			|| ExQueryNonVolatileSetting_2d6f9c(k_factory_online_key, &type, identity.key, k_key_size, &type_size) != 0)
			no_identity = 1;
		else
		{
			// the key is enciphered with RC4, under a key that is made of the one of the hard disk
			byte cipher[k_rc4_state_size];
			XcHMAC_2d6f96(g_online_console_key_secret, k_key_size, XboxHDKey, k_key_size, 0, 0, digest);
			XcRC4Key_36d1ee(cipher, k_digest_size, digest);
			XcRC4Crypt_36d1e8(cipher, k_key_size, identity.key);
		}
	}
	if (no_identity)
	{
		// only an executable whose certificate names a domain (not the public one) may go on: with a number made of the address of the
		// network card, in which the ninth and tenth digits are 9, and a fixed key
		if (EXECUTABLE->certificate->domain != 0)
		{
			s_console_address address;
			XNetGetTitleXnAddr(&address);
			XcHMAC_2d6f96(fallback_serial_key, k_serial_size, address.mac.bytes, sizeof(address.mac.bytes), 0, 0, digest);
			for (dword i = 0; i < k_serial_size; i++)
				identity.serial[i] = digest[i] % 10 + '0';
			identity.serial[9] = '9';
			identity.serial[8] = '9';
			memcpy(identity.key, g_online_test_console_key, k_key_size);
		}
		else
		{
			current->unknown_console = 1;
			result = k_logon_console_refused;
			goto done;
		}
	}

	// the request, as if the console were a user
	memset(&user, 0, sizeof(user));
	memcpy(user.name, identity.serial, k_serial_size);
	memcpy(user.key, identity.key, k_key_size);
	memcpy(user.realm, "MACS.XBOX.COM", sizeof("MACS.XBOX.COM"));
	if (task->ticket == 0)
	{
		task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), k_ticket_tag);
		if (task->ticket == 0)
		{
			current->no_memory = 1;
			result = k_online_no_memory;
			goto done;
		}
	}
	result = ticket_encode_request(0, (const s_account *)&user, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	// to the server
	s_socket_address address;
	address.family = AF_INET;
	address.address = task->addresses->addresses[task->attempt % task->addresses->count];
	address.port = k_port_kerberos;
	s_buffer buffer;
	buffer.size = size;
	buffer.data = data;
	task->send.event = task->event;
	if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == SOCKET_ERROR)
	{
		current->machine_state = k_request_not_sent;
		current->error = WSAGetLastError();
		result = k_logon_account_failed;
		goto done;
	}
	current->machine_state = k_request_sent;
	task->deadline = GetTickCount() + g_online_account_timeouts[task->attempt];
	network_set_timer(&task->timer, task->event, g_online_account_timeouts[task->attempt]);
done:
	return result;
}

// Starts to receive the next answer; notes the error if that fails, which ends the task.
__forceinline HRESULT start_receiving(c_client *client, s_machine_task *task)
{
	HRESULT result = client->socket_transfer_start(&task->receive, k_socket_receive);
	if (FAILED(result))
	{
		client->current->machine_state = k_request_not_sent;
		client->current->error = result;
		task->result = k_logon_account_failed;
	}
	return result;
}

// Sends the request and starts to receive the answer, in console_account_continue. An error of either is noted in the task, and ends it.
#define SEND_AND_START_RECEIVING() \
	result = console_account_send(task); \
	if (FAILED(result)) \
	{ \
		task->result = result; \
		goto done; \
	} \
	result = start_receiving(this, task); \
	if (FAILED(result)) \
		goto done;

// Waits for the address of the server, then for the account, keeps it on the hard disk, and pauses for two seconds. The request is
// repeated after four seconds without an answer, six tries in all, each at the next address of the server (`attempt`); and at most twice in all
// it is sent once more to the same address, if our clock was wrong or the server wants proof of the key (`repetitions`).
// Returns 0 while the task runs, then k_online_done or an error. k_logon_console_refused means the server refuses the console or the
// console has no usable identity. k_online_not_written means the disk write fails. The client still has the new account in `machine`.
// k_logon_account_timeout means the last try ends without an accepted reply: a damaged one, or one for another request, does not count
// and gives no more time (ticket_decode_reply names one kind of damage that is taken for success). Other errors are k_logon_account_failed,
// k_online_no_memory and errors from the server lookup.
// @retail 0x3a1e60
HRESULT c_client::console_account_continue(s_machine_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_ticket_lookup:
		// waits for the server's addresses, then sends the request and is ready to receive
		result = server_lookup_continue(&task->lookup);
		if (result == k_online_done)
		{
			server_lookup_get_result(&task->lookup, &task->addresses);
			current->machine_lookup = k_logon_step_done;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			socket_transfer_init(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			SEND_AND_START_RECEIVING()
			task->state = k_ticket_answer;
		}
		else if (FAILED(result))
		{
			current->machine_lookup = k_logon_step_failed;
			task->result = result;
		}
		break;
	case k_ticket_answer:
		// waits for the answer and judges it: once more, not for us, refused, or good. A good one goes to the hard disk
		result = task_continue(&task->receive);
		if (result == k_online_done)
		{
			dword size = 0;
			socket_transfer_get_result(&task->receive, &size, 0, 0);
			result = ticket_decode_reply(task->reply, size, task->ticket);
			if (SERVER_ERROR(result) == KRB_AP_ERR_SKEW || SERVER_ERROR(result) == KDC_ERR_PREAUTH_REQUIRED)
			{
				// once more: the answer has set the clock, or has brought data for the next request
				if (task->repetitions < k_ticket_repetitions)
				{
					task->repetitions++;
					SEND_AND_START_RECEIVING()
				}
				else
				{
					// it has been sent again often enough
					current->machine_state = k_request_refused;
					current->error = result;
					task->result = k_logon_account_failed;
					goto done;
				}
			}
			else if (result == k_not_accepted)
			{
				// not for us, or damaged: wait for another one
				result = start_receiving(this, task);
				if (FAILED(result))
					goto done;
			}
			else if (result == k_not_built)
			{
				// no memory to read the answer
				current->machine_state = k_request_no_memory;
				task->result = k_online_no_memory;
				goto done;
			}
			else if (FAILED(result))
			{
				// refused: these three errors mean that the servers do not take this console
				current->machine_state = k_request_refused;
				current->error = result;
				if (SERVER_ERROR(result) == KDC_ERR_PREAUTH_FAILED || SERVER_ERROR(result) == KDC_ERR_C_PRINCIPAL_UNKNOWN
					|| SERVER_ERROR(result) == KDC_ERR_CLIENT_REVOKED)
				{
					current->refused_console = 1;
					task->result = k_logon_console_refused;
				}
				else
					task->result = k_logon_account_failed;
			}
			else if (task->ticket->account == 0)
			{
				// a ticket without an account is of no use here
				current->machine_state = k_request_refused;
				result = k_logon_account_failed;
				current->error = result;
				task->result = result;
				goto done;
			}
			else
			{
				// the account is there: takes it over and writes it to the disk
				machine.id = task->ticket->account->id;
				memcpy(machine.name, task->ticket->account->name, sizeof(machine.name));
				memcpy(machine.domain, task->ticket->account->domain, sizeof(machine.domain));
				memcpy(machine.realm, task->ticket->account->realm, sizeof(machine.realm));
				memcpy(machine.key, task->ticket->account->key, sizeof(machine.key));
				if (machine_account_save() == 0)
				{
					current->machine_state = k_request_refused;
					result = k_online_not_written;
					current->error = result;
					task->result = result;
					goto done;
				}
				current->machine_state = k_request_done;
				task->state = k_ticket_pause;
				task->deadline = GetTickCount() + k_account_pause;
				network_set_timer(&task->timer, task->event, k_account_pause);
			}
		}
		else if (FAILED(result))
		{
			current->machine_state = k_request_not_received;
			current->error = result;
			task->result = k_logon_account_failed;
			goto done;
		}
		else if (GetTickCount() >= task->deadline)
		{
			// no answer in time: the next try goes to the next address; an answer to the last one still counts
			task->attempt++;
			if (task->attempt >= g_online_account_tries)
			{
				current->machine_state = k_request_timed_out;
				task->result = k_logon_account_timeout;
			}
			else
			{
				result = console_account_send(task);
				if (FAILED(result))
					task->result = result;
			}
		}
		break;
	case k_ticket_pause:
		// waits for two seconds before anybody uses the new account
		if (GetTickCount() >= task->deadline)
		{
			task->state = k_ticket_done;
			task->result = k_online_done;
		}
		break;
	}
done:
	if (task->result != 0)
		task->state = k_ticket_done;
	return task->result;
}

// Gives up look-up and request, and frees the ticket that came with the account, which is not used (cleanup function of the task).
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
	network_set_timer(&task->timer, 0, k_never);
	heap_free(task);
}

// Starts to get the account of the console; the task is done at once if a saved one may be used and is there. Fails with k_online_no_memory, or
// if the look-up of the server cannot begin; there is no task then. It does the first step itself: an error there is in the task, and the next
// console_account_continue returns it.
// @retail 0x3a22d5
HRESULT c_client::console_account_start(dword use_saved, void *event, s_machine_task **out)
{
	HRESULT result = 0;
	*out = 0;
	s_machine_task *task = (s_machine_task *)heap_allocate_cleared(sizeof(s_machine_task), k_machine_task_tag);
	if (task == 0)
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	task_init(task);
	task->run = &c_client::console_account_continue;
	task->cleanup = &c_client::console_account_free;
	task->event = event;
	task->result = 0;
	if (use_saved)
	{
		current->machine_cache = k_saved_searched;
		if (machine.id != 0)
		{
			current->machine_cache = k_saved_used;
			task->state = k_ticket_done;
			task->result = k_online_done;
		}
		else
			current->machine_cache = k_saved_missing;
	}
	if (task->result == 0)
	{
		result = server_lookup_start(k_server_for_accounts, event, &task->lookup);
		current->machine_lookup = k_logon_step_running;
		task->state = k_ticket_lookup;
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
