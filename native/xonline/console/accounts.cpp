// Puts accounts on the hard disk of the made-up console. On a real one the program for the settings of the console has done that before a game starts. The
// names and keys are made up, and so are the servers that know them (native/xonline/tests/online_world.py).
#include "xonline_lib.h"
#include "accounts.h"

extern c_client *g_online_client;                      // src/xonline/client.cpp

// As that program does it, the account is signed, and its key enciphered.
void put_account(dword place, dword id, const char *name, const char *key)
{
	c_client *online = g_online_client;
	byte sector[k_settings_sector_size];
	s_account_place places[8];
	s_account account;
	memset(&account, 0, sizeof(account));
	account.id = id;
	strcpy(account.name, name);
	strcpy(account.domain, "names.example");
	strcpy(account.realm, "TICKETS.EXAMPLE");
	memcpy(account.key, key, sizeof(account.key));
	if (get_settings(online->settings, SETTINGS_FIRST(online) + k_settings_places, sector, sizeof(sector)) == 0)
		memset(sector, 0, sizeof(sector));
	memcpy(places, sector, sizeof(places));
	places[place].used = 1;
	places[place].vector = 0x0101010101010101LL * (place + 1);
	online->accounts_seal(&account, &places[place].vector);
	memcpy(sector, places, sizeof(places));
	write_settings_sector(online->settings, SETTINGS_FIRST(online) + k_settings_places, sector, sizeof(sector));
	memset(sector, 0, sizeof(sector));
	memcpy(sector, &account, sizeof(account));
	write_settings_sector(online->settings, SETTINGS_FIRST(online) + k_settings_accounts + place, sector, sizeof(sector));
}
