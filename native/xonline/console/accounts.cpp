// Puts accounts on the hard disk of the made-up console, and on memory units. On a real one the program for the settings of the console has done that before a
// game starts. The names and keys are made up, and so are the servers that know them (native/xonline/tests/online_world.py).
#include "xonline_lib.h"
#include "accounts.h"
#include "basics.h"

struct s_device_type;

extern c_client *g_online_client;                      // src/xonline/client.cpp

// The account of a player in the form in which it is stored, still without a signature.
static s_account make_account(dword id, const char *name, const char *key)
{
	s_account account;
	memset(&account, 0, sizeof(account));
	account.id = id;
	strcpy(account.name, name);
	strcpy(account.domain, "names.example");
	strcpy(account.realm, "TICKETS.EXAMPLE");
	memcpy(account.key, key, sizeof(account.key));
	return account;
}

// As that program does it, the account is signed, and its key enciphered.
void put_account(dword place, dword id, const char *name, const char *key)
{
	c_client *online = g_online_client;
	byte sector[k_settings_sector_size];
	s_account_place places[8];
	s_account account = make_account(id, name, key);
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

// ---- memory units

static s_account g_units[4];           // the account on the unit in the first socket of the gamepad at each port
static dword g_unit_ports;             // a bit for each port where there is one

void put_account_on_unit(dword port, dword id, const char *name, const char *key, dword date)
{
	g_units[port] = make_account(id, name, key);
	g_units[port].time = date;
	g_online_client->accounts_seal(&g_units[port], 0);
	g_unit_ports |= 1 << port;
}

// Of src/xpp: which ports have a device of this kind. The online library only asks for memory units.
dword __stdcall input_get_devices(s_device_type *, dword *, dword *) { return g_unit_ports; }

// Of src/xpp: reads a part of the first page of a memory unit. The online library only reads the account.
dword __stdcall memory_unit_read_header(dword port, dword socket, void *out, dword, dword size)
{
	if (socket != 0 || size != sizeof(s_account))
		stop_with("this is not on a memory unit", port);
	memcpy(out, &g_units[port], size);
	return 0;
}
