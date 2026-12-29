// Signatures of saved games and content. Begin with XCalculateSignatureBeginEx, then add data with XCalculateSignatureUpdate and
// end with XCalculateSignatureEnd. In front stand the keyed digest (HMAC with SHA-1: a digest that only the owner of a key can
// make) and the functions for each kind of signature. One kind is made by the online library.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _XapipCalculateContentSignatureUpdate@12 0x2d66bf
extern "C"
{
	extern HANDLE (WINAPI *g_online_signature_begin_call)(DWORD flags);  // the online library sets these three, see k_signature_online
	extern DWORD (WINAPI *g_online_signature_add_call)(void *context, const void *data, DWORD size);
	extern DWORD (WINAPI *g_online_signature_end_call)(void *context, void *signature);
}

#define k_hmac_block 16                        // double words that the key is filled up to
#define k_hmac_inner 0x36363636                // public numbers of HMAC
#define k_hmac_outer 0x5c5c5c5c

#define k_settings_size 256                    // all settings of the console in its memory chip
#define k_settings_key_at 0x36                 // by the public layout of that chip the end of the serial number and the network address
#define k_online_signature_size 100            // bytes

// Fills a block with a key and zeros behind it, and combines it with one of the two numbers of HMAC. Of a key longer than the block, 64
// bytes, only the first 64 count; the standard would take the digest of such a key. `key_size` comes by reference only for the compiler.
__forceinline void fill_key_block(DWORD (&block)[k_hmac_block], const BYTE *key, DWORD &key_size, DWORD number)
{
	if (key_size > sizeof(block))
		key_size = sizeof(block);
	memset(block, 0, sizeof(block));
	memcpy(block, key, key_size);
	for (DWORD i = 0; i < k_hmac_block; i++)
		block[i] ^= number;
}

// Begins a keyed digest. The key must be given again at its end.
// @retail 0x2d6459
void WINAPI XShaHmacInitialize(const BYTE *key, DWORD key_size, BYTE *context)
{
	DWORD block[k_hmac_block];
	fill_key_block(block, key, key_size, k_hmac_inner);
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, block, sizeof(block));
}

// Adds data to a keyed digest.
// @retail 0x2d64bb
void WINAPI sha_hmac_update(BYTE *context, const void *data, DWORD size)
{
	XcSHAUpdate_2d6f8a(context, data, size);
}

// Ends a keyed digest and writes its 20 bytes to `digest`. The key must be the one that XShaHmacInitialize got.
// @retail 0x2d64c0
void WINAPI XShaHmacComputeFinal(BYTE *context, const BYTE *key, DWORD key_size, BYTE *digest)
{
	struct
	{
		DWORD block[k_hmac_block];
		BYTE digest[k_digest_size];
	} outer;
	fill_key_block(outer.block, key, key_size, k_hmac_outer);
	XcSHAFinal_2d6f84(context, outer.digest);
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, &outer, sizeof(outer));
	XcSHAFinal_2d6f84(context, digest);
}

// Binds a signature to this console: signs it once more, with the key of the console's disk. If that key is all 0, 16 bytes of
// the console's settings stand in for it. Always returns TRUE.
// @retail 0x2d6532
extern "C" BOOL WINAPI XapiConvertSignatureToNonRoamable(s_signature_context *context, const BYTE *signature, BYTE *result)
{
	BYTE settings[k_settings_size];
	const BYTE *key;
	ULONG type, length;
	BYTE any;
	int i;

	key = XboxHDKey;
	any = 0;                                 // stays 0 if the whole key is 0
	for (i = 0; i < k_key_size; i++)
		any |= key[i];
	if (any == 0)
	{
		XQueryValue(XC_MAX_ALL, &type, settings, sizeof(settings), &length);
		key = settings + k_settings_key_at;
	}
	XShaHmacInitialize(key, k_key_size, context->sha);
	XcSHAUpdate_2d6f8a(context->sha, signature, k_digest_size);
	XShaHmacComputeFinal(context->sha, key, k_key_size, result);
	return TRUE;
}

// Begins the signature of a saved game, for this title or for one of the alternate titles of its certificate. `flags` is
// k_signature_roamable or k_signature_local. Returns the context, or INVALID_HANDLE_VALUE on failure: with
// ERROR_NOT_ENOUGH_MEMORY, or with ERROR_ACCESS_DENIED for any other title, but see below for a full list of alternate titles.
// @retail 0x2d65a7
extern "C" HANDLE WINAPI XapipCalculateSaveGameSignatureBegin(DWORD flags, DWORD title_id)
{
	s_certificate *certificate = EXECUTABLE->certificate;
	s_signature_context *context;
	HANDLE result;
	DWORD i;

	context = (s_signature_context *)title_allocate_012280(sizeof(*context), k_memory_attributes);
	if (context == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		result = INVALID_HANDLE_VALUE;
		goto done;
	}
	context->flags = flags;
	if (certificate->title_id != title_id)
	{
		for (i = 0; i < k_alternate_titles; i++)
		{
			if (certificate->alternate_title_ids[i] == 0)
				goto denied;
			if (title_id == certificate->alternate_title_ids[i])
				break;
		}
		// as in the original: this compares with the 64 bytes of the list, not with its 16 titles, so it is never true. If the list is full, any
		// other title gets a key from behind the end of the table
		if (i >= sizeof(certificate->alternate_title_ids))
		{
denied:
			SetLastError(ERROR_ACCESS_DENIED);                 // as in the original: the context is not freed
			result = INVALID_HANDLE_VALUE;
			goto done;
		}
		context->key = XboxAlternateSignatureKeys[i];
	}
	else
		context->key = XboxSignatureKey;
	XShaHmacInitialize(context->key, k_key_size, context->sha);
	return context;
done:
	return result;
}

// Ends the signature of a saved game and frees the context. With `signature` 0 it only frees. Returns 0 or an error code.
// @retail 0x2d6627
extern "C" DWORD WINAPI XapipCalculateSaveGameSignatureEnd(s_signature_context *context, BYTE *signature)
{
	BYTE roamable[k_digest_size];
	BOOL result = TRUE;
	BOOL local = context->flags & k_signature_local;

	if (signature != 0)
	{
		XShaHmacComputeFinal(context->sha, context->key, k_key_size, local ? roamable : signature);
		if (local)
			result = XapiConvertSignatureToNonRoamable(context, roamable, signature);
	}
	title_free_0122c0(context, k_memory_attributes);
	return result ? 0 : GetLastError();
}

// Begins the digest of a file of content, which has no key. Returns the context, or INVALID_HANDLE_VALUE with
// ERROR_NOT_ENOUGH_MEMORY.
// @retail 0x2d6689
extern "C" HANDLE WINAPI XapipCalculateContentSignatureBegin(void)
{
	s_signature_context *context = (s_signature_context *)title_allocate_012280(sizeof(*context), k_memory_attributes);
	if (context == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	context->flags = k_signature_content;
	context->key = 0;
	XcSHAInit_2d6f90(context->sha);
	return context;
}

// Adds data to the signature of a saved game. Always returns 0.
// @retail 0x2d66bf
extern "C" DWORD WINAPI XapipCalculateSaveGameSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	XcSHAUpdate_2d6f8a(context->sha, data, size);
	return 0;
}

// Adds data to the digest of a file of content. Always returns 0. In the executable this and the function above are one, because the
// linker joins what is equal.
extern "C" DWORD WINAPI XapipCalculateContentSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	XcSHAUpdate_2d6f8a(context->sha, data, size);
	return 0;
}

// Ends the digest of a file of content and frees the context. With `signature` 0 it only frees. Always returns 0.
// @retail 0x2d66d9
extern "C" DWORD WINAPI XapipCalculateContentSignatureEnd(s_signature_context *context, BYTE *signature)
{
	if (signature != 0)
		XcSHAFinal_2d6f84(context->sha, signature);
	title_free_0122c0(context, k_memory_attributes);
	return 0;
}

// Returns the size in bytes of a signature of this kind, a k_signature_ number. Returns 0 for an unknown kind.
// @retail 0x2d6703
extern "C" DWORD WINAPI XCalculateSignatureGetSize(DWORD flags)
{
	DWORD size;
	switch (flags)
	{
	case k_signature_roamable: case k_signature_local: case k_signature_content: case k_signature_content_4:
		size = k_digest_size;
		break;
	case k_signature_online:
		size = k_online_signature_size;
		break;
	default:
		size = 0;
		break;
	}
	return size;
}

// Begins a signature for the data of a title; `flags` is a k_signature_ number and says of which kind. Returns a handle for
// XCalculateSignatureUpdate and XCalculateSignatureEnd, or INVALID_HANDLE_VALUE on failure, with ERROR_NOT_SUPPORTED for an
// unknown kind.
// @retail 0x2d6724
extern "C" HANDLE WINAPI XCalculateSignatureBeginEx(DWORD flags, DWORD title_id)
{
	switch (flags)
	{
	case k_signature_roamable:
	case k_signature_local:
		return XapipCalculateSaveGameSignatureBegin(flags, title_id);
	case k_signature_content:
	case k_signature_content_4:
		return XapipCalculateContentSignatureBegin();
	case k_signature_online:
		return g_online_signature_begin_call(flags);
	default:
		SetLastError(ERROR_NOT_SUPPORTED);
		return INVALID_HANDLE_VALUE;
	}
}

// Begins a signature for the data of this title, as XCalculateSignatureBeginEx does for the title that it is given.
// @retail 0x2d6765
extern "C" HANDLE WINAPI XCalculateSignatureBegin(DWORD flags)
{
	return XCalculateSignatureBeginEx(flags, EXECUTABLE->certificate->title_id);
}

// Adds data to a signature. Returns 0 or an error code.
// @retail 0x2d6779
extern "C" DWORD WINAPI XCalculateSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	switch (context->flags)
	{
	case k_signature_roamable:
	case k_signature_local:
		return XapipCalculateSaveGameSignatureUpdate(context, data, size);
	case k_signature_content:
	case k_signature_content_4:
		return XapipCalculateContentSignatureUpdate(context, data, size);
	case k_signature_online:
		return g_online_signature_add_call(context, data, size);
	default:
		return ERROR_NOT_SUPPORTED;
	}
}

// Ends a signature, writes it and frees the context. XCalculateSignatureGetSize says how many bytes are written. With `signature`
// 0 it only frees the context. Returns 0 or an error code. With ERROR_NOT_SUPPORTED, for an unknown kind, the context is not
// freed, nor with ERROR_NOT_READY, which online_signature_end returns if the online library has no key any more.
// @retail 0x2d67c7
extern "C" DWORD WINAPI XCalculateSignatureEnd(s_signature_context *context, BYTE *signature)
{
	switch (context->flags)
	{
	case k_signature_roamable:
	case k_signature_local:
		return XapipCalculateSaveGameSignatureEnd(context, signature);
	case k_signature_content:
	case k_signature_content_4:
		return XapipCalculateContentSignatureEnd(context, signature);
	case k_signature_online:
		return g_online_signature_end_call(context, signature);
	default:
		return ERROR_NOT_SUPPORTED;
	}
}
