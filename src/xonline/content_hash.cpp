// Online library: checks downloaded data and makes online signatures.
// For a download, call content_hash_start, content_hash_add for each part, then content_hash_check.
// The keyed form also decrypts each part. For a plain package, package_get_signature_results reads the server's signature checks.
// The title makes signatures with the key from logon. After online_signature_install, XCalculateSignature... calls the
// online_signature_... functions here.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"
#include "signatures.h"

extern "C"
{
	void __stdcall XShaHmacInitialize(const byte *key, dword key_size, byte *context);
	void __stdcall XShaHmacComputeFinal(byte *context, const byte *key, dword key_size, byte *digest);
}

#define k_signing_key_size 0x14

#pragma pack(push, 4)
struct s_signature { byte certificate[0x50]; byte digest[k_digest_size]; };   // the first part is that of the key, see s_signing_key
CHECK_SIZE(s_signature, 0x64);

struct s_signature_context        // 0x7c bytes: a signature that is being made
{
	dword kind;                   // a k_signature_ number
	const byte *key;              // 0x4
	byte context[sizeof(s_sha)];  // 0x8
};
CHECK_SIZE(s_signature_context, 0x7c);
#pragma pack(pop)

extern "C" void __stdcall sha_hmac_update(byte *context, const void *data, dword size);       // XcHMAC's update

// Returns the key for signatures, or 0 without the client, or before the logon has brought it. has_signing_key asks for the same.
__forceinline const s_signing_key *find_signing_key()
{
	const s_signing_key *key = 0;
	if (g_online_client != 0)
		key = g_online_client->get_signing_key();
	return key;
}

// Returns true if there is a client and the server has given it a key to sign with.
__forceinline bool has_signing_key()
{
	return g_online_client != 0 && g_online_client->get_signing_key() != 0;
}

// Starts to check a part of a cabinet, `size` bytes or k_hash_size_unknown. With k_hash_plain in `plain` the hash is a SHA-1, and `key` is not
// used. Without it the bytes are encrypted with RC4, with a key made from `key` and the expected hash, and the hash is an HMAC of the eight
// bytes of digest->nonce (a number made for this one use, encrypted, too) and the bytes after them; `key` has to stay until
// content_hash_check then. Always returns 0.
// @retail 0x3c96ab
HRESULT c_client::content_hash_start(const byte *key, dword key_size, dword size, dword plain, const s_digest *digest, s_hash *hash)
{
	hash->size = size;
	hash->done = 0;
	hash->key = key;
	hash->flags = plain;
	hash->key_size = key_size;
	memcpy(hash->digest, digest->hash, sizeof(hash->digest));
	if (plain & k_hash_plain)
		XcSHAInit_2d6f90(hash->context);
	else
	{
		byte secret[k_digest_size];
		dword nonce[2];
		XShaHmacInitialize(key, key_size, hash->context);
		sha_hmac_update(hash->context, digest->hash, sizeof(digest->hash));
		XShaHmacComputeFinal(hash->context, key, key_size, secret);
		XcRC4Key_36d1ee(hash->cipher, sizeof(secret), secret);
		nonce[0] = digest->nonce[0];
		nonce[1] = digest->nonce[1];
		XcRC4Crypt_36d1e8(hash->cipher, sizeof(nonce), nonce);
		XShaHmacInitialize(key, key_size, hash->context);
		sha_hmac_update(hash->context, nonce, sizeof(nonce));
	}
	return 0;
}

// Decrypts the next bytes in place, unless they are plain, and adds them to the hash. Returns 0, or k_e_bad_length if there are more than the
// announced size.
// @retail 0x3c9760
HRESULT c_client::content_hash_add(s_hash *hash, byte *data, dword size)
{
	if (hash->size != k_hash_size_unknown && hash->done + size > hash->size)
		return k_e_bad_length;
	if (hash->flags & k_hash_plain)
		XcSHAUpdate_2d6f8a(hash->context, data, size);
	else
	{
		XcRC4Crypt_36d1e8(hash->cipher, size, data);
		sha_hmac_update(hash->context, data, size);
	}
	hash->done += size;
	return 0;
}

// Checks at the end that the size, if it was announced, and the hash are the expected ones. Returns 0, k_e_bad_length or k_e_invalid_data.
// @retail 0x3c97bf
HRESULT c_client::content_hash_check(s_hash *hash)
{
	byte digest[k_digest_size];
	if (hash->size != k_hash_size_unknown && hash->done != hash->size)
		return k_e_bad_length;
	if (hash->flags & k_hash_plain)
		XcSHAFinal_2d6f84(hash->context, digest);
	else
		XShaHmacComputeFinal(hash->context, hash->key, hash->key_size, digest);
	return memcmp(hash->digest, digest, sizeof(digest)) == 0 ? 0 : k_e_invalid_data;
}

// Gives how many bytes are still to come, or -1 if the size is not known. Always returns 0.
// @retail 0x3c981a
HRESULT c_client::content_hash_get_rest(const s_hash *hash, dword *left)
{
	if (hash->size == k_hash_size_unknown)
		*left = -1;
	else if (hash->done > hash->size)
		*left = 0;
	else
		*left = hash->size - hash->done;
	return 0;
}

// Gives the server's answer about signatures: a list of results in the buffer of the request. Returns 0, the error of the request, or
// k_online_not_started.
// @retail 0x3c99e5
HRESULT c_client::package_get_signature_results(s_request *request, HRESULT **results, dword *count)
{
	qword total;
	if (this == 0)
		return k_online_not_started;
	// `results` takes the size of the answer when it has done its work as an address
	HRESULT result = web_request_get_results(request, (byte **)results, (dword *)&results, 0, &total, 0, 0);
	if (FAILED(result))
		return result;
	*count = (dword)results >> 2;      // bytes to results
	return 0;
}

// Starts a signature with the key that the server gave at the logon. Returns its memory, or INVALID_HANDLE_VALUE and as the last error
// ERROR_NOT_READY (there is no such key: no client, no logon, or one that did not bring it) or ERROR_NOT_ENOUGH_MEMORY.
// @retail 0x3c9a23
void *__stdcall online_signature_begin(dword kind)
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
	hash->kind = kind;
	hash->key = key->key;
	XcSHAInit_2d6f90(hash->context);
	return hash;
failed:
	return INVALID_HANDLE_VALUE;
}

// Adds data to a signature. Returns 0, or ERROR_NOT_READY if there is no key anymore.
// @retail 0x3c9a7c
dword __stdcall online_signature_add(s_signature_context *hash, const void *data, dword size)
{
	if (!has_signing_key())
		return ERROR_NOT_READY;
	XcSHAUpdate_2d6f8a(hash->context, data, size);
	return 0;
}

// Writes the signature: the first 0x50 bytes of the key's record, then an HMAC of the hash. Frees the memory; with `signature` 0 it does
// only that. Returns 0, or ERROR_NOT_READY if there is no key anymore: then the memory is not freed.
// @retail 0x3c9ab7
dword __stdcall online_signature_end(s_signature_context *hash, s_signature *signature)
{
	const s_signing_key *key;
	byte digest[k_digest_size];
	if (g_online_client == 0)
		return ERROR_NOT_READY;
	key = g_online_client->get_signing_key();
	if (key == 0)
		return ERROR_NOT_READY;
	if (signature != 0)
	{
		memcpy(signature, key, sizeof(*signature));     // the key itself is overwritten by the digest below
		XcSHAFinal_2d6f84(hash->context, digest);
		XShaHmacInitialize(hash->key, k_signing_key_size, hash->context);
		sha_hmac_update(hash->context, digest, sizeof(digest));
		XShaHmacComputeFinal(hash->context, hash->key, k_signing_key_size, signature->digest);
	}
	LocalFree(hash);
	return 0;
}

// Makes the three functions above known to XCalculateSignature. Always returns 0.
// @retail 0x3c9b3a
HRESULT __stdcall online_signature_install()
{
	g_online_signature_begin_call = online_signature_begin;
	*(void **)&g_online_signature_add_call = (void *)online_signature_add;
	*(void **)&g_online_signature_end_call = (void *)online_signature_end;
	return 0;
}
