// Keys: those that the program adds, and what is made from them for the cipher and the digests. Begin with add_key for the table
// of keys, and with channel_derive_keys for the keys of a channel.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

// The key exchange (Diffie-Hellman): both sides send base^private modulo the prime, and each raises the number of the other side
// to its own private one. Both get the same result, which nobody can work out from what was sent. All numbers have 96 bytes, the
// lowest one first.
extern const dword g_exchange_prime[k_number_size / sizeof(dword)];
extern const byte g_exchange_base[k_number_size];    // 2: a 2, then zeros

// The side that has asked for the channel, the initiator, sends with the first keys and receives with the second ones.
__forceinline byte *first_keys(s_channel *channel, long initiator) { return initiator ? channel->send.hash_key : channel->receive.hash_key; }
__forceinline byte *second_keys(s_channel *channel, long initiator) { return initiator ? channel->receive.hash_key : channel->send.hash_key; }

// Makes the keys of both directions and the start values of the cipher from five digests of 20 bytes. Two of them, one behind the
// other, fill the 40 bytes of each direction: 16 for the hash key, 24 for the cipher key. The fifth one gives the start values
// (`vectors`). All digests are over the seed, whose first byte grows by one from digest to digest, and the random numbers of both
// sides. `out`: first_keys.
__forceinline void make_channel_keys(s_channel *channel, const void *key, dword key_size, byte *seed, dword seed_size, long initiator, byte *out, byte *vectors)
{
	for (long i = 0; i < 5; i++)
	{
		XcHMAC_2d6f96(key, key_size, seed, seed_size, &channel->nonce, sizeof(channel->nonce) + sizeof(channel->remote_nonce), out);
		out += k_digest_size;
		++*seed;
		if (i == 3)
			out = vectors;
		else if (i & 1)
			out = second_keys(channel, initiator);
	}
}

// Sets the parity bits that DES wants in the cipher keys of both directions, and gives each direction its start value.
__forceinline void finish_channel_keys(s_channel *channel, long initiator, const byte *vectors)
{
	XcDESKeyParity_36d200(channel->send.cipher_key, sizeof(channel->send.cipher_key));
	XcDESKeyParity_36d200(channel->receive.cipher_key, sizeof(channel->receive.cipher_key));
	channel->send.vector = *(s_block8 *)(initiator ? vectors : vectors + sizeof(s_block8));
	channel->receive.vector = *(s_block8 *)(initiator ? vectors + sizeof(s_block8) : vectors);
}

// Makes a new random key for the local network, with its id. Always returns 0.
// @retail 0x3d0a95
long c_stack::make_key(s_block8 *id, void *key)
{
	random_bytes(id, sizeof(*id));
	random_bytes(key, k_key_size);
	*(byte *)id &= 0xf;           // the kind in the high bits: k_key_local
	return 0;
}

// Adds a key, and for one of the local network also the pair of numbers for the key exchange (Diffie-Hellman). Returns 0,
// WSAEINVAL if the id is of no known kind, WSAEALREADY if the key is there already, or WSAENOMORE if the table is full.
// @retail 0x3d127f
long c_stack::add_key(const s_block8 *id, const void *secret)
{
	byte private_number[k_number_size];
	byte public_number[k_number_size];
	byte type = KEY_KIND(id);
	if (type != k_key_local && type != k_key_online && type != k_key_direct)
		return WSAEINVAL;
	if (type != k_key_online && type != k_key_direct)
	{
		random_bytes(private_number, sizeof(private_number));
		XcModExp_36d206(public_number, g_exchange_base, private_number, g_exchange_prime, sizeof(private_number) / sizeof(dword));
	}
	long result;
	s_irql irql;
	irql.raise();
	if (key_find(id) != 0)
		result = WSAEALREADY;
	else if (security_key_count == parameters.max_security_keys)
		result = WSAENOMORE;
	else
	{
		s_security_key *entry = &security_keys[security_key_count];
		security_key_count++;
		entry->id = *id;
		key_derive(id, secret, entry->key, sizeof(entry->key), entry->cipher_key, sizeof(entry->cipher_key));
		// only a key of the local network has these two; for the others, what happens to stand on the stack is copied
		memcpy(entry->private_number, private_number, sizeof(private_number));
		memcpy(entry->public_number, public_number, sizeof(public_number));
		entry->listener = 0;
		result = 0;
	}
	irql.lower();
	return result;
}

// Removes a key, its listener and the channels to consoles that use it. The last key of the table takes its place. Channels to
// servers whose key the program knows are left out: their s_channel::direct_key still points to the same place in the table, and
// so to another key. Returns 0, or WSAEINVAL if there is no such key.
// @retail 0x3d35d5
long c_stack::remove_key(const s_block8 *id)
{
	long result;
	s_irql irql;
	irql.raise();
	s_security_key *key = key_find(id);
	if (key == 0)
		result = WSAEINVAL;
	else
	{
		listener_free(key->listener);
		key->listener = 0;
		dword count = parameters.max_channels;
		security_key_count--;
		s_security_key *last = &security_keys[security_key_count];
		s_channel *channel = channels;
		*key = *last;
		for (; count > 0; count--)
		{
			if (channel->state != k_channel_free)
			{
				if (channel->key == key)
					channel_free(channel, k_close_by_program);
				else if (channel->key == last)
					channel->key = key;
			}
			channel++;
		}
		result = 0;
	}
	irql.lower();
	return result;
}

// Finds the entry of a key. Returns 0 if there is none.
// @retail 0x3d0abc
s_security_key *c_stack::key_find(const s_block8 *id)
{
	s_security_key *entry = security_keys;
	dword count = security_key_count;
	while (count > 0)
	{
		count--;
		if (memcmp(&entry->id, id, sizeof(entry->id)) == 0)
			return entry;
		entry++;
	}
	return 0;
}

// Makes from the secret of a key what is used in its messages: one part for the digest, one for the cipher. For a key of the
// local network, the secret alone is not enough: the key that all consoles with this program have (c_stack::key) goes in, too.
// @retail 0x3d0aef
void c_stack::key_derive(const s_block8 *id, const void *secret, void *hash_key, dword hash_size, void *cipher_key, dword cipher_size)
{
	s_block8 changed = *id;
	const void *master = key;
	if (KEY_KIND(id))
		master = secret;
	byte digest[2 * k_digest_size];
	XcHMAC_2d6f96(master, k_key_size, &changed, sizeof(changed), secret, k_key_size, digest);
	++*(byte *)&changed;
	XcHMAC_2d6f96(master, k_key_size, &changed, sizeof(changed), secret, k_key_size, digest + k_digest_size);
	memcpy(hash_key, digest, hash_size);
	memcpy(cipher_key, digest + hash_size, cipher_size);
	XcDESKeyParity_36d200(cipher_key, cipher_size);
}

// True for a public number of the key exchange that would give the secret away: 0, 1, the prime minus one, and all above it.
// @retail 0x3d00de
long __stdcall is_weak_number(const byte *number)
{
	if (number[0] <= 1 && memcmp(number + 1, g_exchange_base + 1, k_number_size - 1) == 0)
		return 1;
	const dword *prime = &g_exchange_prime[k_number_size / sizeof(dword) - 1];
	const dword *part = (const dword *)number + k_number_size / sizeof(dword) - 1;
	for (; prime > g_exchange_prime; prime--, part--)
		if (*prime != *part)
			return *prime < *part;
	return *part >= *prime - 1;
}

// Makes the keys of both directions of a channel to a console or to a server of the online service. The seed is the result of the
// key exchange or, for a k_channel_online, the addresses of both consoles, that of the one that has asked first. If the other
// side has sent the bare base as its number, our public number is the result.
// @retail 0x3d152d
void c_stack::channel_derive_keys(s_channel *channel, const s_console_address *own, const void *key, dword key_size,
	const byte *private_number, const byte *public_number, const byte *other_number, long initiator)
{
	byte vectors[k_digest_size];
	struct { byte number[k_number_size]; } seed;
	dword seed_size;
	if (channel->flags & k_channel_online)
	{
		*(s_console_address *)&seed.number[initiator ? 0 : sizeof(*own)] = *own;
		*(s_console_address *)&seed.number[initiator ? sizeof(*own) : 0] = channel->console;
		seed_size = 2 * sizeof(*own);
	}
	else
	{
		if (memcmp(other_number, g_exchange_base, k_number_size) == 0)
			memcpy(seed.number, public_number, sizeof(seed.number));
		else
			XcModExp_36d206(seed.number, other_number, private_number, g_exchange_prime, sizeof(seed.number) / sizeof(dword));
		seed_size = sizeof(seed.number);
	}
	make_channel_keys(channel, key, key_size, seed.number, seed_size, initiator, first_keys(channel, initiator), vectors);
	finish_channel_keys(channel, initiator, vectors);
}

// Makes the keys of both directions for a channel to a server whose key the program knows. The seed is given (the caller takes
// the key that belongs to its ticket) and stays as it was.
// @retail 0x3d0bd8
void c_stack::channel_derive_direct_keys(s_channel *channel, const void *key, dword key_size, byte *seed, dword seed_size, long initiator)
{
	byte vectors[k_digest_size];
	byte *out = first_keys(channel, initiator);
	byte seed_start = *seed;
	make_channel_keys(channel, key, key_size, seed, seed_size, initiator, out, vectors);
	*seed = seed_start;
	finish_channel_keys(channel, initiator, vectors);
}

// Makes the start value of the cipher for one packet from that of the channel and the packet's number, so that equal packets look
// different.
// @retail 0x3d0ce2
void c_stack::packet_vector(const s_block8 *vector, dword sequence, s_block8 *out)
{
	s_block8 first;
	qword factor = sequence;
	*(qword *)&first = vector->low * factor;
	qword second = vector->high * factor;
	out->low = (dword)(second >> 32) ^ first.low;
	out->high = (dword)second ^ first.high;
}
