// Signatures of saved games and content. Begin with XCalculateSignatureBeginEx: begin, add data, end. In front stand the keyed
// digest (HMAC with SHA-1) and the functions for each kind of signature.
// @flags /O1 /Oi
#include "xapi_lib.h"

// @symbol _XapipCalculateContentSignatureUpdate@12 0x2d66bf
extern "C"
{
	extern HANDLE (WINAPI *g_online_signature_begin_call)(DWORD flags);  // XOnline sets these three, see SIGNATURE_ONLINE
	extern DWORD (WINAPI *g_online_signature_add_call)(void *context, const void *data, DWORD size);
	extern DWORD (WINAPI *g_online_signature_end_call)(void *context, void *signature);
}

#define HMAC_BLOCK 16                        // double words
#define HMAC_INNER 0x36363636                // public numbers of HMAC
#define HMAC_OUTER 0x5c5c5c5c

#define SETTINGS_SIZE 256                    // all settings of the console in its memory chip
#define SETTINGS_KEY_AT 0x36                 // by the public layout of that chip the end of the serial number and the network address
#define ONLINE_SIGNATURE_SIZE 100

// Begins a keyed digest (HMAC with SHA-1). Of a key longer than 64 bytes only the first 64 count; the standard would take its
// digest.
// @retail 0x2d6459
void WINAPI XShaHmacInitialize(const BYTE *key, DWORD key_size, BYTE *context)
{
	DWORD block[HMAC_BLOCK];
	if (key_size > sizeof(block))
		key_size = sizeof(block);
	memset(block, 0, sizeof(block));
	memcpy(block, key, key_size);
	for (DWORD i = 0; i < HMAC_BLOCK; i++)
		block[i] ^= HMAC_INNER;
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, block, sizeof(block));
}

// Adds data to a keyed digest.
// @retail 0x2d64bb
void WINAPI sha_hmac_update(BYTE *context, const void *data, DWORD size)
{
	XcSHAUpdate_2d6f8a(context, data, size);
}

// Ends a keyed digest; needs the key once more. `digest` gets 20 bytes.
// @retail 0x2d64c0
void WINAPI XShaHmacComputeFinal(BYTE *context, const BYTE *key, DWORD key_size, BYTE *digest)
{
	struct
	{
		DWORD block[HMAC_BLOCK];
		BYTE digest[DIGEST_SIZE];
	} outer;
	if (key_size > sizeof(outer.block))
		key_size = sizeof(outer.block);
	memset(outer.block, 0, sizeof(outer.block));
	memcpy(outer.block, key, key_size);
	for (DWORD i = 0; i < HMAC_BLOCK; i++)
		outer.block[i] ^= HMAC_OUTER;
	XcSHAFinal_2d6f84(context, outer.digest);
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, &outer, sizeof(outer));
	XcSHAFinal_2d6f84(context, digest);
}

// Binds a signature to this console: signs it once more, with the key of the console's disk. If that key is all 0, 16 bytes of
// the console's settings stand in for it. Returns TRUE always.
// @retail 0x2d6532
extern "C" BOOL WINAPI XapiConvertSignatureToNonRoamable(s_signature_context *context, const BYTE *signature, BYTE *result)
{
	BYTE settings[SETTINGS_SIZE];
	const BYTE *key;
	ULONG type, length;
	BYTE any;
	int i;

	key = XboxHDKey;
	any = 0;
	for (i = 0; i < KEY_SIZE; i++)
		any |= key[i];
	if (any == 0)
	{
		XQueryValue(XC_MAX_ALL, &type, settings, sizeof(settings), &length);
		key = settings + SETTINGS_KEY_AT;
	}
	XShaHmacInitialize(key, KEY_SIZE, context->sha);
	XcSHAUpdate_2d6f8a(context->sha, signature, DIGEST_SIZE);
	XShaHmacComputeFinal(context->sha, key, KEY_SIZE, result);
	return TRUE;
}

// Begins the signature of a saved game, for this title or for one of those that its certificate names. INVALID_HANDLE_VALUE
// with ERROR_ACCESS_DENIED for any other title.
// @retail 0x2d65a7
extern "C" HANDLE WINAPI XapipCalculateSaveGameSignatureBegin(DWORD flags, DWORD title_id)
{
	s_certificate *certificate = EXECUTABLE->certificate;
	s_signature_context *context;
	HANDLE result;
	DWORD i;

	context = (s_signature_context *)title_allocate_012280(sizeof(*context), MEMORY_ATTRIBUTES);
	if (context == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		result = INVALID_HANDLE_VALUE;
		goto done;
	}
	context->flags = flags;
	if (certificate->title_id != title_id)
	{
		for (i = 0; i < ALTERNATE_TITLES; i++)
		{
			if (certificate->alternate_title_ids[i] == 0)
				goto denied;
			if (title_id == certificate->alternate_title_ids[i])
				break;
		}
		if (i >= sizeof(certificate->alternate_title_ids))      // as in the original: 64, the bytes, not 16, so this is never true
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
	XShaHmacInitialize(context->key, KEY_SIZE, context->sha);
	return context;
done:
	return result;
}

// Ends the signature of a saved game and frees the context; without `signature` it only frees. Returns 0 or an error code.
// @retail 0x2d6627
extern "C" DWORD WINAPI XapipCalculateSaveGameSignatureEnd(s_signature_context *context, BYTE *signature)
{
	BYTE roamable[DIGEST_SIZE];
	BOOL result = TRUE;
	BOOL local = context->flags & SIGNATURE_LOCAL;

	if (signature != 0)
	{
		XShaHmacComputeFinal(context->sha, context->key, KEY_SIZE, local ? roamable : signature);
		if (local)
			result = XapiConvertSignatureToNonRoamable(context, roamable, signature);
	}
	title_free_0122c0(context, MEMORY_ATTRIBUTES);
	return result ? 0 : GetLastError();
}

// Begins the digest of a file of content, which is not keyed. INVALID_HANDLE_VALUE if there is no memory.
// @retail 0x2d6689
extern "C" HANDLE WINAPI XapipCalculateContentSignatureBegin(void)
{
	s_signature_context *context = (s_signature_context *)title_allocate_012280(sizeof(*context), MEMORY_ATTRIBUTES);
	if (context == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	context->flags = SIGNATURE_CONTENT;
	context->key = 0;
	XcSHAInit_2d6f90(context->sha);
	return context;
}

// Adds data to the signature. Returns 0 always.
// @retail 0x2d66bf
extern "C" DWORD WINAPI XapipCalculateSaveGameSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	XcSHAUpdate_2d6f8a(context->sha, data, size);
	return 0;
}

// The same for the digest of a file of content. In the executable both are one function: the linker joins what is equal.
extern "C" DWORD WINAPI XapipCalculateContentSignatureUpdate(s_signature_context *context, const void *data, DWORD size)
{
	XcSHAUpdate_2d6f8a(context->sha, data, size);
	return 0;
}

// Ends the digest of a file of content and frees the context; without `signature` it only frees. Returns 0 always.
// @retail 0x2d66d9
extern "C" DWORD WINAPI XapipCalculateContentSignatureEnd(s_signature_context *context, BYTE *signature)
{
	if (signature != 0)
		XcSHAFinal_2d6f84(context->sha, signature);
	title_free_0122c0(context, MEMORY_ATTRIBUTES);
	return 0;
}

// The size in bytes of a signature with these flags; 0 for unknown flags.
// @retail 0x2d6703
extern "C" DWORD WINAPI XCalculateSignatureGetSize(DWORD flags)
{
	DWORD size;
	switch (flags)
	{
	case SIGNATURE_ROAMABLE: case SIGNATURE_LOCAL: case SIGNATURE_CONTENT: case SIGNATURE_CONTENT_4:
		size = DIGEST_SIZE;
		break;
	case SIGNATURE_ONLINE:
		size = ONLINE_SIGNATURE_SIZE;
		break;
	default:
		size = 0;
		break;
	}
	return size;
}

// Begins a signature for the data of a title; `flags` says of which kind. INVALID_HANDLE_VALUE on failure.
// @retail 0x2d6724
extern "C" HANDLE WINAPI XCalculateSignatureBeginEx(DWORD flags, DWORD title_id)
{
	switch (flags)
	{
	case SIGNATURE_ROAMABLE:
	case SIGNATURE_LOCAL:
		return XapipCalculateSaveGameSignatureBegin(flags, title_id);
	case SIGNATURE_CONTENT:
	case SIGNATURE_CONTENT_4:
		return XapipCalculateContentSignatureBegin();
	case SIGNATURE_ONLINE:
		return g_online_signature_begin_call(flags);
	default:
		SetLastError(ERROR_NOT_SUPPORTED);
		return INVALID_HANDLE_VALUE;
	}
}

// The same for this title.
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
	case SIGNATURE_ROAMABLE:
	case SIGNATURE_LOCAL:
		return XapipCalculateSaveGameSignatureUpdate(context, data, size);
	case SIGNATURE_CONTENT:
	case SIGNATURE_CONTENT_4:
		return XapipCalculateContentSignatureUpdate(context, data, size);
	case SIGNATURE_ONLINE:
		return g_online_signature_add_call(context, data, size);
	default:
		return ERROR_NOT_SUPPORTED;
	}
}

// Ends a signature, writes it and frees the context. Returns 0 or an error code.
// @retail 0x2d67c7
extern "C" DWORD WINAPI XCalculateSignatureEnd(s_signature_context *context, BYTE *signature)
{
	switch (context->flags)
	{
	case SIGNATURE_ROAMABLE:
	case SIGNATURE_LOCAL:
		return XapipCalculateSaveGameSignatureEnd(context, signature);
	case SIGNATURE_CONTENT:
	case SIGNATURE_CONTENT_4:
		return XapipCalculateContentSignatureEnd(context, signature);
	case SIGNATURE_ONLINE:
		return g_online_signature_end_call(context, signature);
	default:
		return ERROR_NOT_SUPPORTED;
	}
}
