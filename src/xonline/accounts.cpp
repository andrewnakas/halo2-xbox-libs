// Online library: the accounts of the console on the hard disk and on memory units: signed, checked and listed. accounts_list gives the
// title the list, from which it chooses who logs on; machine_account_save keeps the account of the console itself in the same form.
// Each account is an s_account that is signed, and whose key is enciphered. On the hard disk it has a sector of its own, and signature and
// cipher use a key that only this console has. On a memory unit it stands in the first block and has to work on every console: it uses keys
// that are the same everywhere.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define k_signed_size        100            // bytes of an s_account in front of its digest
#define k_place_count        8              // accounts on the hard disk
#define k_unit_account_at    0x50           // where the account stands in the first block of a memory unit
#define k_on_memory_unit     0x80000000     // s_user.options: the account is on a memory unit; the three bits below say on which one
#define k_memory_unit_bits   0xf0           // these four bits in options[3] of an s_account
#define k_port_count         4              // for controllers; each has two slots for memory units,
#define k_slots_per_port     2
#define k_second_slot_bit    16             // and the units in the second ones begin at this bit in the result of input_get_devices

extern const byte g_memory_unit_type[];
extern const byte g_online_cipher_key_tail[16], g_online_cipher_key_head[16], g_online_memory_unit_cipher_key[16], g_online_memory_unit_digest_key[16];

dword __stdcall input_get_devices(const void *type, long, long);      // which are there: a bit for each port
HRESULT __stdcall memory_unit_read_header(dword port, dword slot, void *data, dword first, dword size);

// enciphers (`encrypt` 1) or deciphers (0) the 16 bytes of a key with triple DES. The 24 bytes for the cipher are made of `master`;
// each digest has 20 bytes, so that the second one leaves 4 of the first
__forceinline void cipher_key(void *data, const void *master, const qword *vector, dword encrypt)
{
	byte table[k_triple_des_table];
	byte key[k_triple_des_key];
	qword feedback = *vector;
	XcHMAC_2d6f96(g_online_cipher_key_head, k_key_size, master, k_key_size, 0, 0, key);
	XcHMAC_2d6f96(g_online_cipher_key_tail, k_key_size, master, k_key_size, 0, 0, key + 4);
	XcDESKeyParity_36d200(key, sizeof(key));
	XcKeyTable_36d1fa(k_triple_des, table, key);
	XcBlockCryptCBC_36d1f4(k_triple_des, k_key_size, data, data, table, encrypt, &feedback);
}

// true if the texts end with a zero and nothing is set that belongs to a logon: the flags and the memory unit
__forceinline long is_clean(const s_account *account)
{
	if (account->options[3] & k_memory_unit_bits)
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

// Writes a sector of the settings. The data must fill it (k_settings_sector_size): the size is not looked at. True if it was written.
__forceinline long set_settings(long handle, dword kind, const void *data, dword size)
{
	return write_settings_sector(handle, kind, data, size);
}

// Waits until the file with the times of the last logons is open, or gives it up after an error. Then everybody counts as never
// logged on.
// @retail 0x3b0688
void c_client::accounts_wait_for_file()
{
	if (account_file_state == k_cache_opening)
	{
		HRESULT result;
		RUN_TO_END(account_file_task);
		if (FAILED(result))
			account_file_close();
		else
			account_file_state = k_cache_open;
	}
}

// Makes the record of a user from an account, with the memory unit it was found on: the value for s_user.options, or 0 for the
// hard disk.
// @retail 0x3b06bb
void c_client::accounts_put_user(const s_account *account, dword memory_unit, s_user *user)
{
	memcpy(user, account, sizeof(*account));
	user->flags = 0;
	user->result = 0;
	if (memory_unit & k_on_memory_unit)
		user->options |= memory_unit;
}

// Signs an account and enciphers its key, both in place: with the key of the console and the start value `vector` of the cipher, or
// with the fixed keys for memory units if `vector` is 0. The signature is made before the key is enciphered.
// @retail 0x3b06e4
void c_client::accounts_seal(s_account *account, const qword *vector)
{
	dword digest[5];
	if (vector != 0)
	{
		XcHMAC_2d6f96(XboxHDKey, k_key_size, account, k_signed_size, 0, 0, digest);
		cipher_key(account->key, XboxHDKey, vector, 1);
	}
	else
	{
		XcHMAC_2d6f96(g_online_memory_unit_digest_key, k_key_size, account, k_signed_size, 0, 0, digest);
		cipher_key(account->key, g_online_memory_unit_cipher_key, &g_online_user_cipher_start, 1);
	}
	account->digest[0] = digest[0];
	account->digest[1] = digest[1];
}

// Deciphers the key of an account in place and checks the signature, the way back from accounts_seal. True if the account is good; the key
// is changed in any case.
// @retail 0x3b07d9
long c_client::accounts_unseal(s_account *account, const qword *vector)
{
	dword digest[5];
	if (vector != 0)
	{
		void *data = account->key;
		cipher_key(data, XboxHDKey, vector, 0);
		XcHMAC_2d6f96(XboxHDKey, k_key_size, account, k_signed_size, 0, 0, digest);
	}
	else
	{
		cipher_key(account->key, g_online_memory_unit_cipher_key, &g_online_user_cipher_start, 0);
		XcHMAC_2d6f96(g_online_memory_unit_digest_key, k_key_size, account, k_signed_size, 0, 0, digest);
	}
	return memcmp(account->digest, digest, sizeof(account->digest)) != 0 ? 0 : is_clean(account);
}

// Adds an account to the list if it is good, the last used first; `last_used` has the times for the list. Of two copies the newer one
// stays, at the place of the first. An account that is not good is left out without an error.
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
		// those behind the place move up by one; k only for the compiler, with j alone it makes other code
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

// Lists the accounts of the console, the last used first: eight places on the hard disk, then the memory units, but not for an executable of
// the domain GSRV. `users` has room for 16. A sector that cannot be read counts as empty; the result is always 0 once the library is started.
// @retail 0x3b0a87
HRESULT c_client::accounts_list(s_user *users, dword *count)
{
	byte data[k_settings_sector_size];
	qword last_used[k_most_accounts];
	s_account_place places[k_place_count];
	dword i, j;
	if (this == 0)
		return k_online_not_started;
	memset(users, 0, k_most_accounts * sizeof(s_user));
	*count = 0;
	accounts_wait_for_file();
	if (get_settings(settings, SETTINGS_FIRST(this) + k_settings_places, data, sizeof(data)) == 0)
		memset(data, 0, sizeof(data));
	memcpy(places, data, sizeof(places));
	for (i = 0; i < k_place_count; i++)
	{
		if (places[i].used != 0)
		{
			if (get_settings(settings, SETTINGS_FIRST(this) + i + k_settings_accounts, data, sizeof(data)) == 0)
				memset(data, 0, sizeof(data));
			accounts_add((s_account *)data, &places[i].vector, 0, last_used, users, count);
		}
	}
	if (domain_letters[0] != k_domain_gsrv)
	{
		dword present = input_get_devices(g_memory_unit_type, 0, 0);
		for (i = 0; i < k_port_count; i++)
			for (j = 0; j < k_slots_per_port; j++)
				if (present & (1 << (i + j * k_second_slot_bit)))
					// memory_unit_read_header returns an error of Win32, a positive number, so a failure passes this test as in the
					// original; accounts_unseal, which accounts_add calls first, is what keeps such data out
					if (SUCCEEDED(memory_unit_read_header(i, j, data, k_unit_account_at, sizeof(s_account))))
						// the top four bits: 1 = on a memory unit, two for the port, one for the slot
						accounts_add((s_account *)data, 0, (((i | 0xfffffffc) << 1) | j) << 28, last_used, users, count);
	}
	return 0;
}

// Writes the account of the console, signed and enciphered, and the console's country into the settings. The rest of the sector stays as it
// was, or becomes zeros if the sector cannot be read. True if it was written.
// @retail 0x3b0c03
long c_client::machine_account_save()
{
	byte account[k_settings_sector_size];    // its first part is the data of the machine
	if (get_settings(settings, SETTINGS_FIRST(this) + k_settings_machine, account, sizeof(account)) == 0)
		memset(account, 0, sizeof(account));
	memcpy(account, &machine, k_machine_and_country);
	accounts_seal((s_account *)account, &g_online_user_cipher_start);
	return set_settings(settings, SETTINGS_FIRST(this) + k_settings_machine, account, sizeof(account)) != 0;
}
