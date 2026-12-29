// The two public numbers of the key exchange (Diffie-Hellman), for the network library (src/xnet/keys.cpp) and the online library:
// the prime is the one of RFC 2409, "First Oakley Group", and the base is 2.
//
// Both sides send base^private modulo the prime, and each raises the number of the other side to its own private one. Both get the same
// result, which nobody can work out from what was sent. All numbers have 96 bytes, the lowest one first.
#pragma once
#include "xl.h"
#include "cipher_sizes.h"

extern const dword g_exchange_prime[k_exchange_size / sizeof(dword)];
extern const byte g_exchange_base[k_exchange_size];
