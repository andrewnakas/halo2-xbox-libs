// Online library: the accounts of the console on the hard disk and on memory units: signed, checked and listed.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern const byte g_memory_unit_type[];
extern const byte g_online_cipher_key_tail[16], g_online_cipher_key_head[16], g_online_memory_unit_cipher_key[16], g_online_memory_unit_digest_key[16];

dword __stdcall input_get_devices(const void *type, long, long);
HRESULT __stdcall memory_unit_read_header(dword port, dword slot, void *data, dword first, dword size);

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

long __stdcall write_settings_sector(long, dword, const void *, dword size);

__forceinline long set_settings(long handle, dword kind, const void *data, dword size)
{
	return write_settings_sector(handle, kind, data, size);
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
					// memory_unit_read_header returns an error of Win32, a positive number, so a failure passes this test as in the original;
					// accounts_unseal, which accounts_add calls first, is what keeps such data out
					if (SUCCEEDED(memory_unit_read_header(i, j, data, 0x50, sizeof(s_account))))
						accounts_add((s_account *)data, 0, (((i | 0xfffffffc) << 1) | j) << 28, last_used, users, count);
	}
	return 0;
}

// Puts the data of the machine in front of the machine account in the settings, encrypts it and writes it back. True if it was
// written.
// @retail 0x3b0c03
long c_client::machine_account_save()
{
	byte account[0x1ec];          // its first part is the data of the machine
	if (get_settings(settings, (domain_letters[0] == DOMAIN_GSRV ? 12 : 0) + 1, account, sizeof(account)) == 0)
		memset(account, 0, sizeof(account));
	memcpy(account, &machine, sizeof(machine) + 4);     // and the country
	accounts_seal((s_account *)account, &g_online_user_cipher_start);
	return set_settings(settings, (domain_letters[0] == DOMAIN_GSRV ? 12 : 0) + 1, account, sizeof(account)) != 0;
}
