// Online library: the ticket for users and console: a saved one of the last logon, or one request after the other; the ciphered keys of
// saved tickets.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern const byte g_online_cipher_key_tail[16], g_online_cipher_key_head[16], g_online_disk_cipher_start[8], g_online_ticket_digest_key[16];

#pragma pack(push, 4)
// the start value of the cipher, which it changes
struct s_cipher_start { dword words[2]; };
#pragma pack(pop)

// ciphers 16 bytes with DES; the three keys are made of a secret of 16 bytes
__forceinline void cipher_block(byte *block, const byte *secret, const byte *start, long encrypt)
{
	byte key[24];
	byte table[0x180];
	s_cipher_start feedback = *(const s_cipher_start *)start;
	function_2d6f96(g_online_cipher_key_head, 16, secret, 16, 0, 0, key);
	function_2d6f96(g_online_cipher_key_tail, 16, secret, 16, 0, 0, key + 4);
	function_36d200(key, sizeof(key));
	function_36d1fa(1, table, key);
	function_36d1f4(1, 16, block, block, table, encrypt, &feedback);
}

// Cleanup of the task that gets the ticket for users and console.
// @retail 0x3a0e21
void c_client::console_ticket_free(s_console_task *task)
{
	if (task->request != 0)
		task_close(task->request);
	if (task->old_ticket != 0)
		heap_free(task->old_ticket);
	if (task->ticket != 0)
		heap_free(task->ticket);
	heap_free(task);
}

// Hands over the ticket, and says whether it is a saved one.
// @retail 0x3a0e6a
HRESULT c_client::console_ticket_get_result(s_console_task *task, s_ticket **ticket, dword *cached)
{
	if (task->result == ONLINE_DONE)
	{
		*cached = task->from_file;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// ciphers the block with the keys of all users, then with the key of the hard disk; the digest is of the plain block
// @retail 0x3a11b9
void c_client::ticket_key_cipher(byte *block, byte *digest)
{
	function_2d6f96(g_online_ticket_digest_key, 16, block, 16, 0, 0, digest);
	for (dword i = 0; i < user_count; i++)
		cipher_block(block, user_list[i]->key, (const byte *)&g_online_user_cipher_start, 1);
	cipher_block(block, XboxHDKey, g_online_disk_cipher_start, 1);
}

// the way back; tells whether the digest fits
// @retail 0x3a1308
long c_client::ticket_key_decipher(byte *block, byte *digest)
{
	byte key[24];
	byte table[0x180];
	byte own_digest[20];

	{
		const byte *secret = XboxHDKey;
		s_cipher_start feedback = *(const s_cipher_start *)g_online_disk_cipher_start;
		function_2d6f96(g_online_cipher_key_head, 16, secret, 16, 0, 0, key);
		function_2d6f96(g_online_cipher_key_tail, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	for (long i = user_count - 1; i >= 0; i--)
	{
		const byte *secret = user_list[i]->key;
		s_cipher_start feedback = *(const s_cipher_start *)&g_online_user_cipher_start;
		function_2d6f96(g_online_cipher_key_head, 16, secret, 16, 0, 0, key);
		function_2d6f96(g_online_cipher_key_tail, 16, secret, 16, 0, 0, key + 4);
		function_36d200(key, sizeof(key));
		function_36d1fa(1, table, key);
		function_36d1f4(1, 16, block, block, table, 0, &feedback);
	}
	function_2d6f96(g_online_ticket_digest_key, 16, block, 16, 0, 0, own_digest);
	return memcmp(own_digest, digest, sizeof(own_digest)) == 0;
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
			if (ticket_file_state == CACHE_OPENING)
				break;
			if (ticket_file_state != CACHE_OPEN && ticket_file_state != CACHE_STORED)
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
				(ticket_file_state == CACHE_OPEN || ticket_file_state == CACHE_STORED || ticket_file_state == CACHE_SAVED))
			{
				memcpy(&saved_ticket, task->ticket, sizeof(saved_ticket));
				ticket_key_cipher(saved_ticket.key, saved_ticket.digest);
				if (SUCCEEDED(cache_store(ticket_file, ticket_file_task, &saved_ticket, saved_ticket.client_name, 1)))
				{
					ticket_file_state = CACHE_STORING;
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
