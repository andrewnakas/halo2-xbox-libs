// Online library: the client, the one object that everything belongs to. XOnlineStartup makes it and starts the network, XOnlineCleanup
// frees it; both are called by the title. In between stand what they need, closing of the cache files, and small questions about the
// logon that the title and other files ask: its result, its users, the kind of router. The logon itself is in logon_start.cpp.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	void *__stdcall HeapCreate(dword, dword, dword);
	int __stdcall HeapDestroy(void *);
}

// The kinds of router, seen from other consoles; the title gets these numbers
#define k_nat_open                       1
#define k_nat_moderate                   2           // the second server did not answer
#define k_nat_strict                     3           // a new port for each target

#define k_heap_size                      0x20000     // bytes: the most for the library's own heap, if the title gives no size
#define k_heap_start_size                0x1000      // what it has at once
#define k_factory_serial_number          0x100       // XC_FACTORY_SERIAL_NUMBER

#define k_sockets_version                0x200       // for WSAStartup
#define k_sockets_description_size       0x190       // bytes of what it tells about the sockets, the WSADATA of Win32

extern long g_online_client_lock;      // 0 = free
extern const char *const g_online_ticket_server_names[k_ticket_server_count];

void __stdcall Sleep(dword milliseconds);    // sleeps; 0 lets others run
long __stdcall WSAStartup(dword version, void *);
void __stdcall WSACleanup();
long __stdcall open_settings_disk();
void __stdcall close_settings_disk(long);

// Gives the number of the console's account: out[0] is the low half, out[1] the high one, both 0 before the console has an account. Returns 0,
// or k_online_not_started without a client.
// @retail 0x3a08e5
HRESULT c_client::console_get_id(dword *out)
{
	if (this == 0)
		return k_online_not_started;
	out[0] = machine.id_low;
	out[1] = machine.id_high;
	return 0;
}

// Sets up the client: heap, title, names of the ticket servers, the saved account of the console, the file with the users of
// earlier logons. Fails with E_OUTOFMEMORY without a heap and with E_FAIL if the disk cannot be opened; what is set up by then is
// left to client_stop. The rest may be missing: without the file nobody counts as logged on before, without a good account the console
// asks for one at the logon. `heap_size` in bytes; no pointer or 0 = k_heap_size.
// @retail 0x3a0904
HRESULT c_client::client_start(dword *heap_size)
{
	byte sector[k_settings_sector_size];

	if (heap_size != 0 && *heap_size != 0)
		heap = HeapCreate(0, k_heap_start_size, *heap_size);
	else
		heap = HeapCreate(0, k_heap_start_size, k_heap_size);
	if (heap == 0)
		return E_OUTOFMEMORY;

	s_certificate *certificate = RUNNING_CERTIFICATE;
	title_id = certificate->title_id;
	title_version = certificate->version;
	title_region = certificate->region;
	if (certificate->domain != 0)
		domain_letters[0] = certificate->domain;
	memcpy(serial, "999999999999", k_serial_size);
	storage_title_id = title_id;
	team_title.value = 0;
	message_title_id = title_id;
	title_count = 0;
	for (dword i = 0; i < k_ticket_server_count; i++)
		online_print(servers[i].name, sizeof(servers[i].name), g_online_ticket_server_names[i], domain[0] == 0 ? "" : ".", domain);

	settings = open_settings_disk();
	if (settings == -1)
		return E_FAIL;
	if (FAILED(cache_open(k_cache_kind_logons, 0, 0, 0, &account_file, &account_file_task)))
		account_file_close();
	else
		account_file_state = k_cache_opening;
	if (get_settings(settings, SETTINGS_FIRST(this) + k_settings_machine, sector, sizeof(sector)) != 0)
	{
		memcpy(&machine, sector, k_machine_and_country);
		if (accounts_unseal((s_account *)&machine, &g_online_user_cipher_start) == 0)
			memset(&machine, 0, sizeof(machine));      // the country stays
	}
	kerberos_init_module(&asn_module);
	network_set_client(this);
	references = 1;
	return 0;
}

// Ends the tasks of all cache files and closes the files, before the library ends or another program starts. Waits for the disk; a file that
// still counts as busy is saved first, as far as that works. Errors are not reported, and the pointers to the closed tasks stay. True if
// there was no task, at work or not, for the files with friends, blocked users, names of titles or new content; nobody looks at that.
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
				task_close((void *)content_task->has_record);   // as in the original, which takes this truth value for a task
				idle = 0;
			}
		}
		else if (content_task->file_task != 0)
		{
			task_close(content_task->file_task);
			idle = 0;
		}
	}
	for (int i = 0; i < k_cache_kind_count; i++)
	{
		if (caches[i] != 0)
		{
			if (FAILED(cache_close(caches[i])))
			{
				// a task was at work on it: the task that has opened the file saves and closes it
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

// Gives the twelve digits of the serial number, without a zero behind them. The result is 0 or the status of the kernel.
// @retail 0x3a0bc4
HRESULT c_client::console_get_serial(byte *serial)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result = 0;
	dword type;
	// the size of the result is not needed: it goes over the parameter
	long status = ExQueryNonVolatileSetting_2d6f9c(k_factory_serial_number, &type, serial, k_serial_size, (dword *)&serial);
	if (status != 0)
		result = status;
	return result;
}

// Gives back what client_start has set up, also if it had not come to its end. The client itself is freed by the caller. As in the
// original, without a heap `settings` is still 0 here and not -1, and 0 is closed as if it were a disk.
// @retail 0x3a0bfa
void c_client::client_stop()
{
	if (settings != -1)
		close_settings_disk(settings);
	account_file_close();
	client_flush_files();
	HeapDestroy(heap);
	heap = 0;
	network_set_client(0);
}

// Starts the sockets and makes the client. Each further call starts the sockets once more and counts one more user of the same client. Every
// call that succeeds needs an XOnlineCleanup of its own, and makes all news about messages count as new again (events_init). `heap_size` as in
// client_start, whose error comes back if it fails; or E_OUTOFMEMORY, or the error of the sockets. A call that fails leaves nothing behind.
// @retail 0x3a0c39
HRESULT __stdcall XOnlineStartup(dword *heap_size)
{
	byte description[k_sockets_description_size];      // nobody looks at it

	while (try_lock(&g_online_client_lock) != 0)
		Sleep(0);
	HRESULT result = 0;
	if (WSAStartup(k_sockets_version, description) != 0)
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
			client = (c_client *)online_allocate(sizeof(c_client), k_client_tag);
			if (client == 0)
				result = E_OUTOFMEMORY;
			else
			{
				memset(client, 0, sizeof(c_client));
				result = client->client_start(heap_size);
				if (FAILED(result))
				{
					client->client_stop();
					online_free(client, k_client_tag);
					client = 0;
				}
				else
					g_online_client = client;
			}
		}
		else
			client->references++;
		if (FAILED(result))
			WSACleanup();
		else
			client->events.events_init(client);
	}
	g_online_client_lock = 0;
	return result;
}

// The other side of XOnlineStartup: the last call frees the client. k_online_not_started if there is none. As in the original every call,
// not only the last one, takes the pointer to the client out of `events`, though a client with open calls still uses it there.
// @retail 0x3a0d36
HRESULT __stdcall XOnlineCleanup()
{
	HRESULT result = 0;
	while (try_lock(&g_online_client_lock) != 0)
		Sleep(0);
	c_client *client = g_online_client;
	if (client == 0)
		result = k_online_not_started;
	else
	{
		client->events.events_init(0);
		if (--client->references == 0)
		{
			client->client_stop();
			online_free(client, k_client_tag);
			g_online_client = 0;
		}
		WSACleanup();
	}
	g_online_client_lock = 0;
	return result;
}

// Frees the tickets for services that a logon has so far; all its services have to be asked for again.
// @retail 0x3a0eda
void c_client::logon_drop_tickets(s_logon_task *task)
{
	dword i;
	for (i = 0; i < task->ticket_count; i++)
		heap_free(task->tickets[i]);
	task->ticket_count = 0;
	for (i = 0; i < k_service_places; i++)
		task->services[i].result = k_service_pending;
}

// The result of the logon as the title sees it: 0 while it runs, then k_online_logged_on or an error. It can still become an error later,
// when the connection is lost.
// @retail 0x3a0f2c
HRESULT c_client::logon_get_result(s_logon_task *task)
{
	if (this == 0)
		return k_online_not_started;
	return task->result;
}

// The result of a change of users, and one for each user if `results`, with four places, is not 0. 0 or k_online_users_changing while it
// runs, then k_online_users_changed or an error.
// @retail 0x3a0f41
HRESULT c_client::logon_change_get_results(s_logon_task *task, long *results)
{
	if (this == 0)
		return k_online_not_started;
	if (results != 0)
		memcpy(results, task->user_results, sizeof(task->user_results));
	return task->result;
}

// The four places of the users who are logged on; 0 as long as no logon has come to its end. They stay when the connection is lost, until the
// task of the logon is closed.
// @retail 0x3a0f6c
s_user *c_client::logon_get_users()
{
	if (this == 0)
		return 0;
	return online_users;
}

// The place of the user with this account; a guest with the same account does not count. -1 = none. A logon must stand: that is not checked.
// @retail 0x3a0f7a
long c_client::logon_find_user(qword id)
{
	for (dword i = 0; i < k_most_users; i++)
		if (online_users[i].id == id && !(online_users[i].flags & k_guest_number))
			return i;
	return -1;
}

// True if a logon has come to its end, so that its users are known; also if its connection is lost since.
// @retail 0x3a0fa8
long c_client::logon_is_complete()
{
	if (this == 0)
		return 0;
	return online_users != 0;
}

// How the home router treats other consoles, k_nat_... Also k_nat_open as long as that is not known.
// @retail 0x3a0fb8
long c_client::router_get_type()
{
	long result = k_nat_open;
	if (this == 0)
		return k_nat_open;

	union { byte bytes[4]; dword value; } address = { 0 };
	long other_service = 0;
	dword close = 0;
	for (int i = 0; i < k_service_places; i++)
	{
		if (services[i].id == k_service_probe)
		{
			if (FAILED(services[i].result))
				return k_nat_open;
			address.value = services[i].address;
			close = services[i].ticket->count == 1;    // nothing else needs the connection to this server
		}
		else if (SUCCEEDED(services[i].result))
			other_service = 1;
	}
	// without the two services, or as long as the probe runs, the answer is "open"
	if (address.value != 0 && other_service)
	{
		switch (network_test_router(address.value, close))
		{
		case k_router_test_no_router:
		case k_router_test_open:
			return k_nat_open;
		case k_router_test_many_ports:
			result = k_nat_strict;
			break;
		case k_router_test_silent:
			result = k_nat_moderate;
			break;
		}
	}
	else
		result = k_nat_open;
	return result;
}

// Writes users and services of the logon into a record for the title that is started next. k_online_not_logged_on if there is no logon;
// one that still runs is enough.
// @retail 0x3a105a
HRESULT c_client::logon_save(s_logon_record *record)
{
	HRESULT result = 0;
	if (this == 0)
		return k_online_not_started;
	if (logon == 0)
		result = k_online_not_logged_on;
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
		dword *ids = record->services;   // without two of those that the logon adds by itself
		dword count = 0;
		for (dword i = 0; i < k_service_places; i++)
		{
			dword id = logon->services[i].id;
			if (id != 0 && id != k_service_presence && id != k_service_file_names)
				ids[count++] = id;
		}
	}
	return result;
}

// closes a cache file, after the task that has opened it. A macro, since with a function the compiler makes other code
#define CLOSE_CACHE_FILE(task, file, state) \
	if (task != 0) \
	{ \
		task_close(task); \
		task = 0; \
	} \
	if (file != 0) \
	{ \
		cache_close(file); \
		file = 0; \
	} \
	state = k_cache_none;

// Closes the file that says which user was logged on when. It is not used any more then.
// @retail 0x3a10f7
void c_client::account_file_close()
{
	CLOSE_CACHE_FILE(account_file_task, account_file, account_file_state);
}

// Closes the file with the tickets for users and console. It is not used any more then.
// @retail 0x3a1134
void c_client::ticket_file_close()
{
	CLOSE_CACHE_FILE(ticket_file_task, ticket_file, ticket_file_state);
}

// Closes the file with the tickets of the services. It is not used any more then.
// @retail 0x3a1171
void c_client::services_file_close()
{
	CLOSE_CACHE_FILE(services_file_task, services_file, services_file_state);
}
