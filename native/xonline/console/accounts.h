// The accounts of players on the hard disk of a made-up console.
#pragma once
#include "xl.h"

// Puts an account into one of the eight places, 0 to 7. id: the number of the player at the service; key: 16 bytes, with which the player proves who that is.
// The library must have been started, because it knows where the accounts are and how they are signed.
void put_account(dword place, dword id, const char *name, const char *key);
