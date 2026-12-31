// Online library: the ticket for users and console, with which the tickets for the services are asked for. console_ticket_start begins,
// console_ticket_continue does the work, console_ticket_get_result hands over the ticket; the logon calls all three. It is either a
// saved one of an earlier logon, or is asked for by one request after the other: the first user gets a ticket, the next one a ticket that
// is good for both, and the last request adds the console.
// ticket_key_cipher and ticket_key_decipher protect the keys of the tickets in the files, also of those for the services: only with the
// keys of all the same users, on the same console, can they be read.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

extern const byte g_online_cipher_key_tail[16];                   // left out on purpose: a key
extern const byte g_online_cipher_key_head[16];                   // left out on purpose: a key
extern const byte g_online_disk_cipher_start[8];                  // left out on purpose: the start value of a cipher
extern const byte g_online_ticket_digest_key[16];                 // left out on purpose: a key

#define k_ticket_data_size 0x4b8     // bytes of an s_ticket from client_name to the end: the data of its record; the key ends before request_count

#pragma pack(push, 4)
// The start value of the cipher, which it changes; in two halves because the compiler copies it so.
struct s_cipher_start { dword words[2]; };
CHECK_SIZE(s_cipher_start, 0x8);
#pragma pack(pop)

// Enciphers 16 bytes with triple DES. The 24 bytes of its key are made of a secret of 16 bytes: 4 of the first digest, 20 of the second.
__forceinline void cipher_block(byte *block, const byte *secret, const byte *start, long encrypt)
{
	byte key[k_triple_des_key_size];
	byte table[k_triple_des_table];
	s_cipher_start feedback = *(const s_cipher_start *)start;
	XcHMAC_2d6f96(g_online_cipher_key_head, k_key_size, secret, k_key_size, 0, 0, key);
	XcHMAC_2d6f96(g_online_cipher_key_tail, k_key_size, secret, k_key_size, 0, 0, key + 4);
	XcDESKeyParity_36d200(key, sizeof(key));
	XcKeyTable_36d1fa(k_triple_des, table, key);
	XcBlockCryptCBC_36d1f4(k_triple_des, k_key_size, block, block, table, encrypt, &feedback);
}

// Gives up the request under way and frees the tickets that were not taken over by the caller (cleanup function of the task).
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

// Hands over the ticket if the task has ended well, and says in *cached whether it is a saved one. Else *ticket becomes 0 and *cached stays as
// it was. Returns the result of the task.
// @retail 0x3a0e6a
HRESULT c_client::console_ticket_get_result(s_console_task *task, s_ticket **ticket, dword *cached)
{
	if (task->result == k_online_done)
	{
		*cached = task->from_file;
		*ticket = task->ticket;
		task->ticket = 0;
	}
	else
		*ticket = 0;
	return task->result;
}

// Enciphers the key of a ticket in place: with the keys of all users of the logon, then with the key of the hard disk. `digest` gets 20
// bytes, the digest of the plain key.
// @retail 0x3a11b9
void c_client::ticket_key_cipher(byte *block, byte *digest)
{
	XcHMAC_2d6f96(g_online_ticket_digest_key, k_key_size, block, k_key_size, 0, 0, digest);
	for (dword i = 0; i < user_count; i++)
		cipher_block(block, user_list[i]->key, (const byte *)&g_online_user_cipher_start, 1);
	cipher_block(block, XboxHDKey, g_online_disk_cipher_start, 1);
}

// Deciphers the key of a ticket in place: the way back from ticket_key_cipher, with the key of the hard disk first and then those of the users
// from the last to the first. True if the digest fits; else the ticket is damaged, or was saved for other users.
// The steps of cipher_block are here twice, because that gives the original's code.
// @retail 0x3a1308
long c_client::ticket_key_decipher(byte *block, byte *digest)
{
	byte key[k_triple_des_key_size];
	byte table[k_triple_des_table];
	byte own_digest[k_digest_size];

	{
		const byte *secret = XboxHDKey;
		s_cipher_start feedback = *(const s_cipher_start *)g_online_disk_cipher_start;
		XcHMAC_2d6f96(g_online_cipher_key_head, k_key_size, secret, k_key_size, 0, 0, key);
		XcHMAC_2d6f96(g_online_cipher_key_tail, k_key_size, secret, k_key_size, 0, 0, key + 4);
		XcDESKeyParity_36d200(key, sizeof(key));
		XcKeyTable_36d1fa(k_triple_des, table, key);
		XcBlockCryptCBC_36d1f4(k_triple_des, k_key_size, block, block, table, 0, &feedback);
	}
	for (long i = user_count - 1; i >= 0; i--)
	{
		const byte *secret = user_list[i]->key;
		s_cipher_start feedback = *(const s_cipher_start *)&g_online_user_cipher_start;
		XcHMAC_2d6f96(g_online_cipher_key_head, k_key_size, secret, k_key_size, 0, 0, key);
		XcHMAC_2d6f96(g_online_cipher_key_tail, k_key_size, secret, k_key_size, 0, 0, key + 4);
		XcDESKeyParity_36d200(key, sizeof(key));
		XcKeyTable_36d1fa(k_triple_des, table, key);
		XcBlockCryptCBC_36d1f4(k_triple_des, k_key_size, block, block, table, 0, &feedback);
	}
	XcHMAC_2d6f96(g_online_ticket_digest_key, k_key_size, block, k_key_size, 0, 0, own_digest);
	return memcmp(own_digest, digest, sizeof(own_digest)) == 0;
}

// Decides whether to use a saved ticket whose key fits, as judge_saved_ticket in services_ticket.cpp does.
// With `file_only` it accepts the ticket if at most half its lifetime has passed. Otherwise the ticket counts as missing.
// Without `file_only` it always requests a new ticket. It keeps an older ticket in reserve and discards a newer one.
// `from_disk` means the ticket was not in memory yet. Accepting such a ticket marks the file for saving because its latest entry changes.
// This macro uses the local variables of the calling function.
#define JUDGE_SAVED_TICKET(from_disk) \
	s_ticket *ticket = task->ticket; \
	if (TICKET_IS_OLD(ticket, now)) \
	{ \
		if (task->file_only) \
		{ \
			task->state = k_ticket_not_saved; \
			again = 1; \
		} \
		else \
		{ \
			task->ticket = 0; \
			task->old_ticket = ticket; \
			current->ticket_cache = k_saved_not_wanted; \
			task->state = k_ticket_ask; \
			again = 1; \
		} \
	} \
	else if (task->file_only) \
	{ \
		current->ticket_cache = k_saved_used; \
		task->from_file = 1; \
		task->result = k_online_done; \
		if (from_disk) \
			ticket_file_dirty = 1; \
	} \
	else \
	{ \
		current->ticket_cache = k_saved_not_wanted; \
		task->state = k_ticket_ask; \
		again = 1; \
	}

// Lets the task do its next step: the search in the file, the requests, or saving what they have brought. With `file_only` only a saved ticket
// will do, and only as long as not more than half of its life has passed; if there is none the result is k_logon_not_saved. Without it the file
// is searched as well, but a ticket from it is only kept as `old_ticket` if it is past half of its life. A newer one is thrown away: the logon
// tries with `file_only` first, so that such a ticket has been used without success by then, or no saved ticket is wanted. Then the servers are
// asked for one user after the other and at last for the console, and the new ticket goes into the file if that is open; an error there does
// not count. If the task fails, old_ticket stands in, unless the logon has to have new tickets.
//
// Returns 0 while it runs, then k_online_done or the error of the request that failed; k_logon_console_failed stands for
// k_logon_ticket_failed if it was the one for the console.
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
		case k_ticket_search_file:
			// Looks for a ticket for the same users and console. Removes expired tickets and tickets whose keys fail the check.
			// Reads the ticket from disk if needed. JUDGE_SAVED_TICKET applies the separate test for half its lifetime.
			if (ticket_file_state == k_cache_opening)
				break;                 // logon_continue drives the opening
			if (ticket_file_state != k_cache_open && ticket_file_state != k_cache_stored)
			{
				task->state = k_ticket_not_saved;
				again = 1;
				break;
			}
			current->ticket_cache = k_saved_searched;
			task->ticket = (s_ticket *)heap_allocate_cleared(sizeof(s_ticket), k_ticket_tag);
			if (task->ticket == 0)
			{
				current->no_memory = 1;
				task->result = k_online_no_memory;
				goto done;
			}
			task->ticket->machine_id = task->machine.id;
			{
				for (dword i = 0; i < (dword)user_count; i++)
					task->ticket->user_ids[i] = user_list[i]->id;
			}
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = k_ticket_data_size;
			task->query.data = task->ticket->client_name;
			task->query.key = task->ticket;
			if (SUCCEEDED(cache_find(ticket_file, &task->query)) && task->query.found)
			{
				GetSystemTimeAsFileTime(&now);
				if (task->ticket->end < now)
				{
					cache_remove(ticket_file, &task->query);
					task->state = k_ticket_not_saved;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(cache_read(ticket_file, ticket_file_task, &task->query)) ? k_ticket_not_saved : k_ticket_read_file;
					again = 1;
				}
				else if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					JUDGE_SAVED_TICKET(0);
				}
				else
				{
					cache_remove(ticket_file, &task->query);
					task->state = k_ticket_not_saved;
					again = 1;
				}
			}
			else
			{
				task->state = k_ticket_not_saved;
				again = 1;
			}
			break;
		case k_ticket_read_file:
			// waits until the entry is read, then does the same with it
			result = task_continue(ticket_file_task);
			if (result == k_online_done)
			{
				if (ticket_key_decipher(task->ticket->key, task->ticket->digest))
				{
					GetSystemTimeAsFileTime(&now);
					JUDGE_SAVED_TICKET(1);
				}
				else
				{
					cache_remove(ticket_file, &task->query);
					task->state = k_ticket_not_saved;
					again = 1;
				}
			}
			else if (FAILED(result))
			{
				task->state = k_ticket_not_saved;
				again = 1;
			}
			break;
		case k_ticket_not_saved:
			if (task->file_only)
				current->ticket_cache = k_saved_missing;
			else
				current->ticket_cache = k_saved_not_wanted;
			// falls through to the next case
		case k_ticket_ask:
			// starts the first request, that for the first user
			if (task->file_only)
			{
				task->result = k_logon_not_saved;
				goto done;
			}
			if (task->ticket != 0)
			{
				heap_free(task->ticket);
				task->ticket = 0;
			}
			// without users the console alone gets a ticket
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
			task->state = k_ticket_requests;
			break;
		case k_ticket_requests:
			// waits for the answer and starts the next request, until all users and the console have had theirs
			if (task->request != 0)
			{
				result = ticket_request_continue(task->request);
				if (result == k_online_done)
				{
					ticket_request_get_result(task->request, &task->ticket);
					task_close(task->request);
					task->request = 0;
					task->user++;
					// each request builds on the ticket of the one before it; after the last user it is the turn of the console, below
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
					if (task->user > user_count && result == k_logon_ticket_failed)      // it was the console's request
						result = k_logon_console_failed;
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
					task->state = k_ticket_done;
					task->result = k_online_done;
					again = 1;
				}
			}
			break;
		case k_ticket_done:
			// saves a new ticket, once, if the file is open
			if (task->result == k_online_done && !task->from_file && !task->store_checked &&
				(ticket_file_state == k_cache_open || ticket_file_state == k_cache_stored || ticket_file_state == k_cache_saved))
			{
				memcpy(&saved_ticket, task->ticket, sizeof(saved_ticket));
				ticket_key_cipher(saved_ticket.key, saved_ticket.digest);
				if (SUCCEEDED(cache_store(ticket_file, ticket_file_task, &saved_ticket, saved_ticket.client_name, k_save_now)))
				{
					ticket_file_state = k_cache_storing;
					ticket_file_dirty = 1;
				}
				task->store_checked = 1;
			}
			break;
		}
	}
	while (again);
done:
	if (task->result != 0)
	{
		task->state = k_ticket_done;
		if (FAILED(task->result) && !current->new_tickets && task->old_ticket != 0)
		{
			// the saved ticket is in
			current->ticket_cache = k_saved_used;
			if (task->ticket != 0)
			{
				heap_free(task->ticket);
				task->ticket = 0;
			}
			task->ticket = task->old_ticket;
			task->old_ticket = 0;
			task->from_file = 1;
			task->result = k_online_done;
		}
	}
	return task->result;
}

// Starts to get the ticket for the users of the logon and the console `machine`; with `file_only` only from the file. Fails with
// k_online_no_memory only; what goes wrong in the first step comes from console_ticket_continue.
// @retail 0x3a2a72
HRESULT c_client::console_ticket_start(const s_machine *machine, dword file_only, void *event, s_console_task **out)
{
	HRESULT result;
	*out = 0;
	s_console_task *task = (s_console_task *)heap_allocate_cleared(sizeof(s_console_task), k_console_task_tag);
	if (task == 0)
	{
		current->no_memory = 1;
		result = k_online_no_memory;
		goto done;
	}
	task_init(task);
	task->result = 0;
	task->event = event;
	task->state = k_ticket_requests;                    // as in the original: without effect, it is set again a few lines below
	task->run = &c_client::console_ticket_continue;
	task->cleanup = &c_client::console_ticket_free;
	task->file_only = file_only;
	task->machine = *machine;
	task->state = k_ticket_search_file;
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
