// Online library: the client: start and end, its cache files, results and users of the logon, the kind of router.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	void *__stdcall HeapCreate(dword, dword, dword);
	int __stdcall HeapDestroy(void *);
}

// The kinds of router, seen from other consoles
#define NAT_OPEN                       1
#define NAT_MODERATE                   2           // the second server did not reach us
#define NAT_STRICT                     3           // a new port for each target

extern long g_online_client_lock;
extern const char *const g_online_ticket_server_names[3];

void __stdcall function_2d6426(dword milliseconds);
long __stdcall function_3cd58d(dword version, void *);
void __stdcall function_3cd688();
long __stdcall function_3cf8ae();
void __stdcall function_3cf8fc(long);

// The number of the console's account, in two halves; 0 before the console has one.
// @retail 0x3a08e5
HRESULT c_client::console_get_id(dword *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	out[0] = machine.id_low;
	out[1] = machine.id_high;
	return 0;
}

// Sets up the client: heap, title, names of the ticket servers, the saved account of the console, the file with the users of
// earlier logons.
// @retail 0x3a0904
HRESULT c_client::client_start(dword *heap_size)
{
	byte sector[0x1ec];

	if (heap_size != 0 && *heap_size != 0)
		heap = HeapCreate(0, 0x1000, *heap_size);
	else
		heap = HeapCreate(0, 0x1000, 0x20000);
	if (heap == 0)
		return E_OUTOFMEMORY;

	s_certificate *certificate = *(s_certificate **)0x10118;
	title_id = certificate->title_id;
	title_version = certificate->version;
	title_region = certificate->region;
	if (certificate->domain != 0)
		domain_letters[0] = certificate->domain;
	memcpy(serial, "999999999999", 12);
	storage_title_id = title_id;
	team_title.value = 0;
	message_title_id = title_id;
	title_count = 0;
	for (dword i = 0; i < 3; i++)
		online_print(servers[i].name, sizeof(servers[i].name), g_online_ticket_server_names[i], domain[0] == 0 ? "" : ".", domain);

	settings = function_3cf8ae();
	if (settings == -1)
		return E_FAIL;
	if (FAILED(cache_open(0, 0, 0, 0, &account_file, &account_file_task)))
		account_file_close();
	else
		account_file_state = CACHE_OPENING;
	if (get_settings(settings, (domain_letters[0] == 'VRSG' ? 12 : 0) + 1, sector, sizeof(sector)) != 0)
	{
		memcpy(&machine, sector, 0x70);
		if (accounts_unseal((s_account *)&machine, &g_online_user_cipher_start) == 0)
			memset(&machine, 0, 0x6c);
	}
	kerberos_init_module(&asn_module);
	function_3cf913(this);
	references = 1;
	return 0;
}

// Ends the work on all cache files and writes them out, before the end or a restart. True if no file of friends, texts or
// content was busy.
// @retail 0x3a0a96
long c_client::client_flush_files()
{
	long idle = 1;
	if (account_file_task != 0)
		task_close(account_file_task);
	if (ticket_file_task != 0)
		task_close(ticket_file_task);
	if (services_file_task != 0)
		task_close(services_file_task);
	if (friends_file_task != 0)
	{
		task_close(friends_file_task);
		idle = 0;
	}
	if (blocked_file_task != 0)
	{
		task_close(blocked_file_task);
		idle = 0;
	}
	if (title_names != 0 && title_names->file_task != 0)
	{
		task_close(title_names->file_task);
		idle = 0;
	}
	if (content_task != 0)
	{
		if (content_started == 0)
		{
			if (content_task->file_task != 0)
			{
				task_close(content_task->file_task);
				idle = 0;
			}
			if (content_task->has_record != 0)
			{
				task_close((void *)content_task->has_record);   // retail takes this number for a task
				idle = 0;
			}
		}
		else if (content_task->file_task != 0)
		{
			task_close(content_task->file_task);
			idle = 0;
		}
	}
	for (int i = 0; i < 13; i++)
	{
		if (caches[i] != 0)
		{
			if (FAILED(cache_close(caches[i])))
			{
				c_cache_task *task = cache_get_open_task(caches[i]);
				if (task != 0 && SUCCEEDED(cache_save_and_close(caches[i], task)))
					while (task_continue(task) == 0)
						;
			}
			caches[i] = 0;
		}
	}
	return idle;
}

// The twelve digits of the serial number.
// @retail 0x3a0bc4
HRESULT c_client::console_get_serial(byte *serial)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = 0;
	dword type;
	long status = function_2d6f9c(0x100, &type, serial, 12, (dword *)&serial);
	if (status != 0)
		result = status;
	return result;
}

// Gives back what client_start has set up.
// @retail 0x3a0bfa
void c_client::client_stop()
{
	if (settings != -1)
		function_3cf8fc(settings);
	account_file_close();
	client_flush_files();
	HeapDestroy(heap);
	heap = 0;
	function_3cf913(0);
}

// Starts the network and makes the client; further calls only count.
// @retail 0x3a0c39
HRESULT __stdcall XOnlineStartup(dword *heap_size)
{
	byte network[0x190];

	while (try_lock(&g_online_client_lock) != 0)
		function_2d6426(0);
	HRESULT result = 0;
	if (function_3cd58d(0x200, network) != 0)
	{
		result = HRESULT_FROM_WIN32(GetLastError());
		if (SUCCEEDED(result))
			result = E_FAIL;
	}
	if (result == 0)
	{
		c_client *client = g_online_client;
		if (client == 0)
		{
			client = (c_client *)online_allocate(sizeof(c_client), 0x8001);
			if (client == 0)
				result = E_OUTOFMEMORY;
			else
			{
				memset(client, 0, sizeof(c_client));
				result = client->client_start(heap_size);
				if (FAILED(result))
				{
					client->client_stop();
					online_free(client, 0x8001);
					client = 0;
				}
				else
					g_online_client = client;
			}
		}
		else
			client->references++;
		if (FAILED(result))
			function_3cd688();
		else
			client->events.events_init(client);
	}
	g_online_client_lock = 0;
	return result;
}

// The last call for a client frees it.
// @retail 0x3a0d36
HRESULT __stdcall XOnlineCleanup()
{
	HRESULT result = 0;
	while (try_lock(&g_online_client_lock) != 0)
		function_2d6426(0);
	c_client *client = g_online_client;
	if (client == 0)
		result = ONLINE_NOT_STARTED;
	else
	{
		client->events.events_init(0);
		if (--client->references == 0)
		{
			client->client_stop();
			online_free(client, 0x8001);
			g_online_client = 0;
		}
		function_3cd688();
	}
	g_online_client_lock = 0;
	return result;
}

// Forgets the tickets of the services that a logon has so far.
// @retail 0x3a0eda
void c_client::logon_drop_tickets(s_logon_task *task)
{
	dword i;
	for (i = 0; i < task->ticket_count; i++)
		heap_free(task->tickets[i]);
	task->ticket_count = 0;
	for (i = 0; i < 16; i++)
		task->services[i].result = 1;
}

// @retail 0x3a0f2c
HRESULT c_client::logon_get_result(s_logon_task *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	return task->result;
}

// The result of a change of users, and one for each user.
// @retail 0x3a0f41
HRESULT c_client::logon_change_get_results(s_logon_task *task, long *results)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (results != 0)
		memcpy(results, task->user_results, sizeof(task->user_results));
	return task->result;
}

// @retail 0x3a0f6c
s_user *c_client::logon_get_users()
{
	if (this == 0)
		return 0;
	return online_users;
}

// The place of a user who is logged on himself, not as a guest; -1 = none.
// @retail 0x3a0f7a
long c_client::logon_find_user(qword id)
{
	for (dword i = 0; i < 4; i++)
		if (online_users[i].id == id && !(online_users[i].flags & GUEST_NUMBER))
			return i;
	return -1;
}

// True once a logon has come to its end and its users are known.
// @retail 0x3a0fa8
long c_client::logon_is_complete()
{
	if (this == 0)
		return 0;
	return online_users != 0;
}

// How the home router treats other consoles: 1 open, 2 moderate, 3 strict. Also 1 as long as that is not known.
// @retail 0x3a0fb8
long c_client::router_get_type()
{
	long result = NAT_OPEN;
	if (this == 0)
		return NAT_OPEN;

	union { byte bytes[4]; dword value; } address = { 0 };
	long other_service = 0;
	dword close = 0;
	for (int i = 0; i < 16; i++)
	{
		if (services[i].id == SERVICE_PROBE)
		{
			if (FAILED(services[i].result))
				return NAT_OPEN;
			address.value = services[i].address;
			close = services[i].ticket->count == 1;
		}
		else if (SUCCEEDED(services[i].result))
			other_service = 1;
	}
	// without the two services, or as long as the probe runs, the answer is "open"
	if (address.value != 0 && other_service)
	{
		switch (function_3cfbd1(address.value, close))
		{
		case 0:
		case 1:
			return NAT_OPEN;
		case 3:
			result = NAT_STRICT;
			break;
		case 2:
			result = NAT_MODERATE;
			break;
		}
	}
	else
		result = NAT_OPEN;
	return result;
}

// Writes users and services of the logon into a record for the title that is started next.
// @retail 0x3a105a
HRESULT c_client::logon_save(s_logon_record *record)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (logon == 0)
		result = ONLINE_NOT_LOGGED_ON;
	else
	{
		memset(record, 0, sizeof(*record));
		record->kind = 'L';
		record->version = 1;
		record->size = sizeof(*record);
		if (online_users != 0)
			memcpy(record->users, online_users, sizeof(record->users));
		else
			memcpy(record->users, logon->users, sizeof(record->users));
		dword *ids = record->services;   // without those that the logon adds by itself
		dword count = 0;
		for (dword i = 0; i < 16; i++)
		{
			dword id = logon->services[i].id;
			if (id != 0 && id != SERVICE_PRESENCE && id != SERVICE_FILE_NAMES)
				ids[count++] = id;
		}
	}
	return result;
}

// Closes the file that says which user was logged on when. It is not used any more then.
// @retail 0x3a10f7
void c_client::account_file_close()
{
	if (account_file_task != 0)
	{
		task_close(account_file_task);
		account_file_task = 0;
	}
	if (account_file != 0)
	{
		cache_close(account_file);
		account_file = 0;
	}
	account_file_state = CACHE_NONE;
}

// Closes the file with the tickets for users and console. It is not used any more then.
// @retail 0x3a1134
void c_client::ticket_file_close()
{
	if (ticket_file_task != 0)
	{
		task_close(ticket_file_task);
		ticket_file_task = 0;
	}
	if (ticket_file != 0)
	{
		cache_close(ticket_file);
		ticket_file = 0;
	}
	ticket_file_state = CACHE_NONE;
}

// Closes the file with the tickets of the services. It is not used any more then.
// @retail 0x3a1171
void c_client::services_file_close()
{
	if (services_file_task != 0)
	{
		task_close(services_file_task);
		services_file_task = 0;
	}
	if (services_file != 0)
	{
		cache_close(services_file);
		services_file = 0;
	}
	services_file_state = CACHE_NONE;
}
