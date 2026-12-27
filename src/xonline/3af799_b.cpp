// Online library: the calls through the two pointers of a task, and the accounts of the console: signed, checked and listed,
// the last used first. Another source file than 3af799.cpp: nothing here is inlined there.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include <xboxkrnl/xboxkrnl.h>

typedef const unsigned short *text_t;

extern "C"
{
	int __stdcall XLaunchNewImageA(const char *path, void *data);
	long __stdcall XWriteTitleInfoNoReboot(const char *path, const char *d_drive, long with_d_drive, dword type, dword title_id, void *data);
	dword __stdcall XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, dword type, dword title_id, void *data);
	HRESULT __stdcall XapipUpdateDetectAndVerify(const char *name, dword title_id, dword version, dword);
	void __stdcall XapipUpdateDashIfNecessary(void *data);
	void __stdcall XapipUpdateGetCurrentDDriveMapping(char *d_drive, dword size);
	void __stdcall XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path);
}

// ---- the running executable, always mapped at 0x10000, and the processor block behind fs

#define EXECUTABLE ((s_executable *)0x10000)

__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

__forceinline void tell_monitor_reboot()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(2, 0);
}

#pragma pack(push, 4)

#pragma pack(push, 1)

struct s_teams_answer             // the teams of a user
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	dword user;                   // 0x8
	byte unknown_0c[0x20 - 0xc];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	word data_size;               // 0x2e; then the numbers of the teams and the data
};
#pragma pack(pop)

extern const byte g_memory_unit_type[];
extern const char g_online_partition2_path[];  // "\\Device\\Harddisk0\\Partition2\\"
extern const char g_online_update_path_format[];  // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"
extern const qword g_online_user_cipher_start;
extern const byte g_online_cipher_key_tail[16], g_online_cipher_key_head[16], g_online_memory_unit_cipher_key[16], g_online_memory_unit_digest_key[16];
extern s_service_name g_online_query_service;

dword __stdcall input_get_devices(const void *type, long, long);
HRESULT __stdcall memory_unit_read_header(dword port, dword slot, void *data, dword first, dword size);

#define ONLINE_NOT_STARTED       0x80150005   // the library is not started
#define DOMAIN_GSRV 'VRSG'                     // the text "GSRV" in memory; such an executable has its accounts in other places

// Clears the head of a task.
// @retail 0x3b064a
void c_client::task_init(void *task)
{
	memset(task, 0, sizeof(s_task) - sizeof(long));   // all but the state
}

// Does nothing.
// @retail 0x3b0658
void c_client::task_no_op(long)
{
}

// Lets a task do its next step: 0 while it runs, an error or a success code at the end.
// @retail 0x3b065b
HRESULT c_client::task_continue(void *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	return (this->*((s_task *)task)->run)((s_task *)task);
}

// Ends a task and frees what it has.
// @retail 0x3b0670
HRESULT c_client::task_close(void *task)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	(this->*((s_task *)task)->cleanup)((s_task *)task);
	return 0;
}

// Waits until the file with the times of the last logons is open, or gives it up after an error.
// @retail 0x3b0688
void c_client::accounts_wait_for_file()
{
	if (account_file_state == 1)
	{
		HRESULT result;
		do
			result = task_continue(account_file_task);
		while (result == 0);
		if (FAILED(result))
			account_file_close();
		else
			account_file_state = 2;
	}
}

// Makes the record of a user from an account, with the memory unit it was found on.
// @retail 0x3b06bb
void c_client::accounts_put_user(const s_account *account, dword memory_unit, s_user *user)
{
	memcpy(user, account, sizeof(*account));
	user->flags = 0;
	user->result = 0;
	if (memory_unit & 0x80000000)
		user->options |= memory_unit;
}

// the key and the start value come from the console, or are fixed ones for accounts that move with a memory unit
__forceinline void cipher_key(void *data, const void *master, const qword *vector, dword encrypt)
{
	byte table[0x180];
	byte key[24];
	qword feedback = *vector;
	function_2d6f96(g_online_cipher_key_head, 16, master, 16, 0, 0, key);
	function_2d6f96(g_online_cipher_key_tail, 16, master, 16, 0, 0, key + 4);
	function_36d200(key, sizeof(key));
	function_36d1fa(1, table, key);
	function_36d1f4(1, 16, data, data, table, encrypt, &feedback);
}

// Signs an account and enciphers its key: with the key of the console, or with fixed keys if there is no start value.
// @retail 0x3b06e4
void c_client::accounts_seal(s_account *account, const qword *vector)
{
	dword digest[5];
	if (vector != 0)
	{
		function_2d6f96(XboxHDKey, 16, account, 100, 0, 0, digest);
		cipher_key(account->key, XboxHDKey, vector, 1);
	}
	else
	{
		function_2d6f96(g_online_memory_unit_digest_key, 16, account, 100, 0, 0, digest);
		cipher_key(account->key, g_online_memory_unit_cipher_key, &g_online_user_cipher_start, 1);
	}
	account->digest[0] = digest[0];
	account->digest[1] = digest[1];
}

__forceinline long is_clean(const s_account *account)
{
	if (account->options[3] & 0xf0)
		return 0;
	if (account->flags != 0)
		return 0;
	if (account->name[15] != 0)
		return 0;
	if (account->domain[19] != 0)
		return 0;
	return account->realm[23] == 0;
}

// Deciphers the key of an account and checks the signature; true if the account is good.
// @retail 0x3b07d9
long c_client::accounts_unseal(s_account *account, const qword *vector)
{
	dword digest[5];
	if (vector != 0)
	{
		void *data = account->key;
		cipher_key(data, XboxHDKey, vector, 0);
		function_2d6f96(XboxHDKey, 16, account, 100, 0, 0, digest);
	}
	else
	{
		cipher_key(account->key, g_online_memory_unit_cipher_key, &g_online_user_cipher_start, 0);
		function_2d6f96(g_online_memory_unit_digest_key, 16, account, 100, 0, 0, digest);
	}
	return memcmp(account->digest, digest, 8) != 0 ? 0 : is_clean(account);
}

// Adds an account to the list if it is good, the last used first. Of two copies the newer one stays.
// @retail 0x3b094c
void c_client::accounts_add(s_account *account, const qword *vector, dword memory_unit, qword *last_used, s_user *users, dword *count)
{
	if (accounts_unseal(account, vector))
	{
		dword i, j;
		s_account_record record;
		memset(&record, 0, sizeof(record));
		if (account_file != 0)
		{
			s_query query;
			memset(&query, 0, sizeof(query));
			record.id = account->id;
			query.key = &record;
			cache_find(account_file, &query);
		}
		for (i = 0; i < *count; i++)
		{
			if (users[i].id == account->id)
			{
				if (users[i].time < account->time)
					accounts_put_user(account, memory_unit, &users[i]);
				return;
			}
		}
		for (i = 0; i < *count; i++)
			if (last_used[i] < record.last_used)
				break;
		for (j = *count; j > i; j--)
		{
			dword k = j - i;
			users[i + k] = users[i + k - 1];
			last_used[i + k] = last_used[i + k - 1];
		}
		accounts_put_user(account, memory_unit, &users[i]);
		last_used[i] = record.last_used;
		(*count)++;
	}
}

__forceinline long get_settings(long handle, dword kind, void *data, dword size)
{
	return function_3cf9d6(handle, kind, data, size);
}

// Lists the accounts of the console: eight places on the hard disk, then the memory units.
// @retail 0x3b0a87
HRESULT c_client::accounts_list(s_user *users, dword *count)
{
	byte data[0x1ec];
	qword last_used[16];
	s_account_place places[8];
	dword i, j;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	memset(users, 0, 16 * sizeof(s_user));
	*count = 0;
	accounts_wait_for_file();
	if (get_settings(settings, (domain_letters[0] == DOMAIN_GSRV ? 12 : 0) + 3, data, sizeof(data)) == 0)
		memset(data, 0, sizeof(data));
	memcpy(places, data, sizeof(places));
	for (i = 0; i < 8; i++)
	{
		if (places[i].used != 0)
		{
			if (get_settings(settings, (domain_letters[0] == DOMAIN_GSRV ? 12 : 0) + i + 4, data, sizeof(data)) == 0)
				memset(data, 0, sizeof(data));
			accounts_add((s_account *)data, &places[i].vector, 0, last_used, users, count);
		}
	}
	if (domain_letters[0] != DOMAIN_GSRV)
	{
		dword present = input_get_devices(g_memory_unit_type, 0, 0);
		for (i = 0; i < 4; i++)
			for (j = 0; j < 2; j++)
				if (present & (1 << (i + j * 16)))
					if (SUCCEEDED(memory_unit_read_header(i, j, data, 0x50, sizeof(s_account))))
						accounts_add((s_account *)data, 0, (((i | 0xfffffffc) << 1) | j) << 28, last_used, users, count);
	}
	return 0;
}
