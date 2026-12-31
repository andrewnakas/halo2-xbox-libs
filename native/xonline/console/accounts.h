// The accounts of players on the hard disk of a made-up console, and on memory units.
#pragma once
#include "xl.h"

// Puts an account into one of the eight places, 0 to 7. id: the number of the player at the service; key: 16 bytes, with which the player proves who that is.
// The library must have been started, because it knows where the accounts are and how they are signed.
void put_account(dword place, dword id, const char *name, const char *key);
// The same on a memory unit in the gamepad at a port, 0 to 3. date: of the account; of two with the same number the newer one counts.
void put_account_on_unit(dword port, dword id, const char *name, const char *key, dword date);
