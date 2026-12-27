// Online library: the running hash of a download, plain or keyed, and signatures with the key that the server gave at the logon.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	void *__stdcall LocalAlloc(dword flags, dword size);
	void *__stdcall LocalFree(void *);
	void __stdcall XShaHmacInitialize(const byte *key, dword key_size, byte *context);
	void __stdcall XShaHmacComputeFinal(byte *context, const byte *key, dword key_size, byte *digest);
}

#pragma pack(push, 4)
struct s_signature { byte unknown_00[0x50]; byte digest[0x14]; };

struct s_signature_context        // 0x7c bytes: a signature that is being made
{
	dword flags;
	const byte *key;              // 0x4
	byte context[0x74];           // 0x8
};
#pragma pack(pop)

void __stdcall function_2d64bb(byte *context, const void *data, dword size);       // XcHMAC's update

extern void *(__stdcall *g_online_signature_begin_call)(dword flags);

__forceinline const s_signing_key *find_signing_key()
{
	const s_signing_key *key = 0;
	if (g_online_client != 0)
		key = g_online_client->get_signing_key();
	return key;
}

__forceinline bool has_signing_key()
{
	return g_online_client != 0 && g_online_client->get_signing_key() != 0;
}

// Starts to check a part of a cabinet. With a key the bytes are RC4 with a key made from the expected hash, and the hash is an
// HMAC; plain ones only have a SHA-1.
// @retail 0x3c96ab
HRESULT c_client::content_hash_start(const byte *key, dword key_size, dword size, dword plain, const s_digest *digest, s_hash *hash)
{
	hash->size = size;
	hash->done = 0;
	hash->key = key;
	hash->flags = plain;
	hash->key_size = key_size;
	memcpy(hash->digest, digest->hash, sizeof(hash->digest));
	if (plain & HASH_PLAIN)
		function_2d6f90(hash->context);
	else
	{
		byte secret[20];
		dword nonce[2];
		XShaHmacInitialize(key, key_size, hash->context);
		function_2d64bb(hash->context, digest->hash, sizeof(digest->hash));
		XShaHmacComputeFinal(hash->context, key, key_size, secret);
		function_36d1ee(hash->cipher, sizeof(secret), secret);
		nonce[0] = digest->nonce[0];
		nonce[1] = digest->nonce[1];
		function_36d1e8(hash->cipher, sizeof(nonce), nonce);
		XShaHmacInitialize(key, key_size, hash->context);
		function_2d64bb(hash->context, nonce, sizeof(nonce));
	}
	return 0;
}

// Decrypts the next bytes in place and adds them to the hash. More than the announced size is an error.
// @retail 0x3c9760
HRESULT c_client::content_hash_add(s_hash *hash, byte *data, dword size)
{
	if (hash->size != -1 && hash->done + size > hash->size)
		return E_BAD_LENGTH;
	if (hash->flags & HASH_PLAIN)
		function_2d6f8a(hash->context, data, size);
	else
	{
		function_36d1e8(hash->cipher, size, data);
		function_2d64bb(hash->context, data, size);
	}
	hash->done += size;
	return 0;
}

// At the end: the size and the hash must be the expected ones.
// @retail 0x3c97bf
HRESULT c_client::content_hash_check(s_hash *hash)
{
	byte digest[20];
	if (hash->size != -1 && hash->done != hash->size)
		return E_BAD_LENGTH;
	if (hash->flags & HASH_PLAIN)
		function_2d6f84(hash->context, digest);
	else
		XShaHmacComputeFinal(hash->context, hash->key, hash->key_size, digest);
	return memcmp(hash->digest, digest, sizeof(digest)) == 0 ? 0 : E_INVALID_DATA;
}

// How many bytes are still to come, -1 if the size is not known.
// @retail 0x3c981a
HRESULT c_client::content_hash_get_rest(const s_hash *hash, dword *left)
{
	if (hash->size == -1)
		*left = -1;
	else if (hash->done > hash->size)
		*left = 0;
	else
		*left = hash->size - hash->done;
	return 0;
}

// The server's answer about signatures: a list of results.
// @retail 0x3c99e5
HRESULT c_client::package_get_signature_results(s_request *request, HRESULT **results, dword *count)
{
	qword total;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = web_request_get_results(request, (byte **)results, (dword *)&results, 0, &total, 0, 0);
	if (FAILED(result))
		return result;
	*count = (dword)results >> 2;
	return 0;
}

// Starts a signature with the key that the server gave at the logon; -1 without a logon.
// @retail 0x3c9a23
void *__stdcall online_signature_begin(dword flags)
{
	const s_signing_key *key = find_signing_key();
	s_signature_context *hash;
	if (key == 0)
	{
		SetLastError(ERROR_NOT_READY);
		goto failed;
	}
	hash = (s_signature_context *)LocalAlloc(0, sizeof(s_signature_context));
	if (hash == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		goto failed;
	}
	hash->flags = flags;
	hash->key = key->key;
	function_2d6f90(hash->context);
	return hash;
failed:
	return (void *)-1;
}

// @retail 0x3c9a7c
dword __stdcall online_signature_add(s_signature_context *hash, const void *data, dword size)
{
	if (!has_signing_key())
		return ERROR_NOT_READY;
	function_2d6f8a(hash->context, data, size);
	return 0;
}

// Writes the signature: the first 0x50 bytes of the key's record, then an HMAC of the hash. Frees the memory.
// @retail 0x3c9ab7
dword __stdcall online_signature_end(s_signature_context *hash, s_signature *signature)
{
	const s_signing_key *key;
	byte digest[20];
	if (g_online_client == 0)
		return ERROR_NOT_READY;
	key = g_online_client->get_signing_key();
	if (key == 0)
		return ERROR_NOT_READY;
	if (signature != 0)
	{
		memcpy(signature, key, sizeof(*signature));     // the key itself is overwritten by the digest below
		function_2d6f84(hash->context, digest);
		XShaHmacInitialize(hash->key, 0x14, hash->context);
		function_2d64bb(hash->context, digest, sizeof(digest));
		XShaHmacComputeFinal(hash->context, hash->key, 0x14, signature->digest);
	}
	LocalFree(hash);
	return 0;
}

// Makes the three functions above known to XCalculateSignature.
// @retail 0x3c9b3a
HRESULT __stdcall online_signature_install()
{
	g_online_signature_begin_call = online_signature_begin;
	*(void **)&g_online_signature_add_call = online_signature_add;
	*(void **)&g_online_signature_end_call = online_signature_end;
	return 0;
}
